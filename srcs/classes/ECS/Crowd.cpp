#include <classes/ECS/ECS.hpp>

#include <algorithm>
#include <cmath>

#define PUSH_PASSES		4
#define PAIR_MARGIN		0.1f		// in blocks: a pair that is not further can touch after the first pushes
#define ID_BLOCK		16384		// entities read by one task
#define STRIPE_BODIES	1024		// a task pushes about this many bodies, or more

/*** Sorting ***/

/* The slot of a block. Blocks `side` apart share one: it is right too, they are too far to touch. */
static uint32_t	slot_of(int side, int x, int y)
{
	return (uint32_t)(x & (side - 1)) * side + (y & (side - 1));
}

/* As many blocks as bodies, or more: then a slot nearly never mixes blocks far from each other */
static int	side_for(int count)
{
	int side = CROWD_MIN_SIDE;

	while (side * side < 2 * count && side < 4096)
		side *= 2;
	return side;
}

/*
First by stripe, then by block inside of each stripe: each step writes in few places at once, which the cache likes.
The order of the ids is kept in a slot, so the result is the same with any number of threads.
*/
static void	sort_by_stripe(t_ecs *ecs)
{
	t_crowd		*crowd = &ecs->crowd;
	const int	stripes = crowd->side / CROWD_ROWS;
	const int	blocks = (ecs->end + ID_BLOCK - 1) / ID_BLOCK;
	const int	stripe_size = crowd->side * CROWD_ROWS;

	/* how many bodies each block of ids has in each stripe */
	crowd->block_counts.assign(blocks * stripes, 0);
	workers_for(&ecs->workers, ecs->end, ID_BLOCK, [=](int begin, int end) {
		int *counts = &crowd->block_counts[begin / ID_BLOCK * stripes];

		for (int id = begin; id < end; id++)
			if (ecs_has(ecs, id, COMP_POSITION | COMP_COLLIDER))
				counts[(floor_int(ecs->position[id].x) & (crowd->side - 1)) / CROWD_ROWS]++;
	});
	/* so where each of them writes */
	int total = 0;
	crowd->stripe_start.resize(stripes + 1);
	for (int stripe = 0; stripe < stripes; stripe++)
	{
		crowd->stripe_start[stripe] = total;
		for (int block = 0; block < blocks; block++)
		{
			int *count = &crowd->block_counts[block * stripes + stripe];
			const int first = total;
			total += *count;
			*count = first;
		}
	}
	crowd->stripe_start[stripes] = total;
	crowd->count = total;
	if ((int)crowd->pos.size() < total)
	{
		const int room = total + total / 4;
		crowd->pos.resize(room), crowd->room.resize(room), crowd->body.resize(room);
		crowd->loose_pos.resize(room), crowd->loose_room.resize(room), crowd->loose_body.resize(room);
	}
	workers_for(&ecs->workers, ecs->end, ID_BLOCK, [=](int begin, int end) {
		int *next = &crowd->block_counts[begin / ID_BLOCK * stripes];

		for (int id = begin; id < end; id++)
		{
			if (!ecs_has(ecs, id, COMP_POSITION | COMP_COLLIDER))
				continue;
			const glm::vec2		pos = ecs->position[id];
			const t_collider	*collider = &ecs->collider[id];
			const uint32_t		slot = slot_of(crowd->side, floor_int(pos.x), floor_int(pos.y));
			const int			i = next[slot / stripe_size]++;

			crowd->loose_pos[i] = pos;
			crowd->loose_room[i] = collider->radius - collider->squeeze;
			crowd->loose_body[i] = {id, slot, ecs->velocity[id].v, collider->radius,
				(ecs_has(ecs, id, COMP_PUSH) ? (uint32_t)BODY_PUSHED : 0u)
				| (ecs_has(ecs, id, COMP_HEALTH) && ecs->health[id].burn > 0 ? (uint32_t)BODY_BURNS : 0u)
				| (ecs_has(ecs, id, COMP_CHASE) && leap_tick(&ecs->settings, ecs->tick, id) > 0 ? (uint32_t)BODY_FLIES : 0u)};
		}
	});
}

/* Around its block, is there something that can stop a body ? If not, no need to look at the walls to push it */
static void	find_walls(t_ecs *ecs, int begin, int end)
{
	t_crowd		*crowd = &ecs->crowd;
	glm::ivec2	last(INT32_MAX);
	uint32_t	near_wall = 0;

	for (int i = begin; i < end; i++)
	{
		const glm::ivec2 tile(floor_int(crowd->pos[i].x), floor_int(crowd->pos[i].y));

		if (tile != last)
			near_wall = tiles_under_box(&ecs->tiles, glm::vec2(tile) + 0.5f, 1.5f) ? BODY_NEAR_WALL : 0;
		last = tile;
		crowd->body[i].flags |= near_wall;
	}
}

static void	sort_stripe(t_ecs *ecs, int stripe)
{
	t_crowd		*crowd = &ecs->crowd;
	const int	size = crowd->side * CROWD_ROWS;
	const int	first = crowd->stripe_start[stripe], last = crowd->stripe_start[stripe + 1];
	int			*start = &crowd->start[stripe * size];

	std::fill_n(start, size, 0);
	for (int i = first; i < last; i++)
		start[crowd->loose_body[i].slot - stripe * size]++;
	/* start becomes the end of each slot, then goes back to its start as the slot is filled from its end */
	for (int slot = 0, total = first; slot < size; slot++)
		start[slot] = total += start[slot];
	for (int i = last - 1; i >= first; i--)
	{
		const int to = --start[crowd->loose_body[i].slot - stripe * size];

		crowd->pos[to] = crowd->loose_pos[i];
		crowd->room[to] = crowd->loose_room[i];
		crowd->body[to] = crowd->loose_body[i];
	}
	find_walls(ecs, first, last);
}

void	crowd_sort(t_ecs *ecs)
{
	t_crowd *crowd = &ecs->crowd;

	crowd->side = side_for(ecs->end);
	crowd->drift = 0;
	crowd->start.resize(crowd->side * crowd->side + 1);
	sort_by_stripe(ecs);
	const int stripes = crowd->side / CROWD_ROWS;
	workers_for(&ecs->workers, stripes, 1 + STRIPE_BODIES * stripes / (crowd->count + 1), [=](int begin, int end) {
		for (int stripe = begin; stripe < end; stripe++)
			sort_stripe(ecs, stripe);
	});
	crowd->start[crowd->side * crowd->side] = crowd->count;
}

/*** Pushing : the bodies are circles between each other ***/

/* Returns the vector that gets b out of a. They touch: dist2 < radius * radius */
static glm::vec2	overlap(glm::vec2 diff, float dist2, float radius, int seed)
{
	const float dist = sqrtf(dist2);

	if (dist < 0.0001f)		// same place : any direction, but not the same for everybody
		return radius * glm::vec2(cosf(seed * 2.4f), sinf(seed * 2.4f));
	return diff * ((radius - dist) / dist);
}

/* Stop walking toward what we touch. dir goes from the obstacle to the entity. */
static void	stop_toward(glm::vec2 *v, glm::vec2 dir)
{
	const float	speed = glm::dot(*v, dir);

	if (speed < 0)
		*v -= dir * speed;
}

/* Moves a body out of what it touches, as far as the walls let it */
static void	push_out(t_ecs *ecs, int i, glm::vec2 push)
{
	t_crowd			*crowd = &ecs->crowd;
	const t_crowd_body	*body = &crowd->body[i];
	const glm::vec2	to = crowd->pos[i] + push;
	glm::bvec2		hit;

	/* still on its own block, with nothing around: nearly always */
	if (!(body->flags & BODY_NEAR_WALL) && slot_of(crowd->side, floor_int(to.x), floor_int(to.y)) == body->slot
		&& fabsf(push.x) < 1 && fabsf(push.y) < 1)
		crowd->pos[i] = to;
	else
		tiles_move_box(&ecs->tiles, &crowd->pos[i], push, wall_radius(body->radius), &hit);
}

static void	push_pair(t_ecs *ecs, int a, int b, glm::vec2 diff, float dist2, float radius)
{
	t_crowd_body *body_a = &ecs->crowd.body[a], *body_b = &ecs->crowd.body[b];

	if (!(body_a->flags & body_b->flags & BODY_PUSHED))
		return;
	const glm::vec2	push = overlap(diff, dist2, radius, body_a->id + body_b->id);
	const glm::vec2	dir = glm::normalize(push);

	/* The weight of a body is its surface, even when it squeezes: the big ones make their way through the small ones */
	const float	weight_a = body_a->radius * body_a->radius, weight_b = body_b->radius * body_b->radius;
	const float	light = weight_b / (weight_a + weight_b);

	push_out(ecs, a, push * -light);
	push_out(ecs, b, push * (1 - light));
	stop_toward(&body_a->v, -dir);
	stop_toward(&body_b->v, dir);
}

/*** Who touches who ***/

/*
a and everybody from begin to end. No branch: each one is written, and stays only when it is close.
The CPU cannot guess who is close, and a wrong guess costs more than all of this.
*/
static t_pair	*add_pairs(const t_crowd *crowd, int a, int begin, int end, t_pair *out)
{
	const glm::vec2	pos = crowd->pos[a];
	const float		room = crowd->room[a] + PAIR_MARGIN;

	for (int b = begin; b < end; b++)
	{
		const float x = crowd->pos[b].x - pos.x, y = crowd->pos[b].y - pos.y;
		const float radius = room + crowd->room[b];

		*out = {a, b};
		out += x * x + y * y < radius * radius;
	}
	return out;
}

/* The same as below with 2 blocks around, for the giants. Returns how many ranges */
static int	far_ranges(const t_crowd *crowd, int a, int (*ranges)[2])
{
	const int	side = crowd->side, reach = crowd->reach;
	const int	slot = crowd->body[a].slot;
	const int	x = slot / side, y = slot & (side - 1);
	int			count = 0;

	ranges[count][0] = a + 1, ranges[count++][1] = crowd->start[slot + 1];
	for (int far_x = 0; far_x <= reach; far_x++)
	for (int far_y = far_x == 0 ? 1 : -reach; far_y <= reach; far_y++)
	{
		const uint32_t near = slot_of(side, x + far_x, y + far_y);

		/* next to the last one in memory: the same range */
		if (ranges[count - 1][1] == crowd->start[near])
			ranges[count - 1][1] = crowd->start[near + 1];
		else
			ranges[count][0] = crowd->start[near], ranges[count++][1] = crowd->start[near + 1];
	}
	return count;
}

/*
Each pair once: a block looks at itself, the next one on its row, and 3 on the next row.
In memory it is only two ranges, except on the sides of the grid.
*/
static void	find_pairs(t_crowd *crowd, int stripe, bool leapers)
{
	std::vector<t_pair>	&pairs = crowd->pairs[stripe];
	const int			*start = crowd->start.data();
	const int			side = crowd->side;
	int					count = 0;

	for (int a = crowd->stripe_start[stripe]; a < crowd->stripe_start[stripe + 1]; a++)
	{
		const int	slot = crowd->body[a].slot;
		const int	row = slot & ~(side - 1), y = slot & (side - 1);
		const int	next_row = (row + side) & (side * side - 1);
		const bool	middle = y > 0 && y < side - 1;
		const int	left = (y - 1) & (side - 1), right = (y + 1) & (side - 1);
		int			ranges[13][2];
		int			range_count = 0, most = count;

		if (crowd->reach > 1)
			range_count = far_ranges(crowd, a, ranges);
		else if (middle)
		{
			ranges[range_count][0] = a + 1, ranges[range_count++][1] = start[slot + 2];
			ranges[range_count][0] = start[next_row + left], ranges[range_count++][1] = start[next_row + right + 1];
		}
		else
		{
			ranges[range_count][0] = a + 1, ranges[range_count++][1] = start[slot + 1];
			for (const int near : {row + right, next_row + left, next_row + y, next_row + right})
				ranges[range_count][0] = start[near], ranges[range_count++][1] = start[near + 1];
		}
		for (int i = 0; i < range_count; i++)
			most += ranges[i][1] - ranges[i][0];
		if (most >= (int)pairs.size())				// one more than needed: add_pairs always writes
			pairs.resize(2 * most + 64);
		t_pair *out = &pairs[count];
		for (int i = 0; i < range_count; i++)
			out = add_pairs(crowd, a, ranges[i][0], ranges[i][1], out);
		count = out - pairs.data();
	}
	/* who is in the air touches nobody: no push, no fight, no fire */
	if (leapers)
		count = std::remove_if(pairs.begin(), pairs.begin() + count, [=](const t_pair &pair) {
			return (crowd->body[pair.a].flags | crowd->body[pair.b].flags) & BODY_FLIES; }) - pairs.begin();
	crowd->pair_count[stripe] = count;
}

static bool	push_pairs(t_ecs *ecs, int stripe)
{
	const t_crowd	*crowd = &ecs->crowd;
	const t_pair	*pairs = crowd->pairs[stripe].data();
	bool			pushed = false;

	for (int i = 0; i < crowd->pair_count[stripe]; i++)
	{
		const int		a = pairs[i].a, b = pairs[i].b;
		const glm::vec2	diff = crowd->pos[b] - crowd->pos[a];
		const float		dist2 = diff.x * diff.x + diff.y * diff.y;
		const float		radius = crowd->room[a] + crowd->room[b];

		if (dist2 >= radius * radius)
			continue;
		push_pair(ecs, a, b, diff, dist2, radius);
		pushed = true;
	}
	return pushed;
}

/* The player is never pushed */
static bool	push_from_player(t_ecs *ecs)
{
	t_crowd		*crowd = &ecs->crowd;
	const int	player_x = floor_int(ecs->player.x), player_y = floor_int(ecs->player.y);
	bool		pushed = false;

	const int	around = 1 + crowd->reach;			// 1: they can have been pushed out of their slot

	for (int x = player_x - around; x <= player_x + around; x++)
	for (int y = player_y - around; y <= player_y + around; y++)
	{
		const uint32_t slot = slot_of(crowd->side, x, y);

		for (int i = crowd->start[slot]; i < crowd->start[slot + 1]; i++)
		{
			const glm::vec2	diff = crowd->pos[i] - ecs->player;
			const float		dist2 = diff.x * diff.x + diff.y * diff.y;
			const float		radius = PLAYER_RADIUS + crowd->room[i];

			if (dist2 >= radius * radius || !(crowd->body[i].flags & BODY_PUSHED))
				continue;
			const glm::vec2 push = overlap(diff, dist2, radius, crowd->body[i].id);
			push_out(ecs, i, push);
			stop_toward(&crowd->body[i].v, glm::normalize(push));
			pushed = true;
		}
	}
	return pushed;
}

/*
A stripe writes on its rows and on the first row of the next stripe, two with giants. So all the even stripes
can work at the same time, then all the odd ones: no lock, and always the same result.
*/
static bool	push_stripes(t_ecs *ecs, int parity)
{
	t_crowd				*crowd = &ecs->crowd;
	const int			stripes = crowd->side / CROWD_ROWS;
	const int			grain = 1 + STRIPE_BODIES * stripes / (crowd->count + 1);
	std::atomic<bool>	pushed(false);

	workers_for(&ecs->workers, stripes / 2, grain, [&](int begin, int end) {
		for (int i = begin; i < end; i++)
		{
			if (push_pairs(ecs, 2 * i + parity))
				pushed.store(true, std::memory_order_relaxed);
		}
	});
	return pushed;
}

/* Back to the entities */
static void	write_back(t_ecs *ecs)
{
	t_crowd				*crowd = &ecs->crowd;
	std::atomic<int>	drift(0);

	workers_for(&ecs->workers, crowd->count, 8192, [&](int begin, int end) {
		int furthest = 0;

		for (int i = begin; i < end; i++)
		{
			const int		id = crowd->body[i].id;
			const glm::vec2	pos = crowd->pos[i], before = ecs->position[id];

			furthest = std::max(furthest, std::abs(floor_int(pos.x) - floor_int(before.x)));
			furthest = std::max(furthest, std::abs(floor_int(pos.y) - floor_int(before.y)));
			ecs->position[id] = pos;
			ecs->velocity[id].v = crowd->body[i].v;
		}
		int known = drift;
		while (known < furthest && !drift.compare_exchange_weak(known, furthest))
			;
	});
	crowd->drift = drift;
}

void	crowd_find_pairs(t_ecs *ecs)
{
	const int	stripes = ecs->crowd.side / CROWD_ROWS;

	if ((int)ecs->crowd.pairs.size() < stripes)
		ecs->crowd.pairs.resize(stripes);
	ecs->crowd.pair_count.resize(stripes);
	workers_for(&ecs->workers, stripes, 1 + STRIPE_BODIES * stripes / (ecs->crowd.count + 1), [=](int begin, int end) {
		for (int stripe = begin; stripe < end; stripe++)
			find_pairs(&ecs->crowd, stripe, ecs->settings.leapers > 0);
	});
}

#define FIRE_SALT	9		// of its random number

static void	spread_fire(t_ecs *ecs, int stripe)
{
	const t_crowd	*crowd = &ecs->crowd;
	const t_pair	*pairs = crowd->pairs[stripe].data();

	for (int i = 0; i < crowd->pair_count[stripe]; i++)
	{
		const int	a = pairs[i].a, b = pairs[i].b;

		if (!((crowd->body[a].flags ^ crowd->body[b].flags) & BODY_BURNS))	// nobody burns, or both
			continue;
		const int		id = crowd->body[crowd->body[a].flags & BODY_BURNS ? b : a].id;
		const glm::vec2	diff = crowd->pos[b] - crowd->pos[a];
		const float		radius = crowd->room[a] + crowd->room[b];

		if (diff.x * diff.x + diff.y * diff.y < radius * radius && ecs_has(ecs, id, COMP_CHASE | COMP_HEALTH)
			&& ecs_random_of(ecs, id, FIRE_SALT, 0, 1) < burn_chance(&ecs->settings))
			ecs->health[id].burn = burn_ticks(&ecs->settings);
	}
}

/* a hurts b. By its weight, as a blow to the player */
static void	hurt_rival(t_ecs *ecs, int a, int b, float damage)
{
	const float	size = ecs->crowd.body[a].radius / WALKER_RADIUS;
	const int	id = ecs->crowd.body[b].id;
	t_health	*health = &ecs->health[id];

	damage *= size * size;
	if (health->hp > 0 && health->hp <= damage)		// it falls where it is
		health->up = health->hit = 0;
	health->hp -= damage;
	ecs->chase[id].fights = true;
}

static void	fight(t_ecs *ecs, int stripe)
{
	const t_crowd	*crowd = &ecs->crowd;
	const t_pair	*pairs = crowd->pairs[stripe].data();
	const float		damage = ecs->settings.rival_damage * ECS_DT;

	for (int i = 0; i < crowd->pair_count[stripe]; i++)
	{
		const int		a = pairs[i].a, b = pairs[i].b, id_a = crowd->body[a].id, id_b = crowd->body[b].id;
		const glm::vec2	diff = crowd->pos[b] - crowd->pos[a];
		const float		radius = crowd->room[a] + crowd->room[b] + FIGHT_REACH;

		if (camp_of(&ecs->settings, id_a) == camp_of(&ecs->settings, id_b) || diff.x * diff.x + diff.y * diff.y >= radius * radius
			|| !ecs_has(ecs, id_a, COMP_CHASE | COMP_HEALTH) || !ecs_has(ecs, id_b, COMP_CHASE | COMP_HEALTH))
			continue;
		hurt_rival(ecs, a, b, damage);
		hurt_rival(ecs, b, a, damage);
	}
}

static void	count_healers(t_ecs *ecs, int stripe)
{
	const t_crowd	*crowd = &ecs->crowd;
	const t_pair	*pairs = crowd->pairs[stripe].data();

	for (int i = 0; i < crowd->pair_count[stripe]; i++)
	{
		const int		a = pairs[i].a, b = pairs[i].b, id_a = crowd->body[a].id, id_b = crowd->body[b].id;
		const bool		a_heals = heals(&ecs->settings, id_a), b_heals = heals(&ecs->settings, id_b);

		if (!a_heals && !b_heals)
			continue;
		const glm::vec2	diff = crowd->pos[b] - crowd->pos[a];
		const float		radius = crowd->room[a] + crowd->room[b] + FIGHT_REACH;

		if (camp_of(&ecs->settings, id_a) != camp_of(&ecs->settings, id_b) || diff.x * diff.x + diff.y * diff.y >= radius * radius
			|| !ecs_has(ecs, id_a, COMP_CHASE | COMP_HEALTH) || !ecs_has(ecs, id_b, COMP_CHASE | COMP_HEALTH))
			continue;
		ecs->chase[id_a].healers += b_heals;
		ecs->chase[id_b].healers += a_heals;
	}
}

/* Before the pushes: they do not touch any more after. The even then the odd stripes, as push_stripes */
static void	each_stripe(t_ecs *ecs, void (*work)(t_ecs *ecs, int stripe))
{
	const int stripes = ecs->crowd.side / CROWD_ROWS;

	for (int parity = 0; parity < 2; parity++)
		workers_for(&ecs->workers, stripes / 2, 1 + STRIPE_BODIES * stripes / (ecs->crowd.count + 1), [=](int begin, int end) {
			for (int i = begin; i < end; i++)
				work(ecs, 2 * i + parity);
		});
}

void	crowd_spread_fire(t_ecs *ecs)
{
	if (burn_ticks(&ecs->settings) > 0)
		each_stripe(ecs, spread_fire);
}

void	crowd_fight(t_ecs *ecs)
{
	if (ecs->settings.rivals > 0)
		each_stripe(ecs, fight);
}

/*
After the fights. The healers are counted first: the life has a limit, so what each one gives would depend on the order.
Who has just died stays dead.
*/
void	crowd_heal(t_ecs *ecs)
{
	if (ecs->settings.healers <= 0)
		return;
	each_stripe(ecs, count_healers);
	workers_for(&ecs->workers, ecs->crowd.count, 8192, [=](int begin, int end) {
		for (int i = begin; i < end; i++)
		{
			const int	id = ecs->crowd.body[i].id;

			if (!ecs_has(ecs, id, COMP_CHASE | COMP_HEALTH) || ecs->chase[id].healers == 0)
				continue;
			const float	most = walker_full_health(&ecs->settings, ecs->crowd.body[i].radius);
			float		*hp = &ecs->health[id].hp;

			if (*hp > 0 && *hp < most)
				*hp = glm::min(most, *hp + ecs->chase[id].healers * ecs->settings.heal_power * ECS_DT);
			ecs->chase[id].healers = 0;
		}
	});
}

void	crowd_push(t_ecs *ecs)
{
	bool	pushed = true;

	for (int pass = 0; pushed && pass < PUSH_PASSES; pass++)
	{
		pushed = push_stripes(ecs, 0);
		pushed |= push_stripes(ecs, 1);
		pushed |= push_from_player(ecs);
	}
	write_back(ecs);
}

/*** Looking for somebody ***/

int	crowd_first_on_line(const t_crowd *crowd, glm::vec2 from, glm::vec2 dir, float radius, float after,
		int after_id, float *distance, bool (*wanted)(const void *ctx, int id), const void *ctx)
{
	const float		reach = 0.5f * crowd->reach + radius + crowd->drift;		// 0.5: the biggest body, 1 with giants
	const glm::vec2	to = from + dir * *distance;
	const glm::vec2	low = glm::min(from, to), high = glm::max(from, to);
	int				target = -1;

	for (int x = floor_int(low.x - reach); x <= floor_int(high.x + reach); x++)
	{
		/* the part of the line that is close to this row */
		float y0 = low.y, y1 = high.y;
		if (fabsf(dir.x) > 0.001f)
		{
			const float a = from.y + dir.y * (x - reach - from.x) / dir.x;
			const float b = from.y + dir.y * (x + 1 + reach - from.x) / dir.x;
			y0 = glm::max(y0, glm::min(a, b));
			y1 = glm::min(y1, glm::max(a, b));
		}
		for (int y = floor_int(y0 - reach); y <= floor_int(y1 + reach); y++)
		{
			const uint32_t slot = slot_of(crowd->side, x, y);

			for (int i = crowd->start[slot]; i < crowd->start[slot + 1]; i++)
			{
				/* the center of the body, seen from the start: how far forward, and how far on the side */
				const int		id = crowd->body[i].id;
				const glm::vec2	way = crowd->pos[i] - from;
				const float		along = glm::dot(way, dir);
				const float		side = way.x * dir.y - way.y * dir.x;
				const float		touch = crowd->body[i].radius + radius;

				if (along < -touch || fabsf(side) >= touch)
					continue;
				/* where the line enters the circle */
				const float entry = glm::max(0.0f, along - sqrtf(touch * touch - side * side));
				if (entry < after || (entry == after && id <= after_id) || entry > *distance || (entry == *distance && (target < 0 || id > target))
					|| (along < 0 && glm::length(way) >= touch) || !wanted(ctx, id))
					continue;
				*distance = entry;
				target = id;
			}
		}
	}
	return target;
}
