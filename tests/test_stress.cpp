/*
A crowd in every bad place: what must stay true whatever the way the ECS is optimized.
Who overlaps, who is in a wall, who goes through, who arrives. See docs/stress-tests.md.
*/
#include "framework/stress.hpp"

#include <algorithm>
#include <cmath>

/*** The crowd ***/

typedef struct s_gathering
{
	t_overlaps	overlaps;
	float		start, end;		// mean distance to the player
	int			misplaced;
	float		in_player;		// how deep the worst walker is in the player
}	t_gathering;

static float	depth_in_player(const t_ecs *ecs, glm::vec2 player)
{
	float worst = 0;

	ECS_EACH(ecs, id, COMP_POSITION | COMP_CHASE)
		worst = std::max(worst, PLAYER_ROOM - glm::length(ecs->position[id] - player));
	return worst;
}

/* everybody comes to a player that stands in the middle of the stones */
static t_gathering	gather(glm::vec2 player, int count, float radius, int ticks, int chase)
{
	t_land	land;
	t_gathering	crowd = {};

	land_make(&land, player, (int)radius + 4, false);
	land_stones(&land, 5, player, 3);
	t_ecs *ecs = land_ecs(&land, player);
	ecs->settings.chase = chase;
	ecs_spawn_walkers(ecs, count, player, radius);
	crowd.start = mean_distance(ecs, player);
	for (int tick = 0; tick < ticks; tick++)
	{
		ecs_tick(ecs);
		crowd.misplaced += count_misplaced(ecs, &land);
	}
	crowd.overlaps = measure_overlaps(ecs);
	crowd.end = mean_distance(ecs, player);
	crowd.in_player = depth_in_player(ecs, player);
	test_log("%d around (%.1f %.1f) chase %d: %d pairs, %d deep, worst %.3f, mean %.4f, distance %.2f to %.2f, in player %.3f",
		ecs_count(ecs, COMP_CHASE), player.x, player.y, chase, crowd.overlaps.pairs, crowd.overlaps.deep,
		crowd.overlaps.worst, crowd.overlaps.mean, crowd.start, crowd.end, crowd.in_player);
	CHECK_EQ(ecs_count(ecs, COMP_CHASE), count);
	ecs_free(ecs);
	return crowd;
}

/* walkers that stand still, too far from each other to touch: they never move, not by one bit */
static void	check_nobody_moves(t_ecs *ecs, int ticks)
{
	const std::vector<glm::vec2>	before(ecs->position, ecs->position + ecs->end);
	int								moved = 0;

	run_ticks(ecs, ticks);
	for (size_t id = 0; id < before.size(); id++)
		moved += before[id] != ecs->position[id];
	CHECK_EQ(moved, 0);
}


/*
1200 walkers that all want the same place: they are squeezed, some always overlap.
Measured with 30 crowds: mean 0.09 to 0.126, deep 41 to 109, distance 7.96 to 8.74.
With one pass of push in place of 4: mean 0.24 to 0.28, deep 645 to 884, distance 6.4 to 7.3.
*/
static void	check_crowd(const t_gathering *crowd)
{
	CHECK_EQ(crowd->misplaced, 0);
	CHECK_LT(crowd->overlaps.worst, 0.69);		// nobody is exactly on somebody
	CHECK_LT(crowd->overlaps.mean, 0.16);
	CHECK_LT(crowd->overlaps.deep, 180);
	CHECK_LT(crowd->end, 9.5);
	CHECK_GT(crowd->end, 7.4);
	CHECK_LT(crowd->in_player, 0.05);
}

/* the middle of the world, a corner of 4 chunks, the negatives, far away */
TEST(stress_crowd_settles)
{
	const glm::vec2 places[] = {{0.5f, 0.5f}, {15.9f, 16.1f}, {-1000.5f, -777.5f}, {-128.2f, 4096.4f}};

	for (const glm::vec2 player : places)
	{
		const t_gathering crowd = gather(player, 1200, 30, 200, CHASE_FLOW);

		check_crowd(&crowd);
	}
}

TEST(stress_crowd_chases_in_line)
{
	const t_gathering crowd = gather(glm::vec2(-20.5f, 7.5f), 1200, 30, 200, CHASE_LINE);

	check_crowd(&crowd);
}

/* a grid that wraps around puts them in the same cell */
TEST(stress_crowd_far_apart_never_touches)
{
	const glm::vec2	ways[] = {{1, 0}, {0, 1}, {1, 1}, {-1, 0}, {0, -1}, {1, -1}, {-1, -1}, {-1, 1}};
	t_land			land;
	t_dice			random(1);

	land_make(&land, glm::vec2(0), 16, true);
	t_ecs *ecs = land_ecs(&land, glm::vec2(5000.5f, 5000.5f));
	for (const glm::vec2 way : ways)
		for (int far = 32; far <= 4096; far *= 2)
		{
			spawn_standing(ecs, glm::vec2(3.25f, 3.25f) + way * (float)far);
			/* not exactly the same place in the cell: a wrong neighbour would push */
			spawn_standing(ecs, glm::vec2(3.5f, 3.375f) + way * (float)far + way * 8.0f);
		}
	spawn_standing(ecs, glm::vec2(3.25f, 3.25f));
	for (int i = 0; i < 2000; i++)
	{
		/* one per square of 60 blocks, anywhere in the square */
		const glm::vec2 square(i % 50 - 25, i / 50 - 60);
		spawn_standing(ecs, square * 60.0f + glm::vec2(dice(&random, 0, 59), dice(&random, 0, 59)) + glm::vec2(0, -5000));
	}
	check_nobody_moves(ecs, 10);
	ecs_free(ecs);
}

/* the same places, but by two: each one gets its half of the push, the others change nothing */
TEST(stress_crowd_far_pairs_are_pushed)
{
	std::vector<glm::vec2>	middles;
	t_land					land;

	land_make(&land, glm::vec2(0), 16, true);
	t_ecs *ecs = land_ecs(&land, glm::vec2(5000.5f, 5000.5f));
	for (int far : {0, 128, 256, 512, 1024, 2048, -128, -256, -1024})
		for (int other : {0, 128, 1024, -128, -1024})
		{
			middles.push_back(glm::vec2(far, other) + glm::vec2(0.02f, 0.0f));		// on the side of 4 cells and 4 chunks
			spawn_standing(ecs, middles.back() + glm::vec2(0.1f, 0.05f));
			spawn_standing(ecs, middles.back() - glm::vec2(0.1f, 0.05f));
		}
	run_ticks(ecs, 10);
	for (size_t i = 0; i < middles.size(); i++)
	{
		const glm::vec2 a = ecs->position[2 * i], b = ecs->position[2 * i + 1];

		CHECK_NEAR(glm::length(a - b), 2 * WALKER_RADIUS, 0.01);
		CHECK_NEAR(glm::length((a + b) * 0.5f - middles[i]), 0, 0.01);
	}
	ecs_free(ecs);
}

/* many at the same place, on a corner of 4 chunks: they spread, whatever their cells */
TEST(stress_crowd_spreads_from_one_point)
{
	for (const glm::vec2 place : {glm::vec2(0), glm::vec2(-16, 32), glm::vec2(-128.5f, 127.5f)})
	{
		t_land land;

		land_make(&land, place, 32, true);
		t_ecs *ecs = land_ecs(&land, place + FAR_AWAY);
		for (int i = 0; i < 150; i++)
			spawn_standing(ecs, place);
		run_ticks(ecs, 100);
		const t_overlaps overlaps = measure_overlaps(ecs);
		glm::vec2 middle(0);
		ECS_EACH(ecs, id, COMP_CHASE)
			middle += ecs->position[id] / 150.0f;
		test_log("worst %.3f, mean %.4f, middle %.2f %.2f, radius %.2f", overlaps.worst, overlaps.mean,
			middle.x - place.x, middle.y - place.y, mean_distance(ecs, place));
		CHECK_EQ(count_misplaced(ecs, &land), 0);
		CHECK_LT(overlaps.worst, 0.1);
		CHECK_LT(glm::length(middle - place), 1);
		CHECK_LT(mean_distance(ecs, place), 8);
		ecs_free(ecs);
	}
}

/* the player runs in the crowd: the walkers make room */
TEST(stress_player_is_never_overlapped)
{
	t_land	land;
	float	worst = 0;

	land_make(&land, glm::vec2(0), 48, false);
	t_ecs *ecs = land_ecs(&land, glm::vec2(0.5f));
	ecs_spawn_walkers(ecs, 800, glm::vec2(0), 25);
	run_ticks(ecs, 60);
	for (int tick = 0; tick < 150; tick++)
	{
		const glm::vec2 player = 10.0f * glm::vec2(std::sin(tick * 0.025f), 1 - std::cos(tick * 0.025f));		// 5 blocks per second

		ecs_set_player(ecs, player);
		ecs_tick(ecs);
		worst = std::max(worst, depth_in_player(ecs, player));
	}
	test_log("worst %.4f", worst);
	CHECK_LT(worst, 0.05);
	ecs_free(ecs);
}

/*** The walls ***/

/* is it on the same side of the wall as the player */
static int	count_inside(const t_ecs *ecs, glm::vec2 middle, float radius, bool square)
{
	int count = 0;

	ECS_EACH(ecs, id, COMP_CHASE)
	{
		const glm::vec2 way = glm::abs(ecs->position[id] - middle);
		count += (square ? std::max(way.x, way.y) : way.x + way.y) < radius;
	}
	return count;
}

/*
A wall of one block, square or in diagonal (the blocks only touch by their corners), with bombs that throw the crowd at it.
The crowd is outside, then inside.
*/
TEST(stress_nobody_crosses_a_wall)
{
	for (const glm::ivec2 middle : {glm::ivec2(0, 0), glm::ivec2(-133, 1029)})
	for (const bool square : {true, false})
	for (const bool outside : {true, false})
	{
		const int		half = 12;
		const glm::vec2	center = glm::vec2(middle) + 0.5f;
		t_land			land;
		t_dice			random(3);

		land_make(&land, center, 48, false);
		for (int x = -half; x <= half; x++)
			for (int y = -half; y <= half; y++)
				if ((square ? std::max(abs(x), abs(y)) : abs(x) + abs(y)) == half)
					land_set(&land, middle.x + x, middle.y + y, true);
		t_ecs *ecs = land_ecs(&land, center + (outside ? glm::vec2(0) : glm::vec2(25, 3)));
		ecs->settings.walker_health = 1e9f;
		ecs->settings.bomb_blast = {3, 0, 1};
		ecs->settings.bomb_push = 150;
		while (ecs_count(ecs, COMP_CHASE) < 500)
		{
			const glm::vec2 at(dice(&random, -30, 30), dice(&random, -30, 30));
			const float way = square ? std::max(std::fabs(at.x), std::fabs(at.y)) : std::fabs(at.x) + std::fabs(at.y);
			if (outside ? way > half + 2 : way < half - 2)
				ecs_spawn_walker(ecs, center + at);
		}
		int misplaced = 0;
		for (int tick = 0; tick < 160; tick++)
		{
			/* 5 blocks from the wall: it does not dig it */
			if (tick > 80 && tick % 8 == 0)
			{
				const glm::vec2	at = outside ? glm::vec2(half + 5, square ? tick % 5 : 5) : glm::vec2(0, tick % 3);
				const int		bomb = ecs_spawn_bomb(ecs, center + at);
				ecs->bomb[bomb].fuse = 0;
			}
			ecs_tick(ecs);
			misplaced += count_misplaced(ecs, &land);
		}
		CHECK_EQ(misplaced, 0);
		CHECK_EQ(count_inside(ecs, center, half, square), outside ? 0 : 500);
		CHECK_EQ(ecs->explosion_count, 9);
		ecs_free(ecs);
	}
}

/* chunks that are not loaded are walls, and who is inside waits */
TEST(stress_nobody_enters_unloaded_chunks)
{
	t_land land;

	land_make(&land, glm::vec2(8), 40, false);
	for (int y = -3; y <= 3; y++)
		if (y)
			land_unload(&land, 1, y);			// a wall of chunks, with a door of one chunk at 0
	land_unload(&land, -1, -1);
	t_ecs *ecs = land_ecs(&land, glm::vec2(40.5f, 8.5f));
	const int waits = ecs_spawn_walker(ecs, glm::vec2(-7.5f, -7.5f));
	for (int i = 0; i < 600; i++)
		ecs_spawn_walker(ecs, glm::vec2(-31.5f + i % 30, 1.5f + i / 30));
	int misplaced = 0;
	for (int tick = 0; tick < 600; tick++)
	{
		ecs_tick(ecs);
		misplaced += count_misplaced(ecs, &land) - 1;
	}
	int passed = 0;
	ECS_EACH(ecs, id, COMP_CHASE)
		passed += ecs->position[id].x > 32;
	test_log("%d passed", passed);
	CHECK_EQ(misplaced, 0);
	CHECK_EQ(ecs->position[waits], glm::vec2(-7.5f, -7.5f));
	CHECK_GT(passed, 250);			// 350 measured
	/* the chunk comes: it leaves */
	land.missing.assign(land.missing.size(), 0);
	land.version++;
	run_ticks(ecs, 40);
	CHECK_GT(ecs->position[waits].x, -6);
	ecs_free(ecs);
}

/* a third of stones: most of them appear in one. They go out at once, and stay out */
TEST(stress_spawned_in_the_stones)
{
	t_land land;

	land_make(&land, glm::vec2(-8), 60, false);
	land_stones(&land, 35, glm::vec2(-8), 2);
	t_ecs *ecs = land_ecs(&land, glm::vec2(-8));
	ecs_spawn_walkers(ecs, 1500, glm::vec2(-8), 50);
	const std::vector<glm::vec2> before(ecs->position, ecs->position + ecs->end);
	ecs_tick(ecs);
	float furthest = 0;
	for (size_t id = 0; id < before.size(); id++)
		furthest = std::max(furthest, glm::length(ecs->position[id] - before[id]));
	test_log("the furthest hole was at %.2f", furthest);
	CHECK_LT(furthest, 6);
	int misplaced = count_misplaced(ecs, &land);
	for (int tick = 0; tick < 60; tick++)
	{
		ecs_tick(ecs);
		misplaced += count_misplaced(ecs, &land);
	}
	CHECK_EQ(misplaced, 0);
	ecs_free(ecs);
}

/* a door of one block, the player behind: the crowd does not lock it */
TEST(stress_crowd_passes_a_door)
{
	t_land land;

	land_make(&land, glm::vec2(-8), 40, false);
	for (int y = -48; y < 48; y++)
		if (y != 5)
			land_set(&land, -16, y, true);
	t_ecs *ecs = land_ecs(&land, glm::vec2(-2.5f, -3.5f));
	ecs_spawn_walkers(ecs, 200, glm::vec2(-30.5f, 0.5f), 9);
	int misplaced = 0;
	for (int tick = 0; tick < 800; tick++)
	{
		ecs_tick(ecs);
		misplaced += count_misplaced(ecs, &land);
	}
	int passed = 0;
	ECS_EACH(ecs, id, COMP_CHASE)
		passed += ecs->position[id].x > -15;
	test_log("%d of 200 passed", passed);
	CHECK_EQ(misplaced, 0);
	CHECK_GT(passed, 45);				// 62 to 71 measured, with 12 crowds
	ecs_free(ecs);
}

/*
The player right in front of the door: they arrive from both sides at once, and two of them can lock it.
Measured with 48 crowds: 33 to 40 pass. If the ones that are stuck do not get thinner: 0 to 22.
*/
TEST(stress_a_door_is_never_locked)
{
	for (int seed = 0; seed < 5; seed++)
	{
		t_land	land;
		int		passed = 0;

		land_make(&land, glm::vec2(0), 40, false);
		for (int y = -48; y < 64; y++)
			if (y)
				land_set(&land, -1, y, true);
		t_ecs *ecs = land_ecs(&land, glm::vec2(2.5f, 0.5f));
		ecs->random += seed * 7919;
		ecs_spawn_walkers(ecs, 40, glm::vec2(-14.5f, 0.5f), 9);
		run_ticks(ecs, 600);
		ECS_EACH(ecs, id, COMP_CHASE)
			passed += ecs->position[id].x > 0;
		test_log("%d of 40 passed", passed);
		CHECK_GT(passed, 26);
		ecs_free(ecs);
	}
}

/* without the arrows, a walker still goes around the stone in front of it */
TEST(stress_chase_in_line_goes_around_a_stone)
{
	t_land land;

	land_make(&land, glm::vec2(0), 60, false);
	t_ecs *ecs = land_ecs(&land, glm::vec2(40.5f, 0.5f));
	ecs->settings.chase = CHASE_LINE;
	for (int i = 0; i < 9; i++)
	{
		ecs_spawn_walker(ecs, glm::vec2(-20.5f, 6 * i - 23.5f));
		/* on its line to the player */
		const glm::vec2 stone = glm::mix(ecs->position[i], glm::vec2(40.5f, 0.5f), 0.15f);
		land_set(&land, (int)std::floor(stone.x), (int)std::floor(stone.y), true);
	}
	run_ticks(ecs, 30 * ECS_TICK_RATE);
	for (int i = 0; i < 9; i++)
		CHECK_LT(glm::length(ecs->position[i] - glm::vec2(40.5f, 0.5f)), 3);
	ecs_free(ecs);
}

/* two stones at the same place of the tile cache, 64 chunks apart, with somebody against each of them */
TEST(stress_stones_far_apart_are_not_mixed)
{
	t_land land;

	land_make(&land, glm::vec2(0), 1100, true);
	t_ecs *ecs = land_ecs(&land, glm::vec2(5000.5f, 0.5f));
	for (int i = 0; i < 9; i++)
	{
		const glm::ivec2 far = 1024 * glm::ivec2(i % 3 - 1, i / 3 - 1);

		land_set(&land, far.x + 4 + i, far.y, true);		// each one a bit further
		const int id = spawn_standing(ecs, glm::vec2(far) + 0.5f);
		ecs->mask[id] &= ~COMP_CHASE;						// thrown: nothing slows it
		ecs->velocity[id].v = glm::vec2(4, 0);
	}
	run_ticks(ecs, 80);
	for (int i = 0; i < 9; i++)
		CHECK_NEAR(ecs->position[i].x - 1024 * (i % 3 - 1), 4 + i - WALKER_RADIUS, 0.01);
	ecs_free(ecs);
}


TEST(stress_many_crowd_moves)
{
	const t_gathering crowd = gather(glm::vec2(-100.5f, 60.5f), 20000, 95, 50, CHASE_FLOW);

	CHECK_EQ(crowd.misplaced, 0);
	CHECK_LT(crowd.overlaps.worst, 0.5);
	CHECK_LT(crowd.overlaps.mean, 0.1);
	CHECK_LT(crowd.in_player, 0.1);
	CHECK_LT(crowd.end, crowd.start - 5);
}

/* the land of a million walkers is wide: 20,000 that never touch, over 5,600 blocks */
TEST(stress_many_far_apart_never_touch)
{
	t_land	land;
	t_dice	random(1);

	land_make(&land, glm::vec2(0), 16, true);
	t_ecs *ecs = land_ecs(&land, glm::vec2(5000.5f, 5000.5f));
	for (int i = 0; i < 20000; i++)
		spawn_standing(ecs, 40.0f * glm::vec2(i % 141 - 70, i / 141 - 70)
			+ glm::vec2(dice(&random, 0, 39), dice(&random, 0, 39)));
	check_nobody_moves(ecs, 5);
	ecs_free(ecs);
}

/* walkers that are not as close as they should be after 20 seconds, out of 200 that start 120 blocks away */
static int	count_late(int chase)
{
	t_land	land;
	land_make(&land, glm::vec2(0), 160, true);
	land_stones(&land, 8, glm::vec2(0), 3);
	t_ecs	*ecs = land_ecs(&land, glm::vec2(0.5f));
	t_dice	random(5);
	int		late = 0;

	ecs->settings.chase = chase;
	ecs->settings.flow_radius = 16;
	for (int i = 0; i < 200; i++)
	{
		const float angle = dice(&random, 0, 6.28f);
		ecs_spawn_walker(ecs, 120.0f * glm::vec2(std::cos(angle), std::sin(angle)));
	}
	run_ticks(ecs, 20 * ECS_TICK_RATE);
	ECS_EACH(ecs, id, COMP_CHASE)
		late += glm::length(ecs->position[id]) > 120 - 0.6f * 20 * ecs->chase[id].speed;
	ecs_free(ecs);
	return late;
}

/* Further than the flow field, they do as well as without it. They stayed against the first stone: 197 were late */
TEST(stress_far_outside_of_the_flow_field)
{
	const int line = count_late(CHASE_LINE), flow = count_late(CHASE_FLOW);

	test_log("late: %d straight, %d with the flow field", line, flow);
	CHECK_LE(flow, line + 10);
	CHECK_LE(line, 50);
}
