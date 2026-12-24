#include <classes/ECS/Systems.hpp>

#include <cmath>

#define UNSTICK_RANGE	8

/* To [-PI, PI]. The angles are nearly always less than one turn away : no libm call. */
static float	wrap_angle(float angle)
{
	const float turn = 2 * (float)M_PI;

	if (fabsf(angle) > 1.4f * turn)
		return remainderf(angle, turn);
	if (angle > turn / 2)
		return angle - turn;
	if (angle < -turn / 2)
		return angle + turn;
	return angle;
}

/*
Entities placed in a wall (the chunk was generated after them) go to the nearest hole.
Nobody walks into a wall: so only the new ones can be in one, until the world changes.
*/
static void	sys_unstick(t_ecs *ecs)
{
	const bool changed = ecs->unstick_stamp != ecs->tiles.stamp;

	ecs->unstick_stamp = ecs->tiles.stamp;
	ecs_each_parallel(ecs, COMP_POSITION | COMP_COLLIDER | (changed ? 0 : COMP_NEW), [=](int id) {
		const float		radius = wall_radius(ecs->collider[id].radius);
		const glm::vec2	pos = ecs->position[id];
		float			best = INFINITY;

		ecs->mask[id] &= ~COMP_NEW;
		if (!(tiles_under_box(&ecs->tiles, pos, radius) & TILE_SOLID))
			return;
		for (int x = -UNSTICK_RANGE; x <= UNSTICK_RANGE; x++)
		for (int y = -UNSTICK_RANGE; y <= UNSTICK_RANGE; y++)
		{
			const glm::vec2	hole = glm::floor(pos) + glm::vec2(x + 0.5f, y + 0.5f);
			const float		dist = glm::length(hole - pos);
			if (dist >= best || tiles_under_box(&ecs->tiles, hole, radius))
				continue;
			best = dist;
			ecs->position[id] = hole;
		}
		ecs->last_pose[id].pos = ecs->position[id];		// a jump, not a move
	});
}

/* Blocked by the terrain : go around it for a moment. dir is the way to the player. */
static void	start_detour(t_ecs *ecs, int id, glm::vec2 dir)
{
	t_chase				*chase = &ecs->chase[id];
	const t_collider	*collider = &ecs->collider[id];

	if (collider->hit.x && collider->hit.y)
	{
		/* in a corner : walk back on one axis, random so it can't loop forever */
		const int axis = ecs_random_of(ecs, id, 0, 0, 1) < 0.5f ? 0 : 1;
		chase->detour_dir = glm::vec2(0);
		chase->detour_dir[axis] = dir[axis] > 0 ? -1 : 1;
		chase->detour_time = ecs_random_of(ecs, id, 1, 0.4f, 1.2f);
		return;
	}
	const int side = collider->hit.x ? 1 : 0;	// the free axis
	if (chase->detour_time > 0 || fabsf(dir[side]) >= 0.5f)
		return;
	float sign = id % 2 ? 1 : -1;
	if (fabsf(dir[side]) > 0.05f)
		sign = dir[side] > 0 ? 1 : -1;
	chase->detour_dir = dir * 0.3f;
	chase->detour_dir[side] = sign;
	chase->detour_time = 0.4f;
}

/* to_player has a length of 1, or 0 on the player */
static glm::vec2	chase_line(t_ecs *ecs, int id, glm::vec2 to_player)
{
	t_chase *chase = &ecs->chase[id];

	if (ecs->collider[id].hit.x || ecs->collider[id].hit.y)
		start_detour(ecs, id, to_player);
	if (chase->detour_time <= 0)
		return to_player;
	chase->detour_time -= ECS_DT;
	return chase->detour_dir;
}

/* Against a wall, it follows the arrows exactly for a moment: they never touch a corner */
#define STRICT_TIME	0.5f

/*
A crowd can lock a door of one block: two walkers side by side in front of it, the others pushing them from each side.
So who is stuck against a wall gets thinner for the others, until it moves again.
*/
#define STUCK_TIME		0.5f		// seconds before it gets thinner
#define SQUEEZE_SPEED	0.5f		// blocks per second
#define SQUEEZE_MAX		0.2f		// blocks

static void	squeeze(t_ecs *ecs, int id)
{
	t_chase		*chase = &ecs->chase[id];
	t_collider	*collider = &ecs->collider[id];
	const bool	slow = glm::length(ecs->velocity[id].v) < 0.3f * chase->speed;

	chase->stuck_time = slow && chase->detour_time > 0 ? chase->stuck_time + ECS_DT : 0;
	collider->squeeze += (chase->stuck_time > STUCK_TIME ? SQUEEZE_SPEED : -SQUEEZE_SPEED) * ECS_DT;
	collider->squeeze = glm::clamp(collider->squeeze, 0.0f, SQUEEZE_MAX);
}

static glm::vec2	chase_flow(t_ecs *ecs, int id, glm::vec2 to_player)
{
	t_chase		*chase = &ecs->chase[id];
	const bool	blocked = ecs->collider[id].hit.x || ecs->collider[id].hit.y;
	const bool	strict = blocked || chase->detour_time > 0;
	glm::vec2	dir;

	if (!flow_direction(&ecs->flow, ecs->position[id], ecs->player, strict, &dir)
		&& !flow_direction(&ecs->far_flow.fields[ecs->far_flow.ready], ecs->position[id], ecs->player, strict, &dir))
	{
		squeeze(ecs, id);
		return chase_line(ecs, id, to_player);		// detour_time is not touched: this one starts its own detour
	}
	if (blocked)
		chase->detour_time = STRICT_TIME;
	if (chase->detour_time > 0)
		chase->detour_time -= ECS_DT;
	squeeze(ecs, id);
	chase->detour_dir = dir;
	return dir;
}

/* To add a way to chase: a name in e_chase, a function like these two, its line here */
static glm::vec2	(*const g_chases[CHASE_COUNT])(t_ecs *ecs, int id, glm::vec2 to_player) = {
	chase_line,
	chase_flow,
};

/* The arrows, if somebody needs them */
static void	sys_flow(t_ecs *ecs)
{
	if (ecs->settings.chase != CHASE_FLOW)
		return;
	bool needed = ecs->driver != NULL;
	for (int id = 0; id < ecs->end && !needed; id++)
		needed = ecs_has(ecs, id, COMP_CHASE);
	if (!needed)
		return;
	flow_update(&ecs->flow, &ecs->tiles, ecs->player, ecs->settings.flow_radius);
	far_flow_update(&ecs->far_flow, &ecs->tiles, ecs->player, ecs->settings.flow_far);
}

static t_hunt_cell	*hunt_cell(t_ecs *ecs, glm::ivec2 cell, int camp)
{
	return &ecs->hunt_cells[2 * ((cell.x & (HUNT_SIDE - 1)) * HUNT_SIDE + (cell.y & (HUNT_SIDE - 1))) + camp];
}

static bool	hunts(const t_ecs *ecs)
{
	return ecs->settings.rivals > 0 && ecs->settings.hunt_range > 0;
}

/* The first system: before anybody moves, even out of a block. The GPU does all the moves of a walker together, after its count */
static void	sys_camps(t_ecs *ecs)
{
	if (!hunts(ecs))
		return;
	ecs->hunt_cells.assign(2 * HUNT_SIDE * HUNT_SIDE, t_hunt_cell());
	ecs_each_parallel(ecs, COMP_POSITION | COMP_CHASE, [=](int id) {
		const glm::ivec2	cell = glm::ivec2(glm::floor(ecs->position[id] / (float)HUNT_CELL));
		const glm::ivec2	place = glm::ivec2((ecs->position[id] - glm::vec2(cell * HUNT_CELL)) * HUNT_UNIT);
		t_hunt_cell			*sum = hunt_cell(ecs, cell, camp_of(&ecs->settings, id));

		__atomic_fetch_add(&sum->count, 1, __ATOMIC_RELAXED);
		__atomic_fetch_add(&sum->x, place.x, __ATOMIC_RELAXED);
		__atomic_fetch_add(&sum->y, place.y, __ATOMIC_RELAXED);
	});
}

/* The way to the middle of the closest group of enemies. false: they are too far, or the player is closer */
static bool	hunt(t_ecs *ecs, int id, float player_dist, glm::vec2 *dir)
{
	const glm::vec2		pos = ecs->position[id];
	const glm::ivec2	middle = glm::ivec2(glm::floor(pos / (float)HUNT_CELL));
	const int			enemy = 1 - camp_of(&ecs->settings, id);
	float				closest = glm::min(player_dist, ecs->settings.hunt_range);
	bool				found = false;

	for (int x = middle.x - 1; x <= middle.x + 1; x++)
	for (int y = middle.y - 1; y <= middle.y + 1; y++)
	{
		const t_hunt_cell	*sum = hunt_cell(ecs, glm::ivec2(x, y), enemy);
		if (sum->count == 0)
			continue;
		const glm::vec2		way = glm::vec2(x, y) * (float)HUNT_CELL + glm::vec2(sum->x, sum->y) / (sum->count * HUNT_UNIT) - pos;
		const float			dist = glm::length(way);

		if (dist >= closest || dist < 0.001f)
			continue;
		closest = dist;
		*dir = way / dist;
		found = true;
	}
	return found;
}

/*
The way, bent by the poison of the last tick: never toward more of it, but along its side. Who comes straight at it goes left or right.
It does not see the walls, that have no poison: against one it follows its usual way
*/
static void	avoid_poison(const t_ecs *ecs, int id, glm::vec2 *dir)
{
	const glm::vec2	pos = ecs->position[id];
	const auto		at = [&](float x, float y) { return poison_at(&ecs->poison, pos + glm::vec2(x, y)); };
	const glm::vec2	less(at(-1, 0) - at(1, 0), at(0, -1) - at(0, 1));
	const float		slope = glm::length(less);

	if (slope < POISON_FELT)
		return;
	const glm::vec2	out = less / slope;
	const float		toward = -glm::dot(*dir, out);

	if (toward <= 0)
		return;
	glm::vec2		side = *dir + out * toward;

	if (glm::length(side) < 0.2f)
		side = glm::vec2(-out.y, out.x) * (id & 1 ? 1.0f : -1.0f);
	*dir = glm::normalize(glm::normalize(side) + out * 0.5f);
}

static void	sys_chase(t_ecs *ecs)
{
	const bool	hunting = hunts(ecs) && !ecs->hunt_cells.empty();

	ecs_each_parallel(ecs, COMP_POSITION | COMP_VELOCITY | COMP_ROTATION | COMP_CHASE, [=](int id) {
		const bool climbs = ecs->chase[id].stuck_time < 0;

		if (climbs || staggers(&ecs->settings, ecs->health[id].hurt_time))		// only the others can move it
		{
			if (climbs)
				ecs->chase[id].stuck_time = glm::min(0.0f, ecs->chase[id].stuck_time + ECS_DT);
			ecs->velocity[id].v -= ecs->velocity[id].v * glm::min(1.0f, 6 * ECS_DT);
			return;
		}
		const glm::vec2	to_player = ecs->player - ecs->position[id];
		const float		dist = glm::length(to_player);
		const bool		blocked = ecs->collider[id].hit.x || ecs->collider[id].hit.y;
		glm::vec2		dir = g_chases[ecs->settings.chase](ecs, id,
			dist > 0.001f ? to_player / dist : glm::vec2(0));

		if (hunting && !blocked)						// against a wall it follows the way to the player, that goes around
			hunt(ecs, id, dist, &dir);
		if (ecs->poison.on && !blocked && is_wary(&ecs->settings, id))
			avoid_poison(ecs, id, &dir);

		/* blend, so the push of an explosion is not erased at once */
		glm::vec2 *v = &ecs->velocity[id].v;
		const float	speed = ecs->chase[id].speed * (leap_tick(&ecs->settings, ecs->tick, id) > 0 ? LEAP_SPEED : 1);
		*v += (dir * speed - *v) * glm::min(1.0f, 6 * ECS_DT);
		if (dist > 0.001f)
			ecs->rotation[id].target = atan2f(dir.x, dir.y);
	});
}

static void	sys_move(t_ecs *ecs)
{
	ecs_each_parallel(ecs, COMP_POSITION | COMP_VELOCITY | COMP_COLLIDER, [=](int id) {
		t_velocity	*velocity = &ecs->velocity[id];
		t_collider	*collider = &ecs->collider[id];

		velocity->v *= glm::max(0.0f, 1 - velocity->drag * ECS_DT);
		tiles_move_box(&ecs->tiles, &ecs->position[id], velocity->v * ECS_DT, wall_radius(collider->radius), &collider->hit);
		if (collider->hit.x)
			velocity->v.x = 0;
		if (collider->hit.y)
			velocity->v.y = 0;
	});
}

/*** Push : see Crowd.hpp ***/

static void	sys_push(t_ecs *ecs)
{
	crowd_sort(ecs);
	crowd_find_pairs(ecs);
	crowd_spread_fire(ecs);
	crowd_fight(ecs);
	crowd_heal(ecs);
	crowd_push(ecs);
}

/*** Bombs and life ***/

#define THROW_MAX	9.0f		// blocks per second: how fast a hit can throw a body

static void	dig_blast(t_ecs *ecs, const t_blast *blast, glm::vec2 bomb)
{
	const glm::vec2	middle = blast_middle(bomb);
	const float		reach = blast->length + 0.5f, half = blast_half_width(blast);

	tiles_dig_disc(&ecs->tiles, bomb, blast->radius);
	if (blast->length <= 0)
		return;
	tiles_dig_box(&ecs->tiles, middle, glm::vec2(reach, half));
	tiles_dig_box(&ecs->tiles, middle, glm::vec2(half, reach));
}

static void	explode(t_ecs *ecs, int bomb)
{
	const glm::vec2	center = ecs->position[bomb];
	const t_blast	blast = ecs->bomb[bomb].blast;
	const float		push = ecs->settings.bomb_push;

	ecs_kill(ecs, bomb);
	ecs->explosions[ecs->explosion_count++ % ECS_MAX_EXPLOSIONS] = {center, blast, push};
	dig_blast(ecs, &blast, center);
	if (ecs->driver)
		ecs->driver->add_blast(ecs->driver->ctx, &ecs->explosions[(ecs->explosion_count - 1) % ECS_MAX_EXPLOSIONS]);
	if (ecs->settings.poison_damage > 0)
		poison_add(&ecs->poison, &ecs->tiles, ecs->player, center, blast.radius);

	ECS_EACH(ecs, id, COMP_POSITION)
	{
		glm::vec2	way;
		const float	power = blast_power(&blast, center, ecs->position[id], &way);
		if (power <= 0)
			continue;

		if (ecs_has(ecs, id, COMP_VELOCITY))
			ecs->velocity[id].v += way * (push * (0.33f + power));
		if (ecs_has(ecs, id, COMP_BOMB))				// chain reaction
			ecs->bomb[id].fuse = glm::min(ecs->bomb[id].fuse, 0.15f);
		if (!ecs_has(ecs, id, COMP_HEALTH))
			continue;
		ecs->health[id].hp -= ecs->settings.bomb_damage * power;
		ecs->health[id].hurt_time = hurt_for(&ecs->settings, 0.3f);
		if (ecs_has(ecs, id, COMP_CHASE) && ecs->settings.burn_time > 0)
			ecs->health[id].burn = burn_ticks(&ecs->settings);
		ecs->health[id].up = push * (0.2f + 0.4f * power);
		ecs->health[id].hit = 0;
	}
}

static void	sys_bomb(t_ecs *ecs)
{
	ECS_EACH(ecs, id, COMP_POSITION | COMP_BOMB)
	{
		ecs->bomb[id].fuse -= ECS_DT;
		if (ecs->bomb[id].fuse <= 0)
			explode(ecs, id);
	}
}

/*** Walkers that explode ***/

static void	add_burst(t_ecs *ecs, glm::vec2 pos)
{
	ecs->burst_hits += (uint32_t)(BLOW_UNIT * burst_power(glm::distance(pos, ecs->player)) + 0.5f);
	if (ecs->burst_cells.empty())
		ecs->burst_cells.assign(BURST_SIDE * BURST_SIDE, -1);
	int *first = &ecs->burst_cells[burst_cell(glm::ivec2(glm::floor(pos / (float)BURST_CELL)))];
	ecs->bursts.push_back({pos, *first});
	*first = (int)ecs->bursts.size() - 1;
}

/* All the bursts of the last tick on one walker */
static void	hurt_by_bursts(t_ecs *ecs, int id)
{
	const glm::vec2		pos = ecs->position[id];
	const glm::ivec2	low = glm::ivec2(glm::floor((pos - BURST_RADIUS) / (float)BURST_CELL));
	const glm::ivec2	high = glm::ivec2(glm::floor((pos + BURST_RADIUS) / (float)BURST_CELL));
	t_health			*health = &ecs->health[id];
	glm::vec2			push(0);
	float				total = 0, most = 0;

	for (int x = low.x; x <= high.x; x++)
	for (int y = low.y; y <= high.y; y++)
		for (int i = ecs->burst_cells[burst_cell(glm::ivec2(x, y))]; i >= 0; i = ecs->bursts[i].next)
		{
			const glm::vec2	way = pos - ecs->bursts[i].pos;
			const float		dist = glm::length(way), power = burst_power(dist);

			if (power <= 0)
				continue;
			push += dist > 0.001f ? way / dist * (BURST_PUSH * (0.33f + power)) : glm::vec2(0);
			total += power;
			most = glm::max(most, power);
		}
	if (total <= 0)
		return;
	glm::vec2	*v = &ecs->velocity[id].v;
	*v += push;
	if (glm::length(*v) > BURST_FASTEST)
		*v *= BURST_FASTEST / glm::length(*v);
	health->hp -= ecs->settings.burst_damage * total;
	health->hurt_time = hurt_for(&ecs->settings, 0.3f);
	health->up = BURST_PUSH * (0.2f + 0.4f * most);
	health->hit = 0;
}

static void	sys_burst(t_ecs *ecs)
{
	if (ecs->bursts.empty())
		return;
	ecs_each_parallel(ecs, COMP_POSITION | COMP_VELOCITY | COMP_CHASE | COMP_HEALTH, [=](int id) {
		hurt_by_bursts(ecs, id);
	});
	bursts_forget(ecs);
}

/*** Bullets ***/

#define BULLET_RADIUS	0.1f
#define TARGET			(COMP_POSITION | COMP_COLLIDER | COMP_HEALTH)

static bool	was_hit(const t_bullet *bullet, uint32_t birth)
{
	for (int i = 0; i < BULLET_HITS && i < bullet->hit_count; i++)
		if (bullet->hits[i] == birth)
			return true;
	return false;
}

typedef struct s_search
{
	const t_ecs		*ecs;
	const t_bullet	*bullet;
}	t_search;

/* Alive, and not hit yet by this bullet. Killed in this tick by another bullet: this one is for the next entity */
static bool	is_target(const void *ctx, int id)
{
	const t_search *search = (const t_search *)ctx;

	return ecs_has(search->ecs, id, TARGET) && search->ecs->health[id].hp > 0 && !was_hit(search->bullet, search->ecs->birth[id]);
}

static void	hit_target(t_ecs *ecs, t_bullet *bullet, int target, glm::vec2 pos, glm::vec2 dir)
{
	bullet->hits[bullet->hit_count++ % BULLET_HITS] = ecs->birth[target];
	ecs->impacts[ecs->impact_count++ % ECS_MAX_IMPACTS] = {pos, false};
	ecs->health[target].hp -= bullet->damage;
	ecs->health[target].hurt_time = hurt_for(&ecs->settings, 0.15f);
	ecs->health[target].up = 1.5f;
	ecs->health[target].hit = BULLET_HEIGHT;
	if (!ecs_has(ecs, target, COMP_VELOCITY))
		return;
	/* a small push, stronger with a bigger gun. The last one throws the body away */
	if (ecs->health[target].hp > 0)
		ecs->velocity[target].v += dir * bullet->damage * 0.08f;
	else
		ecs->velocity[target].v = dir * (4 + bullet->damage * 0.03f);
}

/* All the way of the tick is checked : a fast bullet does not jump over anything */
static void	sys_bullet(t_ecs *ecs)
{
	ECS_EACH(ecs, id, COMP_POSITION | COMP_BULLET)
	{
		t_bullet		*bullet = &ecs->bullet[id];
		const t_search	search = {ecs, bullet};

		if (bullet->range <= 0)		// it stopped in the last tick, and was drawn there
		{
			ecs_kill(ecs, id);
			continue;
		}
		const float		speed = glm::length(bullet->v);
		const glm::vec2	dir = bullet->v / speed;
		const glm::vec2	from = ecs->position[id];
		const float		way = glm::min(speed * ECS_DT, bullet->range);
		/* the wall first: only the entities in front of it can still be hit */
		float			end = tiles_ray(&ecs->tiles, from, dir, way);
		const bool		wall = end < way;
		float			last = 0;			// where the last hit was, and who: the next one is after them
		int				last_id = -1;
		bool			stopped = false;

		/* from the closest to the furthest, until one stops it */
		while (!stopped)
		{
			float		distance = end;
			const int	target = crowd_first_on_line(&ecs->crowd, from, dir, BULLET_RADIUS, last, last_id,
				&distance, is_target, &search);

			if (target < 0)
				break;
			hit_target(ecs, bullet, target, from + dir * distance, dir);
			last = distance;
			last_id = target;
			stopped = ecs_random(ecs, 0, 1) >= pierce_chance(&bullet->pierce, bullet->hit_count);
			if (stopped)
				end = distance;
		}
		ecs->position[id] = from + dir * end;
		bullet->range = wall || stopped ? 0 : bullet->range - way;
		if (wall && !stopped)
			ecs->impacts[ecs->impact_count++ % ECS_MAX_IMPACTS] = {ecs->position[id], true};
	}
}

/* Turn toward the target by the shortest way */
static void	sys_rotate(t_ecs *ecs)
{
	ecs_each_parallel(ecs, COMP_ROTATION, [=](int id) {
		t_rotation	*rotation = &ecs->rotation[id];
		const float	max = rotation->turn_speed * ECS_DT;
		const float	diff = wrap_angle(rotation->target - rotation->yaw);

		rotation->yaw = wrap_angle(rotation->yaw + glm::clamp(diff, -max, max));
	});
}

static void	sys_fire(t_ecs *ecs)
{
	const float damage = ecs->settings.burn_damage * ECS_DT;

	ecs_each_parallel(ecs, COMP_CHASE | COMP_HEALTH, [=](int id) {
		t_health *health = &ecs->health[id];

		if (health->burn <= 0)
			return;
		health->burn--;
		if (health->hp > 0 && health->hp <= damage)		// it falls where it is, whatever hit it before
			health->up = health->hit = 0;
		health->hp -= damage;
	});
}

/* Without hp, an entity leaves the ECS. Its body goes on in the main thread (Ragdoll.hpp) */
static void	die(t_ecs *ecs, int id)
{
	const t_health	*health = &ecs->health[id];
	const t_render	*render = &ecs->render[id];
	glm::vec2		v = ecs->velocity[id].v;

	const bool		burst = ecs_has(ecs, id, COMP_CHASE) && explodes(&ecs->settings, id);

	if (glm::length(v) > THROW_MAX)
		v *= THROW_MAX / glm::length(v);
	if (burst)
		add_burst(ecs, ecs->position[id]);
	ecs->deaths[ecs->death_count++ % ECS_MAX_DEATHS] = {ecs->position[id], ecs->rotation[id].yaw,
		render->phase, render->swing, render->scale, glm::vec3(v.x, health->up, v.y), health->hit,
		ecs_has(ecs, id, COMP_CHASE) ? attack_raise(ecs->chase[id].attack) : 0, burst, false,
		ecs_has(ecs, id, COMP_CHASE) ? clothes_of(&ecs->settings, id) : 0};
	ecs_kill(ecs, id);
}

/* The deaths are numbered, so they are written one by one, in the order of the ids: only where there are some */
/* The gas moves, then it hurts. The GPU does the same for its walkers in poison.glsl */
static void	sys_poison(t_ecs *ecs)
{
	const int power = poison_power(&ecs->settings);

	if (power <= 0 && ecs->poison.on)
		poison_clear(&ecs->poison);
	poison_tick(&ecs->poison, &ecs->tiles, ecs->player, ecs->settings.poison_time);
	if (!ecs->poison.on)
		return;
	ecs_each_parallel(ecs, COMP_POSITION | COMP_HEALTH, [=](int id) {
		t_health	*health = &ecs->health[id];
		const float	damage = (poison_at(&ecs->poison, ecs->position[id]) * power >> 12) / 1024.0f;

		if (health->hp > 0 && health->hp <= damage)		// as sys_fire: it falls where it is
			health->up = health->hit = 0;
		health->hp -= damage;
	});
}

static void	sys_health(t_ecs *ecs)
{
	std::atomic<bool> dead[ECS_MAX_ENTITIES / ECS_GRAIN + 1] = {};

	ecs_each_parallel(ecs, COMP_HEALTH, [&](int id) {
		if (ecs->health[id].hurt_time > 0)
			ecs->health[id].hurt_time -= ECS_DT;
		if (ecs->health[id].hp <= 0)
			dead[id / ECS_GRAIN].store(true, std::memory_order_relaxed);
	});
	for (int id = 0; id < ecs->end; id++)
	{
		if (!dead[id / ECS_GRAIN])
			id |= ECS_GRAIN - 1;			// to the next block
		else if (ecs_has(ecs, id, COMP_HEALTH) && ecs->health[id].hp <= 0)
			die(ecs, id);
	}
}

/* The walkers that are close enough hit the player, or each other. Everybody has the same rhythm, but not the same start */
static void	sys_attack(t_ecs *ecs)
{
	std::atomic<uint32_t> blows(0);

	const bool				attacks = ecs->settings.walker_damage > 0;

	if (!attacks && ecs->settings.rivals <= 0)
		return;
	ecs_each_parallel(ecs, COMP_POSITION | COMP_COLLIDER | COMP_CHASE, [&](int id) {
		int			*attack = &ecs->chase[id].attack;
		const float	radius = ecs->collider[id].radius;
		const bool	close = attacks && glm::distance(ecs->position[id], ecs->player) < PLAYER_RADIUS + radius + ATTACK_REACH;
		const bool	fights = ecs->chase[id].fights;		// its arms move, crowd_fight has hurt the other one

		ecs->chase[id].fights = false;
		if (staggers(&ecs->settings, ecs->health[id].hurt_time))
		{
			*attack = 0;
			return;
		}
		if (ecs->chase[id].stuck_time < 0 || (*attack == 0 && !close && !fights))
			return;
		*attack = (*attack + 1) % ATTACK_END;
		if (*attack == ATTACK_BLOW && close)
			blows += (uint32_t)(BLOW_UNIT * radius * radius / (WALKER_RADIUS * WALKER_RADIUS) + 0.5f);
	});
	ecs->blows += blows;
}

static void	fly_spit(t_ecs *ecs, int id, bool *in_puddle)
{
	t_bullet		*spit = &ecs->bullet[id];
	const glm::vec2	from = ecs->position[id], dir = spit->v / SPIT_SPEED;
	const float		way = glm::min(SPIT_SPEED * ECS_DT, spit->range);

	if (spit->range < 0)			// a puddle
	{
		*in_puddle |= glm::distance(from, ecs->player) < PLAYER_RADIUS + PUDDLE_RADIUS;
		if (++spit->range >= 0)
			ecs_kill(ecs, id);
		return;
	}
	if (spit->range <= 0)			// it stopped in the last tick, and was drawn there
	{
		ecs_kill(ecs, id);
		return;
	}
	float		end = tiles_ray(&ecs->tiles, from, dir, way);
	const float	closest = glm::clamp(glm::dot(ecs->player - from, dir), 0.0f, end);
	const bool	hit = glm::distance(from + dir * closest, ecs->player) < PLAYER_RADIUS + SPIT_RADIUS;

	ecs->spit_hits += hit;
	spit->range = hit || end < way ? 0 : spit->range - way;
	if (!hit && spit->range <= 0)
		spit->range = -puddle_ticks(&ecs->settings);
	ecs->position[id] = from + dir * (hit ? closest : end);
}

/* Not through the walls: they only spit when they see the player */
static void	sys_spit(t_ecs *ecs)
{
	bool in_puddle = false;

	ECS_EACH(ecs, id, COMP_POSITION | COMP_SPIT)
		fly_spit(ecs, id, &in_puddle);
	ecs->puddle_hits += in_puddle;
	if (ecs->settings.spitters <= 0)
		return;
	for (int id = 0, end = ecs->end; id < end; id++)		// not the ones that are added here
	{
		if (!spits_now(&ecs->settings, ecs->tick, id) || !ecs_has(ecs, id, COMP_POSITION | COMP_CHASE)
			|| ecs->chase[id].stuck_time < 0 || staggers(&ecs->settings, ecs->health[id].hurt_time))
			continue;
		const glm::vec2	to_player = ecs->player - ecs->position[id];
		const float		dist = glm::length(to_player);

		if (dist < SPIT_CLOSE || dist > ecs->settings.spit_range
			|| tiles_ray(&ecs->tiles, ecs->position[id], to_player / dist, dist) < dist)
			continue;
		ecs_spawn_spit(ecs, ecs->position[id], to_player / dist, dist);
	}
}

/* The legs follow the real speed : a blocked entity does not walk */
static void	sys_animate(t_ecs *ecs)
{
	ecs_each_parallel(ecs, COMP_VELOCITY | COMP_RENDER, [=](int id) {
		t_render	*render = &ecs->render[id];
		const float	speed = glm::length(ecs->velocity[id].v);
		const float	swing = glm::min(1.0f, speed / 2.5f);

		render->swing += (swing - render->swing) * glm::min(1.0f, 8 * ECS_DT);
		render->phase = wrap_angle(render->phase + glm::min(speed, 5.0f) * 4.2f / render->scale * ECS_DT);
	});
}

const t_system	g_systems[] = {
	{"camps",		sys_camps},
	{"unstick",		sys_unstick},
	{"flow",		sys_flow},
	{"chase",		sys_chase},
	{"move",		sys_move},
	{"push",		sys_push},
	{"bomb",		sys_bomb},
	{"burst",		sys_burst},
	{"bullet",		sys_bullet},
	{"poison",		sys_poison},
	{"rotate",		sys_rotate},
	{"fire",		sys_fire},
	{"health",		sys_health},
	{"attack",		sys_attack},
	{"spit",		sys_spit},
	{"animate",		sys_animate},
};
const int		g_system_count = sizeof(g_systems) / sizeof(g_systems[0]);
static_assert(sizeof(g_systems) / sizeof(g_systems[0]) <= ECS_MAX_SYSTEMS, "ECS_MAX_SYSTEMS");
