/*
The walkers in the real world (chunks, player, ECS together):
where they appear, and what they do when the player moves.
The ECS ticks 20 times per second: one tick every 3 frames.
A walker runs at 2.5 to 4 blocks per second, after a short speed up.
*/
#include "framework/test.hpp"

#include <classes/World/AChunk.hpp>

static float	distance(glm::vec2 a, glm::vec2 b)
{
	return glm::length(a - b);
}

TEST(entities_appear_where_the_params_say)
{
	Simulation sim(test_params("", "entity = 5 6\nentity = -7 8"));

	const std::vector<glm::vec2> entities = sim.entityPositions();
	REQUIRE(entities.size() == 2);
	CHECK_EQ(entities[0], glm::vec2(5, 6));
	CHECK_EQ(entities[1], glm::vec2(-7, 8));
}

TEST(entities_appear_around_player_start)
{
	Simulation sim(test_params("crowd.conf", "player.start = 100 50"));

	const std::vector<glm::vec2> entities = sim.entityPositions();
	CHECK_EQ(entities.size(), 50u);
	for (const glm::vec2 &entity : entities)
		CHECK_LE(distance(entity, glm::vec2(100, 50)), 40.01f);
}

TEST(entities_same_seed_same_places)
{
	std::vector<glm::vec2> first, second, other;
	{
		Simulation sim(test_params("crowd.conf"));
		first = sim.entityPositions();
	}
	{
		Simulation sim(test_params("crowd.conf"));
		second = sim.entityPositions();
	}
	{
		Simulation sim(test_params("crowd.conf", "world.seed = 43"));
		other = sim.entityPositions();
	}
	CHECK(first == second);
	CHECK(first != other);
}

TEST(entities_chase_the_player)
{
	Simulation sim(test_params("open_field.conf", "entity = 20 0"));
	REQUIRE(sim.waitForChunks());

	sim.frames(120);
	const glm::vec2 entity = sim.entityPositions()[0];
	test_log("after 2 s: %.2f %.2f", entity.x, entity.y);
	/* 2 seconds at 2.5 to 4 blocks per second, minus the speed up */
	CHECK_LT(entity.x, 20 - 4);
	CHECK_GT(entity.x, 20 - 8.5);
	CHECK_NEAR(entity.y, 0, 0.5);
}

TEST(entities_follow_the_player_who_walks_away)
{
	Simulation sim(test_params("open_field.conf", "entity = 10 0"));
	REQUIRE(sim.waitForChunks());

	/* the player walks 12 blocks west, faster than the walker */
	sim.walk(Simulation::LEFT, 120);
	const glm::vec2 player = sim.playerPosition();
	const glm::vec2 entity = sim.entityPositions()[0];

	test_log("player at %.2f %.2f, entity at %.2f %.2f", player.x, player.y, entity.x, entity.y);
	CHECK_NEAR(player.x, -12, 0.01);
	CHECK_LT(entity.x, 6);
	CHECK_GT(entity.x, player.x);
	CHECK_NEAR(entity.y, 0, 0.5);
}

TEST(entities_come_from_every_side)
{
	Simulation sim(test_params("open_field.conf",
		"entity = 12 0\nentity = -12 0\nentity = 0 12\nentity = 0 -12\nentity = 9 9"));
	REQUIRE(sim.waitForChunks());

	const std::vector<glm::vec2> before = sim.entityPositions();
	sim.frames(60);
	const std::vector<glm::vec2> after = sim.entityPositions();

	REQUIRE(after.size() == before.size());
	for (size_t i = 0; i < after.size(); i++)
	{
		const float closer = distance(before[i], glm::vec2(0)) - distance(after[i], glm::vec2(0));
		test_log("entity %zu: %.2f %.2f -> %.2f %.2f, %.2f closer",
			i, before[i].x, before[i].y, after[i].x, after[i].y, closer);
		CHECK_GT(closer, 1.5f);
	}
}

TEST(entities_stay_next_to_the_player)
{
	Simulation sim(test_params("open_field.conf", "entity = 5 0"));
	REQUIRE(sim.waitForChunks());

	sim.frames(300);
	const glm::vec2 entity = sim.entityPositions()[0];
	test_log("entity at %f %f", entity.x, entity.y);
	CHECK(std::isfinite(entity.x) && std::isfinite(entity.y));
	CHECK_LT(distance(entity, sim.playerPosition()), 1.5f);
}

/* a walker is a box of radius 0.35: is it inside the stones x = 5, z = -half..half? */
static int	frames_inside_wall(Simulation &sim, int half, int ticks)
{
	int inside = 0;

	for (int i = 0; i < ticks; i++)
	{
		sim.frames(3);
		const glm::vec2 e = sim.entityPositions()[0];
		inside += e.x + 0.35f > 5 && e.x - 0.35f < 6 && e.y + 0.35f > -half && e.y - 0.35f < half + 1;
		if (i % 20 == 19)
			test_log("%.0f s: %.2f %.2f", (i + 1) / 20.0f, e.x, e.y);
	}
	return inside;
}

TEST(entities_walk_around_a_stone)
{
	Simulation sim(test_params("open_field.conf", "entity = 10 0"));
	REQUIRE(sim.waitForChunks());
	REQUIRE(sim.setBlock(5, 0, STONE));

	CHECK_EQ(frames_inside_wall(sim, 0, 100), 0);
	CHECK_LT(distance(sim.entityPositions()[0], sim.playerPosition()), 2);
}

/*
walkers.chase = 0: the detours are short (0.4 s) and turn back towards the player,
so a wall of 3 blocks or more stops them. The flow field knows the way around.
*/
TEST(entities_and_a_long_wall)
{
	for (int chase : {CHASE_LINE, CHASE_FLOW})
	{
		Simulation sim(test_params("open_field.conf", "entity = 10 0\nwalkers.chase = " + std::to_string(chase)));
		REQUIRE(sim.waitForChunks());
		for (int z = -3; z <= 3; z++)
			REQUIRE(sim.setBlock(5, z, STONE));

		CHECK_EQ(frames_inside_wall(sim, 3, 100), 0);
		const glm::vec2 entity = sim.entityPositions()[0];
		CHECK(std::isfinite(entity.x) && std::isfinite(entity.y));
		if (chase == CHASE_LINE)
			CHECK_NEAR(entity.x, 6.35, 0.1);
		else
			CHECK_LT(distance(entity, sim.playerPosition()), 1);
	}
}

TEST(entities_far_from_the_chunks_do_not_move)
{
	/* render distance 3: chunks are loaded up to 4 * 16 = 64 blocks away */
	Simulation sim(test_params("open_field.conf", "entity = 500 0"));
	REQUIRE(sim.waitForChunks());

	sim.frames(60);
	CHECK_EQ(sim.entityPositions()[0], glm::vec2(500, 0));
}

TEST(entities_stop_when_the_chunks_are_unloaded)
{
	Simulation sim(test_params("open_field.conf", "entity = 20 0\nwalkers.chase = 0"));
	REQUIRE(sim.waitForChunks());
	sim.frames(30);
	const float before = sim.entityPositions()[0].x;
	CHECK_LT(before, 20);

	/* a stone appears in front of it while it walks */
	REQUIRE(sim.setBlock(10, 0, STONE));
	REQUIRE(sim.setBlock(10, -1, STONE));
	sim.frames(180);
	CHECK_GT(sim.entityPositions()[0].x, 11);

	/* far away: its chunks are removed */
	sim.teleportPlayer(glm::vec2(1000, 0));
	const glm::vec2 stopped = sim.entityPositions()[0];
	sim.frames(60);
	CHECK_EQ(sim.entityPositions()[0], stopped);
}

TEST(entities_bomb_placed_by_the_player_explodes)
{
	Simulation sim(test_params("open_field.conf"));
	REQUIRE(sim.waitForChunks());

	sim.placeBomb();
	sim.frames(3);
	CHECK_EQ(sim.entityCount(MODEL_BOMB), 1);

	/* the fuse is 2 seconds */
	for (int i = 0; i < 50 && sim.entityCount(MODEL_BOMB) > 0; i++)
		sim.frames(3);
	test_log("bomb gone after %d frames", sim.frameCount());
	CHECK_EQ(sim.entityCount(MODEL_BOMB), 0);
	CHECK_EQ(sim.ecs().explosion_count, 1);
}

/* under the feet of the player, and nothing moves it: walkers, player, other explosions */
TEST(entities_bomb_never_moves)
{
	Simulation sim(test_params("open_field.conf", "entity = 5 2\nentity = -4 3\nentity = 2 -5"));
	REQUIRE(sim.waitForChunks());

	sim.walk(Simulation::RIGHT, 20);
	const glm::vec2 feet = sim.playerPosition();
	sim.placeBomb();
	sim.frames(3);
	REQUIRE(sim.entityCount(MODEL_BOMB) == 1);
	CHECK_EQ(sim.entityPositions(MODEL_BOMB)[0], feet);

	const int other = ecs_spawn_bomb(&sim.ecs(), feet + glm::vec2(1.5f, 0));
	sim.ecs().bomb[other].fuse = 0.2f;
	int looked = 0;
	for (int i = 0; i < 60 && sim.entityCount(MODEL_BOMB) > 0; i++)
	{
		if (sim.ecs().explosion_count == 0)
			CHECK_EQ(sim.entityPositions(MODEL_BOMB)[0], feet);
		looked++;
		sim.walk(Simulation::LEFT, 3);
		if (sim.ecs().explosion_count == 1)
			CHECK_EQ(sim.entityPositions(MODEL_BOMB).at(0), feet);
	}
	CHECK_GT(looked, 3);
	CHECK_EQ(sim.ecs().explosion_count, 2);
}
