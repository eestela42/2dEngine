/*
The terrain and the chunks around the player.
*/
#include "framework/test.hpp"

#include <classes/World/AChunk.hpp>

/* the stones of a square of the world, as a text: same text, same terrain */
static std::string	stones(Simulation &sim, int half)
{
	std::string map;

	for (int z = -half; z < half; z++)
		for (int x = -half; x < half; x++)
			map += sim.isBlock(x, z) ? '#' : '.';
	return map;
}

TEST(world_chunks_load_around_the_player)
{
	Simulation	sim(test_params());
	const int	side = 2 * (sim.params().world.render_distance + 1) + 1;

	REQUIRE(sim.waitForChunks());
	CHECK_EQ(sim.loadedChunks(), side * side);
	CHECK_EQ(sim.seed(), 42);
}

TEST(world_same_seed_gives_the_same_stones)
{
	std::string first, second, other;
	{
		Simulation sim(test_params());
		REQUIRE(sim.waitForChunks());
		first = stones(sim, 32);
	}
	{
		Simulation sim(test_params());
		REQUIRE(sim.waitForChunks());
		second = stones(sim, 32);
	}
	{
		Simulation sim(test_params("", "world.seed = 43"));
		REQUIRE(sim.waitForChunks());
		other = stones(sim, 32);
	}
	CHECK(first == second);
	CHECK(first != other);
}

TEST(world_stone_percent_is_respected)
{
	Simulation sim(test_params("", "world.stone_percent = 5"));
	REQUIRE(sim.waitForChunks());

	const std::string	map = stones(sim, 32);
	const double		percent = 100.0 * std::count(map.begin(), map.end(), '#') / map.size();

	test_log("%.2f %% of stone", percent);
	CHECK_GT(percent, 3.5);
	CHECK_LT(percent, 6.5);
}

TEST(world_open_field_has_no_stone)
{
	Simulation sim(test_params("open_field.conf"));
	REQUIRE(sim.waitForChunks());

	const std::string map = stones(sim, 32);
	CHECK_EQ(std::count(map.begin(), map.end(), '#'), 0);
}

/* each world has its own seed and stones: nothing is shared by the whole program */
TEST(world_two_worlds_keep_their_own_terrain)
{
	Simulation	few(test_params("", "world.stone_percent = 5"));
	Simulation	full(test_params("", "world.stone_percent = 100\nworld.seed = 43"));
	REQUIRE(few.waitForChunks());
	REQUIRE(full.waitForChunks());

	/* make the chunks of the first world again, now that the second one has started */
	few.chunks().unloadAllChunks();
	REQUIRE(few.waitForChunks());
	const std::string	fewMap = stones(few, 32);
	const std::string	fullMap = stones(full, 32);

	CHECK_LT(std::count(fewMap.begin(), fewMap.end(), '#'), (long)fewMap.size() / 10);
	CHECK_EQ(std::count(fullMap.begin(), fullMap.end(), '#'), (long)fullMap.size());
}

TEST(world_blocks_can_be_placed)
{
	Simulation sim(test_params("open_field.conf"));
	REQUIRE(sim.waitForChunks());

	CHECK(!sim.isBlock(3, -2));
	CHECK(sim.setBlock(3, -2, STONE));
	CHECK(sim.isBlock(3, -2));
	CHECK(sim.setBlock(3, -2, 0));
	CHECK(!sim.isBlock(3, -2));
}

TEST(world_chunks_follow_the_player)
{
	Simulation sim(test_params("open_field.conf"));
	REQUIRE(sim.waitForChunks());

	sim.walk(Simulation::RIGHT, 100, true);
	const glm::vec2 player = sim.playerPosition();
	test_log("player at %.1f %.1f", player.x, player.y);
	REQUIRE(player.x > 100);
	REQUIRE(sim.waitForChunks());
	/* the chunks around the new place are there, the ones of the start are not */
	CHECK(sim.setBlock((int)player.x + 30, (int)player.y, STONE));
	CHECK(!sim.setBlock(0, 0, STONE));
}
