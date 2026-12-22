/*
The ECS alone, on a small map of its own (no chunks, no Simulation).
*/
#include "framework/test.hpp"

#include <classes/ECS/ECS.hpp>
#include <classes/ECS/Systems.hpp>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <memory>
#include <thread>

#define MAP_HALF 32

typedef struct s_map
{
	char		tiles[MAP_HALF * 2][MAP_HALF * 2];
	uint32_t	version;
}	t_map;

static bool	inside(int x, int y)
{
	return x >= -MAP_HALF && x < MAP_HALF && y >= -MAP_HALF && y < MAP_HALF;
}

static int	map_tile(void *ctx, int x, int y)
{
	if (!inside(x, y))
		return TILE_UNLOADED;
	return ((t_map *)ctx)->tiles[x + MAP_HALF][y + MAP_HALF];
}

static void	map_set(t_map *map, int x, int y, int tile)
{
	map->tiles[x + MAP_HALF][y + MAP_HALF] = (char)tile;
	map->version++;
}

static uint32_t	map_version(void *ctx)
{
	return ((t_map *)ctx)->version;
}

/* the sides of the map are on the sides of a chunk */
static bool	map_load(void *ctx, int chunk_x, int chunk_y, t_tile_rows *solid)
{
	if (!inside(chunk_x * TILES_SIZE, chunk_y * TILES_SIZE))
		return false;
	for (int x = 0; x < TILES_SIZE; x++)
	{
		solid->row[x] = 0;
		for (int y = 0; y < TILES_SIZE; y++)
			if (map_tile(ctx, chunk_x * TILES_SIZE + x, chunk_y * TILES_SIZE + y) == TILE_SOLID)
				solid->row[x] |= 1 << y;
	}
	return true;
}

static void	map_dig(void *ctx, int chunk_x, int chunk_y, const t_tile_rows *tiles)
{
	for (int x = 0; x < TILES_SIZE; x++)
		for (int y = 0; y < TILES_SIZE; y++)
			if (tiles->row[x] >> y & 1 && inside(chunk_x * TILES_SIZE + x, chunk_y * TILES_SIZE + y))
				map_set((t_map *)ctx, chunk_x * TILES_SIZE + x, chunk_y * TILES_SIZE + y, TILE_EMPTY);
}

static t_ecs	*new_ecs(t_map *map)
{
	t_terrain	terrain = {map, map_version, map_load, map_dig};

	memset(map, 0, sizeof(*map));
	t_ecs *ecs = ecs_create(terrain);
	ecs->settings.walker_health = 100;		// more than one hit, to see how much each one takes
	ecs_set_player(ecs, glm::vec2(1000, 1000));
	return ecs;
}

static void	ticks(t_ecs *ecs, int count)
{
	while (count-- > 0)
		ecs_tick(ecs);
}

static bool	in_wall(t_map *map, glm::vec2 p, float r)
{
	const float e = 0.01f;
	for (int x = (int)floorf(p.x - r + e); x <= (int)floorf(p.x + r - e); x++)
		for (int y = (int)floorf(p.y - r + e); y <= (int)floorf(p.y + r - e); y++)
			if (map_tile(map, x, y) == TILE_SOLID)
				return true;
	return false;
}

/* a box without a brain */
static int	spawn_box(t_ecs *ecs, glm::vec2 pos, glm::vec2 velocity)
{
	int id = ecs_spawn(ecs, COMP_POSITION | COMP_VELOCITY | COMP_COLLIDER, pos);
	ecs->collider[id].radius = 0.35f;
	ecs->velocity[id].v = velocity;
	return id;
}

static void	test_spawn_and_kill(t_map *map)
{
	t_ecs *ecs = new_ecs(map);
	int a = ecs_spawn_walker(ecs, glm::vec2(0.5f));
	int b = ecs_spawn_walker(ecs, glm::vec2(5.5f));
	int c = ecs_spawn_walker(ecs, glm::vec2(9.5f));
	CHECK(ecs_count(ecs, COMP_CHASE) == 3);
	ecs_kill(ecs, b);
	ecs_kill(ecs, b);
	ticks(ecs, 1);
	CHECK(ecs_count(ecs, COMP_CHASE) == 2);
	CHECK(ecs_has(ecs, a, COMP_CHASE) && ecs_has(ecs, c, COMP_CHASE));
	CHECK(ecs_spawn_walker(ecs, glm::vec2(3.5f)) == b);
	CHECK(ecs_spawn_walker(ecs, glm::vec2(4.5f)) == 3);
	for (int i = 0; i < ECS_MAX_ENTITIES + 10; i++)
		ecs_spawn(ecs, COMP_POSITION, glm::vec2(0));
	CHECK(ecs_count(ecs, COMP_POSITION) == ECS_MAX_ENTITIES);
	CHECK(ecs_spawn_walker(ecs, glm::vec2(0)) == -1);
	CHECK(ecs_spawn_bomb(ecs, glm::vec2(0)) == -1);
	ecs_free(ecs);
}

static void	test_move(t_map *map)
{
	t_ecs *ecs = new_ecs(map);
	int id = spawn_box(ecs, glm::vec2(0.5f), glm::vec2(2, -1));
	ticks(ecs, ECS_TICK_RATE);
	CHECK(fabsf(ecs->position[id].x - 2.5f) < 0.01f);
	CHECK(fabsf(ecs->position[id].y + 0.5f) < 0.01f);
	ecs_free(ecs);
}

/* every direction, normal and very high speed, positive and negative coordinates */
static void	test_terrain(t_map *map)
{
	const int	dirs[4][2] = {{1, 0}, {-1, 0}, {0, 1}, {0, -1}};
	const float	speeds[2] = {3, 200};

	for (int start = -17; start <= 17; start += 17)
	for (int d = 0; d < 4; d++)
	for (int s = 0; s < 2; s++)
	{
		t_ecs *ecs = new_ecs(map);
		glm::vec2 dir(dirs[d][0], dirs[d][1]);
		map_set(map, start + dirs[d][0] * 3, start + dirs[d][1] * 3, TILE_SOLID);
		glm::vec2 from(start + 0.5f, start + 0.5f);
		int id = spawn_box(ecs, from, dir * speeds[s]);
		ticks(ecs, 40);
		/* 3 blocks away, flush : 3 - half block - radius */
		CHECK(fabsf(glm::length(ecs->position[id] - from) - (2.5f - 0.35f)) < 0.01f);
		ecs_free(ecs);
	}
	t_ecs *ecs = new_ecs(map);
	for (int y = -10; y < 10; y++)
		map_set(map, 3, y, TILE_SOLID);
	int id = spawn_box(ecs, glm::vec2(2.5f, 0.5f), glm::vec2(3, 2));
	ticks(ecs, ECS_TICK_RATE);
	CHECK(fabsf(ecs->position[id].y - 2.5f) < 0.01f);	// slides along the wall
	CHECK(!in_wall(map, ecs->position[id], 0.35f));
	ecs_free(ecs);
}

static void	test_unloaded(t_map *map)
{
	t_ecs *ecs = new_ecs(map);
	int out = spawn_box(ecs, glm::vec2(100.5f), glm::vec2(3, 0));
	int edge = spawn_box(ecs, glm::vec2(MAP_HALF - 1.5f, 0.5f), glm::vec2(5, 0));
	ticks(ecs, 40);
	CHECK(ecs->position[out].x == 100.5f);
	CHECK(ecs->position[edge].x < MAP_HALF);
	ecs_free(ecs);
}

static void	test_spawn_in_wall(t_map *map)
{
	t_ecs *ecs = new_ecs(map);
	for (int x = -2; x <= 2; x++)
		for (int y = -2; y <= 2; y++)
			map_set(map, x, y, TILE_SOLID);
	int id = spawn_box(ecs, glm::vec2(0.9f), glm::vec2(0));
	ticks(ecs, 1);
	CHECK(!in_wall(map, ecs->position[id], 0.35f));
	CHECK(glm::length(ecs->position[id]) < 5);
	ecs_free(ecs);
}

static void	test_entities_collide(t_map *map)
{
	t_ecs *ecs = new_ecs(map);
	uint32_t mask = COMP_POSITION | COMP_VELOCITY | COMP_COLLIDER | COMP_PUSH;
	int a = ecs_spawn(ecs, mask, glm::vec2(0.5f));
	int b = ecs_spawn(ecs, mask, glm::vec2(0.5f));		// exactly on top of a
	ecs->collider[a].radius = ecs->collider[b].radius = 0.35f;
	ticks(ecs, 5);
	CHECK(glm::length(ecs->position[a] - ecs->position[b]) > 0.69f);

	/* pushed in a corner : still out of the walls */
	map_set(map, 10, 10, TILE_SOLID);
	map_set(map, 11, 9, TILE_SOLID);
	for (int i = 0; i < 12; i++)
	{
		int id = ecs_spawn(ecs, mask, glm::vec2(10.5f, 9.5f));
		ecs->collider[id].radius = 0.35f;
	}
	for (int t = 0; t < 60; t++)
	{
		ecs_tick(ecs);
		for (int i = 0; i < ecs->end; i++)
			CHECK(!in_wall(map, ecs->position[i], 0.35f));
	}
	for (int i = 0; i < ecs->end; i++)
		for (int j = i + 1; j < ecs->end; j++)
			CHECK(glm::length(ecs->position[i] - ecs->position[j]) > 0.65f);
	ecs_free(ecs);
}

static void	test_chase(t_map *map)
{
	t_ecs *ecs = new_ecs(map);
	ecs_set_player(ecs, glm::vec2(10.5f, 0.5f));
	map_set(map, 5, 0, TILE_SOLID);						// exactly on the way
	int id = ecs_spawn_walker(ecs, glm::vec2(0.5f));
	ticks(ecs, 10);
	CHECK(fabsf(ecs->rotation[id].yaw - (float)M_PI_2) < 0.05f);	// looks at +x
	CHECK(ecs->render[id].swing > 0.5f && ecs->render[id].phase != 0);
	ticks(ecs, 12 * ECS_TICK_RATE);
	float dist = glm::length(ecs->position[id] - glm::vec2(10.5f, 0.5f));
	CHECK(dist < 1.0f);
	CHECK(dist > 0.5f);									// not inside the player

	ecs_set_player(ecs, ecs->position[id]);				// same position : no NaN
	ticks(ecs, 5);
	CHECK(std::isfinite(ecs->position[id].x) && std::isfinite(ecs->rotation[id].yaw));
	ecs_free(ecs);
}

static void	test_crowd(t_map *map)
{
	t_ecs *ecs = new_ecs(map);
	ecs_set_player(ecs, glm::vec2(0.5f));
	for (int x = -MAP_HALF; x < MAP_HALF; x++)
		for (int y = -MAP_HALF; y < MAP_HALF; y++)
			if ((x || y) && ecs_random(ecs, 0, 1) < 0.05f)
				map_set(map, x, y, TILE_SOLID);
	for (int i = 0; i < 300; i++)
		ecs_spawn_walker(ecs, glm::vec2(ecs_random(ecs, -30, 30), ecs_random(ecs, -30, 30)));
	int bad = 0;
	for (int t = 0; t < 20 * ECS_TICK_RATE; t++)
	{
		ecs_tick(ecs);
		for (int i = 0; i < ecs->end; i++)
			bad += in_wall(map, ecs->position[i], ecs->collider[i].radius)
				|| !std::isfinite(ecs->position[i].x);
	}
	CHECK(bad == 0);
	int deep = 0, arrived = 0;
	for (int i = 0; i < ecs->end; i++)
	{
		arrived += glm::length(ecs->position[i] - glm::vec2(0.5f)) < 14;
		for (int j = i + 1; j < ecs->end; j++)
			deep += glm::length(ecs->position[i] - ecs->position[j]) < 0.35f;
	}
	test_log("crowd: %d/300 arrived, %d pairs overlapping by half", arrived, deep);
	CHECK(arrived >= 290);
	CHECK(deep == 0);
	ecs_free(ecs);
}

/* the bombs that are ready, without the rest of a tick */
static void	explode_now(t_ecs *ecs)
{
	tiles_refresh(&ecs->tiles);
	for (int i = 0; i < g_system_count; i++)
		if (std::string(g_systems[i].name) == "bomb")
			g_systems[i].run(ecs);
}

static void	test_bomb(t_map *map)
{
	t_ecs *ecs = new_ecs(map);
	map_set(map, 2, 0, TILE_SOLID);
	map_set(map, 12, 0, TILE_SOLID);
	int bomb = ecs_spawn_bomb(ecs, glm::vec2(0.5f));
	int chained = ecs_spawn_bomb(ecs, glm::vec2(0.5f, 3));
	ecs->bomb[chained].fuse = 100;
	int near_id = ecs_spawn_walker(ecs, glm::vec2(1.2f, 0.5f));
	int far_id = ecs_spawn_walker(ecs, glm::vec2(-12.5f, 0.5f));
	ecs->chase[near_id].speed = ecs->chase[far_id].speed = 0;
	ecs->bomb[bomb].fuse = 0.5f;

	ticks(ecs, 9);
	CHECK(map_tile(map, 2, 0) == TILE_SOLID);
	CHECK(ecs_has(ecs, bomb, COMP_BOMB));
	ticks(ecs, 2);
	CHECK(map_tile(map, 2, 0) == TILE_EMPTY);
	CHECK(map_tile(map, 12, 0) == TILE_SOLID);
	CHECK(!ecs_has(ecs, bomb, COMP_BOMB));
	CHECK_EQ(ecs->mask[near_id], 0u);					// gone, only its body is left (Ragdoll.hpp)
	CHECK_EQ(ecs->death_count, 1);
	CHECK_EQ(ecs->deaths[0].hit, 0);
	CHECK_GT(ecs->deaths[0].velocity.x, 1);				// thrown away from the bomb, and up
	CHECK_GT(ecs->deaths[0].velocity.y, 1);
	CHECK(ecs_has(ecs, far_id, COMP_HEALTH) && ecs->health[far_id].hp == 100);
	ticks(ecs, 2 * ECS_TICK_RATE);
	CHECK(ecs_count(ecs, COMP_BOMB) == 0);				// chain reaction
	CHECK(ecs_count(ecs, COMP_POSITION) == 1);			// only far_id, no leftovers
	ecs_free(ecs);
}

/* the disc is still there, and the cross goes further on the 4 sides, with its width */
static void	test_bomb_cross(t_map *map)
{
	for (float width : {1.0f, 3.0f, 5.0f})
	{
		t_ecs		*ecs = new_ecs(map);
		const int	half = (int)width / 2;
		/* not in the middle of its block: the cross follows the blocks */
		const int	bomb = ecs_spawn_bomb(ecs, glm::vec2(0.9f, 0.2f));

		ecs->bomb[bomb].blast = {3.5f, 8, width};
		ecs->bomb[bomb].fuse = 0;
		for (int x = -12; x <= 12; x++)
			for (int y = -12; y <= 12; y++)
				map_set(map, x, y, TILE_SOLID);
		const int in_arm = ecs_spawn_walker(ecs, glm::vec2(8.4f, 0.5f));
		const int chained = ecs_spawn_bomb(ecs, glm::vec2(0.5f, -7.5f));
		const int after = ecs_spawn_walker(ecs, glm::vec2(0.5f, 9.7f));
		const int corner = ecs_spawn_walker(ecs, glm::vec2(6.5f, 6.5f));

		explode_now(ecs);
		for (int x = -12; x <= 12; x++)
			for (int y = -12; y <= 12; y++)
			{
				const bool cross = (abs(x) <= 8 && abs(y) <= half) || (abs(y) <= 8 && abs(x) <= half);
				const bool disc = glm::length(glm::vec2(x + 0.5f, y + 0.5f) - glm::vec2(0.9f, 0.2f)) <= 3.5f;
				REQUIRE(map_tile(map, x, y) == (cross || disc ? TILE_EMPTY : TILE_SOLID));
			}
		CHECK_LT(ecs->health[in_arm].hp, 60);
		CHECK_GT(ecs->velocity[in_arm].v.x, 1);				// along the arm
		CHECK_EQ(ecs->velocity[in_arm].v.y, 0);
		CHECK_LT(ecs->bomb[chained].fuse, 0.2);
		CHECK_EQ(ecs->health[after].hp, 100);
		CHECK_EQ(ecs->health[corner].hp, 100);
		ecs_free(ecs);
	}
}

static void	test_commands_and_snapshot(t_map *map)
{
	t_ecs		*ecs = new_ecs(map);
	const t_snapshot	*snapshot = NULL;
	float		blend;
	std::thread	thread(ecs_run, ecs);

	CHECK(ecs_send_walkers(ecs, 50, glm::vec2(0), 20));
	for (int i = 0; i < 300; i++)
	{
		if (i % 60 == 0)
			ecs_send_bomb(ecs, glm::vec2(0.5f));
		ecs_set_player(ecs, glm::vec2(i * 0.01f, 0));
		snapshot = ecs_read_snapshot(ecs, &blend);
		CHECK(blend >= 0 && blend <= 1);
		std::this_thread::sleep_for(std::chrono::milliseconds(1));
	}
	CHECK(snapshot->count >= 50);
	ecs_send_clear(ecs);
	std::this_thread::sleep_for(std::chrono::milliseconds(150));
	snapshot = ecs_read_snapshot(ecs, &blend);
	CHECK(snapshot->count == 0);
	ecs_stop(ecs);
	thread.join();
	for (int i = 0; i < ECS_MAX_COMMANDS; i++)
		CHECK(ecs_send_walkers(ecs, 1, glm::vec2(0), 1));
	CHECK(!ecs_send_walkers(ecs, 1, glm::vec2(0), 1));
	ecs_free(ecs);
}

/* the ECS keeps a copy of the chunks : it must see what changes after the first ticks */
static void	test_world_changes(t_map *map)
{
	t_ecs *ecs = new_ecs(map);
	int id = spawn_box(ecs, glm::vec2(0.5f), glm::vec2(2, 0));
	ticks(ecs, 5);
	map_set(map, 3, 0, TILE_SOLID);
	ticks(ecs, 40);
	CHECK_NEAR(ecs->position[id].x, 3 - 0.35, 0.01);
	map_set(map, 3, 0, TILE_EMPTY);
	ecs->velocity[id].v = glm::vec2(2, 0);
	ticks(ecs, 20);
	CHECK_NEAR(ecs->position[id].x, 5 - 0.35, 0.01);
	ecs_free(ecs);
}

/* a slot must not be given twice */
static void	test_kill_free_slot(t_map *map)
{
	t_ecs *ecs = new_ecs(map);
	int id = ecs_spawn_walker(ecs, glm::vec2(0.5f));
	ecs_kill(ecs, id);
	ticks(ecs, 1);
	ecs_kill(ecs, id);
	ticks(ecs, 1);
	CHECK(ecs_spawn_walker(ecs, glm::vec2(0.5f)) != ecs_spawn_walker(ecs, glm::vec2(5.5f)));
	CHECK(ecs_count(ecs, COMP_CHASE) == 2);
	ecs_free(ecs);
}

/* each test gets a clean map */
static t_shot	shot_to(glm::vec2 pos, glm::vec2 dir)
{
	return {pos, dir, 1, 0, 100, 40, 30, glm::vec3(0), {0, 0, 100}};
}

/* 5 blocks per tick : the wall and the walker are both between two ticks */
static void	test_bullet_hits(t_map *map)
{
	t_ecs			*ecs = new_ecs(map);
	const t_shot	shot = shot_to(glm::vec2(0.5f), glm::vec2(1, 0));
	const int		near = ecs_spawn_walker(ecs, glm::vec2(3, 0.5f));
	const int		behind = ecs_spawn_walker(ecs, glm::vec2(4.5f, 0.5f));
	const int		beside = ecs_spawn_walker(ecs, glm::vec2(2, 2));

	ecs_spawn_bullets(ecs, &shot);
	ticks(ecs, 1);
	CHECK_EQ(ecs->health[near].hp, 70);
	CHECK_EQ(ecs->health[behind].hp, 100);
	CHECK_EQ(ecs->health[beside].hp, 100);
	CHECK_EQ(ecs->impact_count, 1);
	CHECK(!ecs->impacts[0].wall);
	CHECK_EQ(ecs_count(ecs, COMP_BULLET), 1);		// still drawn, where it hit
	ticks(ecs, 1);
	CHECK_EQ(ecs_count(ecs, COMP_BULLET), 0);
	CHECK_EQ(ecs->health[near].hp, 70);				// once

	for (int i = 0; i < 3; i++)
		ecs_spawn_bullets(ecs, &shot);
	ticks(ecs, 1);
	CHECK(!ecs_has(ecs, near, COMP_HEALTH));		// dead, the next ones go through
	ecs_free(ecs);
}

/* a line of walkers, so close that a bullet is inside of two at once, and over several ticks */
static void	test_bullet_pierces(t_map *map)
{
	const int count = 12;

	for (int pierce : {100, 3})
		for (float speed : {8.0f, 45.0f, 300.0f})
		{
			t_ecs	*ecs = new_ecs(map);
			t_shot	shot = shot_to(glm::vec2(0.5f), glm::vec2(1, 0));
			int		walkers[count];

			shot.pierce = {(float)pierce, (float)pierce, 100};
			shot.speed = speed;
			for (int i = 0; i < count; i++)
			{
				walkers[i] = ecs_spawn(ecs, COMP_POSITION | COMP_COLLIDER | COMP_HEALTH, glm::vec2(2 + i * 0.5f, 0.6f));
				ecs->collider[walkers[i]].radius = 0.35f;
				ecs->health[walkers[i]].hp = 100;
			}
			map_set(map, 9, 0, TILE_SOLID);
			const int hidden = ecs_spawn_walker(ecs, glm::vec2(11, 0.5f));
			ecs_spawn_bullets(ecs, &shot);
			ticks(ecs, 30);
			for (int i = 0; i < count; i++)
				CHECK_EQ(ecs->health[walkers[i]].hp, i <= pierce ? 70 : 100);	// once each
			CHECK_EQ(ecs->health[hidden].hp, 100);			// never through a wall
			CHECK_EQ(ecs->impact_count, pierce > count ? count + 1 : pierce + 1);
			CHECK_EQ(ecs_count(ecs, COMP_BULLET), 0);
			ecs_free(ecs);
		}
}

static void	test_bullet_stops(t_map *map)
{
	const glm::vec2	ways[] = {{1, 0}, {-1, 0}, {0, 1}, {0, -1}, {0.6f, 0.8f}, {-0.8f, -0.6f}};

	for (const glm::vec2 dir : ways)
	{
		t_ecs			*ecs = new_ecs(map);
		const t_shot	shot = shot_to(glm::vec2(0.5f), dir);
		const glm::vec2	stone = glm::floor(glm::vec2(0.5f) + dir * 7.0f);

		map_set(map, (int)stone.x, (int)stone.y, TILE_SOLID);
		const int hidden = ecs_spawn_walker(ecs, glm::vec2(0.5f) + dir * 9.0f);
		ecs_spawn_bullets(ecs, &shot);
		ticks(ecs, 3);
		CHECK_EQ(ecs->impact_count, 1);
		CHECK(ecs->impacts[0].wall);
		/* on the side of the stone */
		const glm::vec2 out = glm::max(glm::abs(ecs->impacts[0].pos - stone - 0.5f) - 0.5f, glm::vec2(0));
		CHECK_NEAR(glm::length(out), 0, 0.01);
		CHECK_EQ(ecs->health[hidden].hp, 100);
		ecs_free(ecs);
	}

	/* nothing on the way : it ends at its range */
	t_ecs			*ecs = new_ecs(map);
	const t_shot	shot = {glm::vec2(0.5f), glm::vec2(1, 0), 8, 0.1f, 100, 12, 30, glm::vec3(0), {0, 0, 100}};
	ecs_spawn_bullets(ecs, &shot);
	ticks(ecs, 3);
	CHECK_EQ(ecs_count(ecs, COMP_BULLET), 8);
	ECS_EACH(ecs, id, COMP_BULLET)
	{
		const glm::vec2 way = ecs->position[id] - 0.5f;
		CHECK_NEAR(glm::length(way), 12, 0.01);
		CHECK_LT(fabsf(atan2f(way.y, way.x)), 0.101);
	}
	ticks(ecs, 1);
	CHECK_EQ(ecs_count(ecs, COMP_BULLET), 0);
	CHECK_EQ(ecs->impact_count, 0);
	ecs_free(ecs);
}

TEST(ecs_world_changes)
{
	std::unique_ptr<t_map> map(new t_map());
	test_world_changes(map.get());
}

TEST(ecs_kill_free_slot)
{
	std::unique_ptr<t_map> map(new t_map());
	test_kill_free_slot(map.get());
}

TEST(ecs_spawn_and_kill)
{
	std::unique_ptr<t_map> map(new t_map());
	test_spawn_and_kill(map.get());
}

TEST(ecs_move)
{
	std::unique_ptr<t_map> map(new t_map());
	test_move(map.get());
}

TEST(ecs_terrain)
{
	std::unique_ptr<t_map> map(new t_map());
	test_terrain(map.get());
}

TEST(ecs_unloaded_chunks)
{
	std::unique_ptr<t_map> map(new t_map());
	test_unloaded(map.get());
}

TEST(ecs_spawn_in_a_wall)
{
	std::unique_ptr<t_map> map(new t_map());
	test_spawn_in_wall(map.get());
}

TEST(ecs_entities_collide)
{
	std::unique_ptr<t_map> map(new t_map());
	test_entities_collide(map.get());
}

TEST(ecs_chase)
{
	std::unique_ptr<t_map> map(new t_map());
	test_chase(map.get());
}

TEST(ecs_crowd)
{
	std::unique_ptr<t_map> map(new t_map());
	test_crowd(map.get());
}

TEST(ecs_bomb)
{
	std::unique_ptr<t_map> map(new t_map());
	test_bomb(map.get());
}

TEST(ecs_bomb_cross)
{
	std::unique_ptr<t_map> map(new t_map());
	test_bomb_cross(map.get());
}

TEST(ecs_commands_and_snapshot)
{
	std::unique_ptr<t_map> map(new t_map());
	test_commands_and_snapshot(map.get());
}

TEST(ecs_bullet_hits_the_first_walker)
{
	std::unique_ptr<t_map> map(new t_map());
	test_bullet_hits(map.get());
}

TEST(ecs_bullet_stops_at_walls_and_range)
{
	std::unique_ptr<t_map> map(new t_map());
	test_bullet_stops(map.get());
}

TEST(ecs_bullet_goes_through_walkers)
{
	std::unique_ptr<t_map> map(new t_map());
	test_bullet_pierces(map.get());
}
