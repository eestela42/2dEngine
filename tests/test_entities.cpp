/*
The entities: where they appear, and what they do when the player moves.
The ECS runs one cycle every 3 frames (60 fps, 20 ticks per second),
and an entity chasing the player moves 0.5 block per cycle.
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
	{
		CHECK_LE(std::fabs(entity.x - 100), 40.5f);
		CHECK_LE(std::fabs(entity.y - 50), 40.5f);
	}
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

	/* 60 frames: 20 cycles of 0.5 block */
	sim.frames(60);
	const glm::vec2 entity = sim.entityPositions()[0];
	CHECK_NEAR(entity.x, 10, 0.01);
	CHECK_NEAR(entity.y, 0, 0.01);
}

TEST(entities_follow_the_player_who_walks_away)
{
	Simulation sim(test_params("open_field.conf", "entity = 10 0"));
	REQUIRE(sim.waitForChunks());

	const float before = distance(sim.entityPositions()[0], sim.playerPosition());
	/* the player walks 12 blocks west, the entity can do 20 */
	sim.walk(Simulation::LEFT, 120);
	const glm::vec2 player = sim.playerPosition();
	const glm::vec2 entity = sim.entityPositions()[0];

	test_log("player at %.2f %.2f, entity at %.2f %.2f", player.x, player.y, entity.x, entity.y);
	CHECK_NEAR(player.x, -12, 0.01);
	CHECK_LT(entity.x, 0);
	CHECK_NEAR(entity.y, 0, 0.01);
	CHECK_LT(distance(entity, player), before);
	CHECK_LT(distance(entity, player), 3);
}

TEST(entities_come_from_every_side)
{
	Simulation sim(test_params("open_field.conf",
		"entity = 12 0\nentity = -12 0\nentity = 0 12\nentity = 0 -12\nentity = 9 9"));
	REQUIRE(sim.waitForChunks());

	const std::vector<glm::vec2> before = sim.entityPositions();
	sim.frames(30);
	const std::vector<glm::vec2> after = sim.entityPositions();

	REQUIRE(after.size() == before.size());
	for (size_t i = 0; i < after.size(); i++)
	{
		test_log("entity %zu: %.2f %.2f -> %.2f %.2f", i, before[i].x, before[i].y, after[i].x, after[i].y);
		/* 10 cycles of 0.5 block straight to the player */
		CHECK_NEAR(distance(before[i], glm::vec2(0)) - distance(after[i], glm::vec2(0)), 5, 0.01);
	}
}

TEST(entities_stay_on_the_player_once_they_reach_it)
{
	Simulation sim(test_params("open_field.conf", "entity = 10 0"));
	REQUIRE(sim.waitForChunks());

	/* 20 cycles to reach the player, then 20 more on it */
	sim.frames(120);
	const glm::vec2 entity = sim.entityPositions()[0];
	test_log("entity at %f %f", entity.x, entity.y);
	CHECK(std::isfinite(entity.x) && std::isfinite(entity.y));
	CHECK_LT(distance(entity, sim.playerPosition()), 1);
}

TEST(entities_are_stopped_by_a_wall)
{
	Simulation sim(test_params("open_field.conf", "entity = 10 0"));
	REQUIRE(sim.waitForChunks());
	for (int z = -3; z <= 3; z++)
		REQUIRE(sim.setBlock(5, z, STONE));

	sim.frames(120);
	const glm::vec2 entity = sim.entityPositions()[0];
	test_log("entity stopped at %.2f %.2f", entity.x, entity.y);
	CHECK_GE(entity.x, 6);
	CHECK_LT(entity.x, 7);
}

TEST(entities_far_from_the_chunks_do_not_move)
{
	/* render distance 3: chunks are loaded up to 4 * 16 = 64 blocks away */
	Simulation sim(test_params("open_field.conf", "entity = 500 0"));
	REQUIRE(sim.waitForChunks());

	sim.frames(60);
	CHECK_EQ(sim.entityPositions()[0], glm::vec2(500, 0));
}
