/*
The player: where it starts, how the keys move it, what stops it.
*/
#include "framework/test.hpp"

#include <classes/World/AChunk.hpp>

TEST(player_starts_at_player_start)
{
	Simulation sim(test_params("", "player.start = 10 -20"));

	CHECK_EQ(sim.playerPosition(), glm::vec2(10, -20));
}

TEST(player_walks_where_the_keys_say)
{
	Simulation sim(test_params("open_field.conf"));
	REQUIRE(sim.waitForChunks());

	/* player.speed is 0.1 block per frame */
	sim.walk(Simulation::RIGHT, 30);
	CHECK_NEAR(sim.playerPosition().x, 3, 0.01);
	CHECK_NEAR(sim.playerPosition().y, 0, 0.01);

	sim.walk(Simulation::FORWARD, 30);
	CHECK_NEAR(sim.playerPosition().x, 3, 0.01);
	CHECK_NEAR(sim.playerPosition().y, -3, 0.01);

	sim.walk(Simulation::LEFT, 30);
	sim.walk(Simulation::BACKWARD, 30);
	CHECK_NEAR(sim.playerPosition().x, 0, 0.01);
	CHECK_NEAR(sim.playerPosition().y, 0, 0.01);
}

TEST(player_speed_comes_from_the_params)
{
	Simulation sim(test_params("open_field.conf", "player.speed = 0.5"));
	REQUIRE(sim.waitForChunks());

	sim.walk(Simulation::RIGHT, 10);
	CHECK_NEAR(sim.playerPosition().x, 5, 0.01);
}

TEST(player_sprints_20_times_faster)
{
	Simulation sim(test_params("open_field.conf"));
	REQUIRE(sim.waitForChunks());

	sim.walk(Simulation::RIGHT, 10, true);
	CHECK_NEAR(sim.playerPosition().x, 20, 0.01);
}

/* a wall of stones across the way, at x = 5 */
static void	wall(Simulation &sim, int x)
{
	for (int z = -3; z <= 3; z++)
		REQUIRE(sim.setBlock(x, z, STONE));
}

TEST(player_is_stopped_by_a_wall)
{
	Simulation sim(test_params("open_field.conf"));
	REQUIRE(sim.waitForChunks());
	wall(sim, 5);

	sim.walk(Simulation::RIGHT, 100);
	test_log("player stopped at x = %.2f", sim.playerPosition().x);
	CHECK_LT(sim.playerPosition().x, 5);
	CHECK_GT(sim.playerPosition().x, 4.5);
}

TEST(player_without_collision_walks_through_walls)
{
	Simulation sim(test_params("open_field.conf", "player.collision = false"));
	REQUIRE(sim.waitForChunks());
	wall(sim, 5);

	sim.walk(Simulation::RIGHT, 100);
	CHECK_NEAR(sim.playerPosition().x, 10, 0.01);
}
