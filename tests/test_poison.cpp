/* The gas that the bombs leave */
#include "framework/test.hpp"
#include "framework/stress.hpp"

#include <classes/ECS/ECS.hpp>

#include <memory>
#include <numeric>

#define HOME	glm::vec2(0.5f)

static int	total(const t_ecs *ecs)
{
	return std::accumulate(std::begin(ecs->poison.cells), std::end(ecs->poison.cells), 0);
}

/* A bomb that only leaves its gas, in the first tick */
static t_ecs	*gassed(t_land *land, float damage, float seconds)
{
	t_ecs *ecs = land_ecs(land, HOME);

	ecs->settings.bomb_fuse = ecs->settings.bomb_damage = ecs->settings.bomb_push = 0;
	ecs->settings.bomb_blast = {1.5f, 0, 1};
	ecs->settings.poison_damage = damage;
	ecs->settings.poison_time = seconds;
	ecs_send_bomb(ecs, HOME);
	return ecs;
}

TEST(poison_goes_around_the_walls)
{
	t_land land;

	land_make(&land, HOME, 100, true);
	for (int i = -5; i <= 5; i++)					// a room, with a door in the wall of x = 5
		for (const glm::ivec2 &wall : {glm::ivec2(i, 5), glm::ivec2(i, -5), glm::ivec2(-5, i), glm::ivec2(5, i)})
			land_set(&land, wall.x, wall.y, wall != glm::ivec2(5, 0));
	t_ecs *ecs = gassed(&land, 1, 60);
	run_ticks(ecs, 200);
	const auto at = [&](float x, float y) { return poison_at(&ecs->poison, glm::vec2(x, y) + 0.5f); };
	CHECK_GT(at(0, 0), 0);
	CHECK_EQ(at(5, 1), 0);							// in the wall
	CHECK_GT(at(7, 0), 0);							// by the door
	CHECK_GT(at(7, 0), at(7, 6));
	CHECK_EQ(at(-7, 0), 0);							// it would have to go all around
	ecs_free(ecs);
}

TEST(poison_nothing_is_lost)
{
	t_land land;

	land_make(&land, HOME, 100, true);
	land_stones(&land, 20, HOME, 3);
	t_ecs *ecs = gassed(&land, 1, 1e9f);
	run_ticks(ecs, 1);
	int before = total(ecs);
	CHECK_GT(before, 5 * POISON_FULL);
	for (int tick = 0; tick < 50; tick++)
	{
		int cells = 0;
		run_ticks(ecs, 1);
		for (uint16_t cell : ecs->poison.cells)
			cells += cell > 0;
		CHECK(total(ecs) <= before);
		CHECK_GT(total(ecs) + 2 * cells + 200, before);		// one for each block and tick, so that it ends
		before = total(ecs);
	}
	ecs_free(ecs);
}

TEST(poison_stays_in_place_when_the_player_walks)
{
	t_land land;

	land_make(&land, HOME, 200, true);
	t_ecs *ecs = gassed(&land, 1, 1e9f), *still = gassed(&land, 1, 1e9f);
	for (int tick = 0; tick < 60; tick++)
	{
		ecs_set_player(ecs, HOME + glm::vec2(tick, -tick * 0.7f));
		run_ticks(ecs, 1);
		run_ticks(still, 1);
	}
	CHECK(ecs->poison.corner != still->poison.corner);
	for (int x = -8; x < 8; x++)
		for (int y = -8; y < 8; y++)
			CHECK_EQ(poison_at(&ecs->poison, glm::vec2(x, y)), poison_at(&still->poison, glm::vec2(x, y)));
	ecs_free(ecs);
	ecs_free(still);
}

TEST(poison_hurts_who_stands_in_it)
{
	t_land land;

	land_make(&land, HOME, 100, true);
	t_ecs *ecs = gassed(&land, 20, 1e9f);
	const int in = spawn_target(ecs, HOME, 100), out = spawn_target(ecs, HOME + 30.0f, 100);
	run_ticks(ecs, 1);
	CHECK_NEAR(ecs->health[in].hp, 99, 0.01);		// 20 in a second, in a tick
	run_ticks(ecs, 20);
	CHECK(ecs->health[in].hp < 95);
	CHECK_EQ(ecs->health[out].hp, 100);
	ecs_free(ecs);
}

TEST(poison_ends)
{
	t_land land;

	land_make(&land, HOME, 100, true);
	for (float damage : {0.0f, 1.0f})
	{
		t_ecs *ecs = gassed(&land, damage, 0.5f);
		run_ticks(ecs, 1);
		CHECK_EQ(ecs->poison.on, damage > 0);
		run_ticks(ecs, 120);
		CHECK(!ecs->poison.on);
		ecs_free(ecs);
	}
	t_ecs *ecs = gassed(&land, 1, 100);
	run_ticks(ecs, 1);
	ecs_send_clear(ecs);
	run_ticks(ecs, 1);
	CHECK_EQ(total(ecs), 0);
	ecs_free(ecs);
}

/* hp left after the way through the gas to the player, that is behind it */
static float	cross(t_land *land, int wary, bool *arrived)
{
	t_ecs *ecs = gassed(land, 20, 1e9f);

	ecs->settings.bomb_blast.radius = 5;
	ecs->settings.wary = wary;
	ecs->settings.walker_health = 1000;
	ecs->settings.walker_speed = glm::vec2(4);
	ecs_set_player(ecs, HOME + glm::vec2(20, 0));
	ecs_spawn_walker(ecs, HOME - glm::vec2(20, 0));
	run_ticks(ecs, 300);
	*arrived = glm::distance(ecs->position[0], ecs->player) < 2;
	const float hp = ecs->health[0].hp;
	ecs_free(ecs);
	return hp;
}

TEST(poison_wary_walkers_go_around)
{
	t_land	land;
	bool	arrived[2];

	land_make(&land, HOME, 100, true);
	const float brave = cross(&land, 0, &arrived[0]), wary = cross(&land, 100, &arrived[1]);
	test_log("hp lost: %.1f, %.1f when it goes around", 1000 - brave, 1000 - wary);
	CHECK(arrived[0] && arrived[1]);
	CHECK_GT(1000 - brave, 3 * (1000 - wary));
}
