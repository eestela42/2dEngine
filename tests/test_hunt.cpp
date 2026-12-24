/* The rivals look for each other */
#include "framework/test.hpp"

#include <classes/ECS/ECS.hpp>

static t_ecs	*hunting(float range)
{
	const t_terrain	flat = {NULL, [](void *) { return 1u; },
		[](void *, int, int, t_tile_rows *solid) { *solid = t_tile_rows(); return true; },
		[](void *, int, int, const t_tile_rows *) {}};
	t_ecs			*ecs = ecs_create(flat);

	ecs->settings.hunt_range = range;
	ecs_set_player(ecs, glm::vec2(200.5f, 0.5f));
	return ecs;
}

/* The first walker, and another one next to it of the camp that is asked. Returns the way of the first one after a tick */
static glm::vec2	way_next_to(float range, bool enemy, glm::vec2 other, glm::vec2 player)
{
	t_ecs *ecs = hunting(range);

	ecs->settings.rivals = 50;
	ecs->settings.walker_speed = glm::vec2(3);
	ecs_set_player(ecs, player);
	ecs_spawn_walker(ecs, glm::vec2(2.5f, 2.5f));
	int id = 1;
	while ((camp_of(&ecs->settings, id) != camp_of(&ecs->settings, 0)) != enemy)
		id++;
	for (int i = 1; i <= id; i++)				// the ones before are far away
		ecs_spawn_walker(ecs, i == id ? other : glm::vec2(-150.5f, 10.5f * i));
	ecs_tick(ecs);
	const glm::vec2 v = glm::normalize(ecs->velocity[0].v);
	ecs_free(ecs);
	return v;
}

TEST(hunt_goes_to_the_enemy)
{
	const glm::vec2 far(200.5f, 2.5f), up(2.5f, 6.5f);

	CHECK_NEAR(way_next_to(6, true, up, far).y, 1, 0.01);				// in the next cell
	CHECK_NEAR(way_next_to(6, true, glm::vec2(-1.5f, 2.5f), far).x, -1, 0.01);	// the cells under 0 too
	CHECK_NEAR(way_next_to(6, false, up, far).x, 1, 0.01);				// a friend: to the player
	CHECK_NEAR(way_next_to(3, true, up, far).x, 1, 0.01);				// too far
	CHECK_NEAR(way_next_to(0, true, up, far).x, 1, 0.01);
	CHECK_NEAR(way_next_to(6, true, up, glm::vec2(5.5f, 2.5f)).x, 1, 0.01);	// the player is closer
}
