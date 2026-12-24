/* The walkers that leap over the others */
#include "framework/test.hpp"

#include <classes/ECS/ECS.hpp>

static t_ecs	*leaping(int percent)
{
	const t_terrain	flat = {NULL, [](void *) { return 1u; },
		[](void *, int, int, t_tile_rows *solid) { *solid = t_tile_rows(); return true; },
		[](void *, int, int, const t_tile_rows *) {}};
	t_ecs			*ecs = ecs_create(flat);

	ecs->settings.leapers = percent;
	ecs_set_player(ecs, glm::vec2(200.5f, 0.5f));
	return ecs;
}

static float	raise_of(t_ecs *ecs)
{
	float blend;

	return ecs_read_snapshot(ecs, &blend)->curr[0].raise;
}

TEST(leap_up_and_down_and_faster)
{
	t_ecs	*ecs = leaping(100), *still = leaping(0);
	float	top = 0;
	int		in_air = 0;

	for (t_ecs *one : {ecs, still})
	{
		one->settings.walker_speed = glm::vec2(3);
		ecs_spawn_walker(one, glm::vec2(0.5f));
	}
	for (int tick = 0; tick < 2 * LEAP_PERIOD; tick++)
	{
		ecs_tick(ecs);
		ecs_tick(still);
		CHECK(raise_of(ecs) <= 0 && raise_of(ecs) >= -1);
		CHECK_EQ(raise_of(still), 0.0f);
		in_air += raise_of(ecs) < 0;
		top = std::min(top, raise_of(ecs));
	}
	CHECK_EQ(top, -1.0f);
	CHECK_EQ(in_air, 2 * (LEAP_TICKS - 1));
	/* 2 leaps of 0.55 second, 3 blocks per second more */
	CHECK_NEAR(ecs->position[0].x - still->position[0].x, 2 * 0.55f * 3, 0.7);
	ecs_free(ecs);
	ecs_free(still);
}

/* Two in the same place: nothing while one is in the air, and they are pushed when it is back */
TEST(leap_over_the_others)
{
	t_ecs *ecs = leaping(1);							// the number 0 only

	ecs->settings.walker_speed = glm::vec2(0);
	ecs_spawn_walker(ecs, glm::vec2(0.5f));
	ecs->tick = LEAP_PERIOD;
	const int other = ecs_spawn_walker(ecs, glm::vec2(0.6f, 0.5f));
	for (int tick = 1; tick < LEAP_TICKS; tick++)
	{
		ecs_tick(ecs);
		CHECK_NEAR(glm::distance(ecs->position[0], ecs->position[other]), 0.1, 0.001);
	}
	ecs_tick(ecs);
	CHECK_GT(glm::distance(ecs->position[0], ecs->position[other]), 0.6);
	ecs_free(ecs);
}
