/*
Bullets and bombs in a big crowd: exactly who had to be hit is hit.
What had to happen is computed here, by looking at everybody, never with the engine. See docs/stress-tests.md.
*/
#include "framework/stress.hpp"

#include <algorithm>
#include <cmath>
#include <map>

#define LIFE	1000000.0f		// nobody dies: what is lost says how many times they were hit

/*** Bullets ***/

/* where the line enters the circle, INFINITY if it does not */
static float	circle_entry(glm::vec2 from, glm::vec2 dir, glm::vec2 center, float radius)
{
	const glm::dvec2	to = glm::dvec2(center) - glm::dvec2(from), way = glm::normalize(glm::dvec2(dir));
	const double		along = glm::dot(to, way), off = glm::dot(to, to) - along * along;

	if (glm::length(to) < radius)
		return 0;
	if (along < 0 || off >= (double)radius * radius)
		return INFINITY;
	return (float)(along - std::sqrt(radius * radius - off));
}

typedef struct s_way
{
	std::vector<int>	hit;		// from the closest
	bool				wall;		// it ends on a wall
}	t_way;

/* Everybody on the way of a bullet, in front of the wall. bigger: added to their size, to know if the answer is sure */
static t_way	find_way(const t_ecs *ecs, const t_land *land, glm::vec2 from, float yaw, float range, float bigger)
{
	const glm::vec2						dir(std::sin(yaw), std::cos(yaw));
	const float							end = land_ray(land, from, dir, range);
	std::vector<std::pair<float, int>>	found;
	t_way								way = {{}, end < range};

	ECS_EACH(ecs, id, COMP_POSITION | COMP_COLLIDER | COMP_HEALTH)
	{
		const float entry = circle_entry(from, dir, ecs->position[id], BULLET_ROOM + bigger);

		if (entry < end + bigger)
			found.push_back({entry, id});
	}
	std::sort(found.begin(), found.end());
	for (const auto &one : found)
		way.hit.push_back(one.second);
	return way;
}

/* the first_only first ones are the same if everything is a bit bigger, smaller, or turned */
static bool	is_sure(const t_ecs *ecs, const t_land *land, glm::vec2 from, float yaw, float range, bool first_only, const t_way *way)
{
	for (int i = 0; i < 4; i++)
	{
		t_way other = find_way(ecs, land, from, yaw + (i & 1 ? 2e-4f : -2e-4f), range, i & 2 ? 0.002f : -0.002f);

		if (first_only && other.hit.size() && way->hit.size() ? other.hit[0] != way->hit[0]
			: other.hit != way->hit || other.wall != way->wall)
			return false;
	}
	return true;
}

/* where a gun can be: not in a stone, not in somebody */
static glm::vec2	free_place(const t_ecs *ecs, const t_land *land, t_dice *random, float radius)
{
	while (true)
	{
		const glm::vec2 at(dice(random, -radius, radius), dice(random, -radius, radius));
		bool			ok = !land_solid(land, (int)std::floor(at.x), (int)std::floor(at.y));

		for (int id = 0; id < ecs->end && ok; id++)
			ok = glm::length(ecs->position[id] - at) > BULLET_ROOM + 0.01f;
		if (ok)
			return at;
	}
}

/*
All the shots leave at once, in a crowd with stones, at every speed and range. pierce: they go through everybody.
standing: real walkers that do not touch each other, all in one tick because a bullet pushes who it hits.
*/
static void	check_shots(int targets, int shots, bool pierce, bool standing)
{
	const float			radius = std::sqrt((float)targets) * (standing ? 0.5f : 0.6f);
	const int			side = (int)std::ceil(std::sqrt((float)targets));
	std::map<int, int>	expected;
	int					impacts = 0, walls = 0, misses = 0, unsure = 0;
	t_land				land;
	t_dice				random(pierce ? 11 : 7);

	land_make(&land, glm::vec2(0), (int)radius + 60, false);
	if (!standing)
		land_stones(&land, 3, glm::vec2(0), 2);
	t_ecs *ecs = land_ecs(&land, FAR_AWAY);
	for (int i = 0; i < targets; i++)
	{
		if (standing)
			spawn_standing(ecs, glm::vec2(i % side, i / side) - side / 2.0f
				+ glm::vec2(dice(&random, 0, 0.27f), dice(&random, 0, 0.27f)));
		else
			spawn_target(ecs, glm::vec2(dice(&random, -radius, radius), dice(&random, -radius, radius)), LIFE);
	}
	ECS_EACH(ecs, id, COMP_HEALTH)
		ecs->health[id].hp = LIFE;
	if (!standing)
		ecs_tick(ecs);								// who was in a stone goes out
	for (int shot = 0; shot < shots; )
	{
		const glm::vec2	from = free_place(ecs, &land, &random, radius);
		const float		yaw = dice(&random, -3.14f, 3.14f);
		const float		range = dice(&random, 2, 40);
		const float		speed = standing ? 900 : std::exp(dice(&random, std::log(20.0f), std::log(900.0f)));
		const t_way		way = find_way(ecs, &land, from, yaw, range, 0);

		if (!is_sure(ecs, &land, from, yaw, range, !pierce, &way))
		{
			unsure++;
			continue;
		}
		const t_shot order = {from, glm::vec2(std::sin(yaw), std::cos(yaw)), 1, 0, speed, range, 1, glm::vec3(0),
			pierce ? t_pierce{1000, 1000, 100} : t_pierce{0, 0, 100}};
		ecs_spawn_bullets(ecs, &order);
		shot++;
		for (size_t i = 0; i < way.hit.size() && (i == 0 || pierce); i++, impacts++)
			expected[way.hit[i]]++;
		walls += way.wall && (pierce || way.hit.empty());
		misses += way.hit.empty() && !way.wall;
	}
	CHECK_EQ(ecs_count(ecs, COMP_BULLET), shots);
	for (int tick = 0; tick < 60 && ecs_count(ecs, COMP_BULLET); tick++)
	{
		ecs_tick(ecs);
		if (standing && tick == 0)
			CHECK_EQ(ecs->impact_count, impacts + walls);
	}
	int wrong = 0;
	ECS_EACH(ecs, id, COMP_HEALTH)
		wrong += LIFE - ecs->health[id].hp != (expected.count(id) ? expected[id] : 0);
	test_log("%d shots at %d: %d hits, %d walls, %d nothing, %d wrong (%d shots were too close to say)",
		shots, targets, impacts, walls, misses, wrong, unsure);
	CHECK_EQ(wrong, 0);
	CHECK_EQ(ecs->impact_count, impacts + walls);
	CHECK_EQ(ecs_count(ecs, COMP_BULLET), 0);
	CHECK_EQ(ecs_count(ecs, COMP_HEALTH), targets);
	/* the test is worth something: everything happened */
	CHECK_GT(impacts, shots / 2);
	CHECK_GT(misses, 0);
	if (!standing)
		CHECK_GT(walls, 0);
	ecs_free(ecs);
}

/*** Bombs ***/

/* how much it hurts there, 0..1, and where it pushes. Negative on the edge: too close to say */
static float	blast_at(const t_blast *blast, glm::vec2 bomb, glm::vec2 at, glm::vec2 *way)
{
	const glm::vec2	away = at - bomb, from_block = at - (glm::floor(bomb) + 0.5f);
	const float		half = std::floor(blast->width / 2) + 0.5f, reach = blast->length + 0.5f;
	const float		distance = glm::length(away);
	float			power = 1 - distance / blast->radius;
	bool			edge = std::fabs(distance - blast->radius) < 0.001f;

	*way = away / distance;
	for (int axis = 0; axis < 2 && blast->length > 0; axis++)
	{
		const float	along = std::fabs(from_block[axis]), across = std::fabs(from_block[1 - axis]);

		edge |= std::fabs(along - reach) < 0.001f || std::fabs(across - half) < 0.001f;
		if (along > reach || across > half)
			continue;
		const float arm = 1 - 0.7f * along / reach;
		if (distance > blast->radius && arm > power)
		{
			*way = glm::vec2(0);
			(*way)[axis] = from_block[axis] > 0 ? 1 : -1;
		}
		power = std::max(power, arm);
	}
	return edge ? -1 : std::max(power, 0.0f);
}

static bool	digs(const t_blast *blast, glm::vec2 bomb, int x, int y)
{
	const glm::vec2	tile(x + 0.5f, y + 0.5f), away = glm::abs(tile - (glm::floor(bomb) + 0.5f));
	const int		half = (int)blast->width / 2;

	if (glm::length(tile - bomb) <= blast->radius)
		return true;
	return blast->length > 0 && std::min(away.x, away.y) <= half && std::max(away.x, away.y) <= blast->length;
}

/* every bomb at once in standing walkers: each one is hurt by all the bombs that reach it, thrown, and the others feel nothing */
static void	check_bombs(int walkers, int bombs)
{
	const int						side = (int)std::ceil(std::sqrt((float)walkers));
	std::vector<glm::vec2>			places;
	std::vector<t_blast>			blasts;
	t_land							land;
	t_dice							random(5);
	int								hurt = 0, wrong = 0, moved = 0, badly_thrown = 0;

	land_make(&land, glm::vec2(0), side, false);
	t_ecs *ecs = land_ecs(&land, FAR_AWAY);
	for (int i = 0; i < walkers; i++)
		ecs->health[spawn_standing(ecs, glm::vec2(i % side, i / side) - side / 2.0f
			+ glm::vec2(dice(&random, 0, 0.27f), dice(&random, 0, 0.27f)))].hp = LIFE;
	for (int i = 0; i < bombs; i++)
	{
		const int id = ecs_spawn_bomb(ecs, glm::vec2(dice(&random, -side / 2.0f, side / 2.0f), dice(&random, -side / 2.0f, side / 2.0f)));

		REQUIRE(id >= 0);
		ecs->bomb[id].fuse = 0;
		ecs->bomb[id].blast = {dice(&random, 1, 5), i % 3 ? (float)(i % 9) : 0, 1.0f + 2 * (i % 3)};
		places.push_back(ecs->position[id]);
		blasts.push_back(ecs->bomb[id].blast);
	}
	const std::vector<glm::vec2>	before(ecs->position, ecs->position + walkers);
	const float						damage = ecs->settings.bomb_damage;
	ecs_tick(ecs);
	for (int id = 0; id < walkers; id++)
	{
		float		total = 0, last = 0;
		int			count = 0;
		bool		edge = false;
		glm::vec2	way, thrown(0);

		for (int i = 0; i < bombs; i++)
		{
			const float power = blast_at(&blasts[i], places[i], before[id], &way);

			edge |= power < 0;
			if (power <= 0)
				continue;
			total += power;
			last = power;
			thrown = way;
			count++;
		}
		if (edge)
			continue;
		const float		lost = LIFE - ecs->health[id].hp;
		const glm::vec2	v = ecs->velocity[id].v;
		hurt += total > 0;
		wrong += std::fabs(lost - total * damage) > 0.1f + 0.1f * count;		// a float of a million has steps of 0.06
		moved += total == 0 && v != glm::vec2(0);
		/* by one bomb only: we know exactly where it goes */
		if (count == 1)
			badly_thrown += glm::dot(v, thrown) < 0.95f * glm::length(v)
				|| glm::length(v) < 0.5f * ecs->settings.bomb_push * last;
	}
	test_log("%d bombs in %d walkers: %d hurt, %d wrong, %d moved for nothing, %d badly thrown",
		bombs, walkers, hurt, wrong, moved, badly_thrown);
	CHECK_GT(hurt, 5);
	CHECK_LT(hurt, walkers);
	CHECK_EQ(wrong, 0);
	CHECK_EQ(moved, 0);
	CHECK_LE(badly_thrown, hurt / 50);		// a neighbour can be in the way
	CHECK_EQ(ecs->explosion_count, bombs);
	CHECK_EQ(ecs_count(ecs, COMP_BOMB), 0);
	/* each one once in the events: the last ones are there */
	for (int i = std::max(0, bombs - ECS_MAX_EXPLOSIONS); i < bombs; i++)
	{
		const t_explosion	*event = &ecs->explosions[i % ECS_MAX_EXPLOSIONS];
		const size_t		bomb = std::find(places.begin(), places.end(), event->pos) - places.begin();

		REQUIRE(bomb < places.size());
		CHECK_EQ(event->blast.radius, blasts[bomb].radius);
		CHECK_EQ(event->blast.length, blasts[bomb].length);
		places[bomb] = glm::vec2(NAN);			// not a second time
	}
	run_ticks(ecs, 20);
	CHECK_EQ(ecs->explosion_count, bombs);
	CHECK_EQ(count_misplaced(ecs, &land), 0);
	ecs_free(ecs);
}


TEST(stress_bullets_hit_the_first_one)
{
	check_shots(1500, 700, false, false);
}

TEST(stress_bullets_hit_the_first_walker)
{
	check_shots(1500, 500, false, true);
}

/* and each one once */
TEST(stress_bullets_go_through_everybody)
{
	check_shots(1200, 300, true, false);
}

/* the same bullet 60 times on a line where 2 hits kill: the dead ones let the next bullets pass, in the same tick */
TEST(stress_bullets_pass_the_dead)
{
	for (const float speed : {40.0f, 160.0f, 900.0f})
	{
		t_land land;

		land_make(&land, glm::vec2(0), 60, false);
		t_ecs *ecs = land_ecs(&land, FAR_AWAY);
		for (int i = 0; i < 40; i++)
			spawn_target(ecs, glm::vec2(-1.5f - i * 0.5f, -20.4f), 2);
		const t_shot shot = {glm::vec2(0.5f, -20.5f), glm::vec2(-1, 0), 60, 0, speed, 40, 1, glm::vec3(0), {0, 0, 100}};
		ecs_spawn_bullets(ecs, &shot);
		run_ticks(ecs, 30);
		CHECK_EQ(ecs->death_count, 30);
		CHECK_EQ(ecs->impact_count, 60);
		for (int id = 0; id < 40; id++)
			CHECK_EQ(ecs_has(ecs, id, COMP_HEALTH), id >= 30);
		ecs_free(ecs);
	}
}

/* 3000 bullets in the same tick: each one has its own luck, and its own direction */
TEST(stress_bullets_pierce_and_spread_at_random)
{
	const int		bullets = 3000, line = 40;
	const t_pierce	asked[] = {{5, 7, 50}, {1, 2, 75}, {0, 0, 80}, {13, 17, 75}};
	t_land			land;

	land_make(&land, glm::vec2(0), 60, false);
	for (const t_pierce &pierce : asked)
	{
		t_ecs *ecs = land_ecs(&land, FAR_AWAY);

		for (int i = 0; i < line; i++)
			spawn_target(ecs, glm::vec2(2 + i * 0.3f, 10.5f), LIFE);
		const t_shot shot = {glm::vec2(0.5f, 10.5f), glm::vec2(1, 0), bullets, 0, 500, 40, 1, glm::vec3(0), pierce};
		ecs_spawn_bullets(ecs, &shot);
		run_ticks(ecs, 3);
		/* who goes through n enemies hits the number n, and not one of the next ones */
		const float	arrived = LIFE - ecs->health[(int)pierce.from].hp;
		const float	left = LIFE - ecs->health[(int)pierce.to + 1].hp;
		const float	percent = 100 * (arrived - left) / bullets;
		test_log("%.0f to %.0f: %.1f%% for %.1f%%", pierce.from, pierce.to, percent, pierce.percent);
		CHECK_NEAR(percent, pierce.percent, 4);			// 4 times the standard deviation
		CHECK_EQ(LIFE - ecs->health[0].hp, bullets);
		for (int i = 1; i < line; i++)
			CHECK_LE(LIFE - ecs->health[i].hp, LIFE - ecs->health[i - 1].hp);
		ecs_free(ecs);
	}

	t_ecs			*ecs = land_ecs(&land, FAR_AWAY);
	const t_shot	shot = {glm::vec2(0.5f), glm::vec2(0, -1), bullets, 0.3f, 100, 25, 1, glm::vec3(0), {0, 0, 100}};
	int				parts[6] = {};
	ecs_spawn_bullets(ecs, &shot);
	run_ticks(ecs, 5);
	CHECK_EQ(ecs_count(ecs, COMP_BULLET), bullets);
	ECS_EACH(ecs, id, COMP_BULLET)
	{
		const glm::vec2	way = ecs->position[id] - 0.5f;
		const float		turn = std::atan2(way.x, -way.y);

		CHECK_NEAR(glm::length(way), 25, 0.01);
		REQUIRE(std::fabs(turn) < 0.3001f);
		parts[std::min(5, (int)((turn + 0.3f) * 10))]++;
	}
	for (const int part : parts)
		CHECK_NEAR(part, bullets / 6, 90);
	run_ticks(ecs, 2);			// a rounding can leave them a millionth of a block to do
	CHECK_EQ(ecs_count(ecs, COMP_BULLET), 0);
	CHECK_EQ(ecs->impact_count, 0);
	ecs_free(ecs);
}

TEST(stress_bombs_hurt_exactly_their_blast)
{
	check_bombs(1600, 1);
	check_bombs(1600, 12);
	check_bombs(1600, 150);		// more than the events that are kept
}

/* a field of stone: exactly the blocks of the blasts are gone, on the sides of the chunks and in the negatives too */
TEST(stress_bombs_dig_exactly_their_blast)
{
	t_land					land;
	t_dice					random(9);
	std::vector<glm::vec2>	places;
	std::vector<t_blast>	blasts;
	int						wrong = 0, dug = 0;

	land_make(&land, glm::vec2(0), 80, false);
	for (int x = -80; x < 80; x++)
		for (int y = -80; y < 80; y++)
			land_set(&land, x, y, true);
	t_ecs *ecs = land_ecs(&land, FAR_AWAY);
	for (int i = 0; i < 40; i++)
	{
		const int id = ecs_spawn_bomb(ecs, glm::vec2(dice(&random, -64, 64), dice(&random, -64, 64)));

		ecs->bomb[id].fuse = 0.05f * (i % 5);
		ecs->bomb[id].blast = {dice(&random, 0.5f, 6), (float)(i % 10), 1.0f + 2 * (i % 3)};
		places.push_back(ecs->position[id]);
		blasts.push_back(ecs->bomb[id].blast);
	}
	run_ticks(ecs, 10);
	CHECK_EQ(ecs->explosion_count, 40);
	for (int x = -80; x < 80; x++)
		for (int y = -80; y < 80; y++)
		{
			bool hole = false;

			for (size_t i = 0; i < places.size() && !hole; i++)
				hole = digs(&blasts[i], places[i], x, y);
			dug += hole;
			wrong += land_solid(&land, x, y) == hole;
		}
	test_log("%d blocks dug, %d wrong", dug, wrong);
	CHECK_GT(dug, 1000);
	CHECK_EQ(wrong, 0);
	ecs_free(ecs);
}

/* one bomb starts the others, one after the other. The last one is too far: it waits for its own fuse */
TEST(stress_bombs_chain)
{
	const int	count = 50;
	t_land		land;
	int			seen = 0;

	land_make(&land, glm::vec2(0), 100, false);
	t_ecs *ecs = land_ecs(&land, FAR_AWAY);
	for (int i = 0; i < count; i++)
	{
		const int id = ecs_spawn_bomb(ecs, glm::vec2(-74.5f + 3 * i, 0.5f));
		ecs->bomb[id].fuse = i ? 1000 : 0;
		ecs->bomb[id].blast = {3.5f, 0, 1};
	}
	const int far = ecs_spawn_bomb(ecs, glm::vec2(-74.5f + 3 * count + 1, 0.5f));
	ecs->bomb[far].fuse = 20;
	for (int tick = 0; tick < 300; tick++)
	{
		ecs_tick(ecs);
		const int now = ecs->explosion_count;
		CHECK_LE(now - seen, 1);
		if (now > seen)
			CHECK_EQ(ecs->explosions[seen].pos.x, -74.5f + 3 * seen);
		seen = now;
		if (seen == count)
			break;
	}
	CHECK_EQ(seen, count);
	CHECK_EQ(ecs_count(ecs, COMP_BOMB), 1);
	run_ticks(ecs, 5);
	CHECK(ecs_has(ecs, far, COMP_BOMB));
	run_ticks(ecs, 20 * ECS_TICK_RATE);
	CHECK_EQ(ecs->explosion_count, count + 1);
	ecs_free(ecs);
}


TEST(stress_many_bullets)
{
	check_shots(20000, 300, false, false);
}

TEST(stress_many_bullets_through_everybody)
{
	check_shots(20000, 200, true, false);
}

TEST(stress_many_bombs)
{
	check_bombs(20000, 100);
}

/*** Found by these tests, and fixed ***/

static t_shot	slow_shot()
{
	t_shot shot = {};

	shot.pos = glm::vec2(0.5f);
	shot.dir = glm::vec2(1, 0);
	shot.bullets = 1;
	shot.speed = 20;
	shot.range = 20;
	shot.damage = 1;
	shot.pierce = {100, 100, 100};		// nobody stops it
	return shot;
}

/* the bullet could only remember 8 of them, and hit the others again and again */
TEST(stress_bullet_many_at_the_same_place)
{
	for (int count : {8, 9, 30})
	{
		t_land			land;
		land_make(&land, glm::vec2(0), 32, true);
		t_ecs			*ecs = land_ecs(&land, FAR_AWAY);
		const t_shot	shot = slow_shot();

		for (int i = 0; i < count; i++)
			spawn_target(ecs, glm::vec2(3.5f + (i % 10) * 0.001f, 0.5f), 100);
		ecs_spawn_bullets(ecs, &shot);
		run_ticks(ecs, 25);
		ECS_EACH(ecs, id, COMP_HEALTH)
			CHECK_EQ(ecs->health[id].hp, 99);
		ecs_free(ecs);
	}
}

/* it takes the slot of somebody that the bullet killed: it is not the same one */
TEST(stress_bullet_hits_who_takes_the_slot_of_a_dead)
{
	t_land			land;
	land_make(&land, glm::vec2(0), 32, true);
	t_ecs			*ecs = land_ecs(&land, FAR_AWAY);
	const t_shot	shot = slow_shot();

	const int first = spawn_target(ecs, glm::vec2(1.6f, 0.5f), 1);
	ecs_spawn_bullets(ecs, &shot);
	run_ticks(ecs, 1);
	REQUIRE(!ecs_has(ecs, first, COMP_HEALTH));
	const int second = spawn_target(ecs, glm::vec2(3.5f, 0.5f), 10);
	REQUIRE(second == first);
	run_ticks(ecs, 10);
	CHECK_EQ(ecs->health[second].hp, 9);
	ecs_free(ecs);
}
