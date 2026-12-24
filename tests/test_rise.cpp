/* The walkers that climb out of the ground when they appear */
#include "framework/test.hpp"

#include <classes/ECS/ECS.hpp>

static t_ecs	*climbing(float seconds)
{
	const t_terrain	flat = {NULL, [](void *) { return 1u; },
		[](void *, int, int, t_tile_rows *solid) { *solid = t_tile_rows(); return true; },
		[](void *, int, int, const t_tile_rows *) {}};
	t_ecs			*ecs = ecs_create(flat);

	ecs->settings.rise_time = seconds;
	ecs_set_player(ecs, glm::vec2(0.5f));
	return ecs;
}

/* It stays where it is, does not hit the player next to it, and comes out: the arms, the body, then the arms go down */
TEST(rise_then_walk_and_attack)
{
	t_ecs	*ecs = climbing(1);
	float	blend, last = 2;
	int		ticks = 0;

	ecs->settings.walker_damage = 1;
	const int id = ecs_spawn_walker(ecs, glm::vec2(1.5f, 0.5f));
	CHECK(ecs->last_pose[id].raise > 1.9f);
	while (ecs->chase[id].stuck_time < 0 && ticks < 100)
	{
		ecs_tick(ecs);
		ticks++;
		const float raise = ecs_read_snapshot(ecs, &blend)->curr[0].raise;
		CHECK(raise <= last && ecs->blows == 0 && ecs->position[id] == glm::vec2(1.5f, 0.5f));
		last = raise;
	}
	CHECK(ticks >= ECS_TICK_RATE && ticks <= 2 * ECS_TICK_RATE + 1);
	CHECK(last < 0.5f);						// the attack can start in the same tick
	for (int tick = 0; tick < 40; tick++)
		ecs_tick(ecs);
	CHECK_GT(ecs->blows, 0u);
	ecs_free(ecs);
}

/* It can be pushed and killed before it is out */
TEST(rise_does_not_protect)
{
	t_ecs *ecs = climbing(5);

	const int a = ecs_spawn_walker(ecs, glm::vec2(8.5f, 0.5f)), b = ecs_spawn_walker(ecs, glm::vec2(8.7f, 0.5f));
	ecs_tick(ecs);
	CHECK_GT(glm::distance(ecs->position[a], ecs->position[b]), 0.5f);
	ecs->settings.bomb_fuse = 0;
	ecs->settings.bomb_damage = 100000;
	ecs_spawn_bomb(ecs, glm::vec2(8.5f, 0.5f));
	ecs_tick(ecs);
	ecs_tick(ecs);
	CHECK_EQ(ecs->death_count, 2);
	ecs_free(ecs);
}

TEST(rise_only_when_asked)
{
	t_ecs *ecs = climbing(0);

	const int id = ecs_spawn_walker(ecs, glm::vec2(8.5f, 0.5f));
	CHECK(ecs->chase[id].stuck_time == 0 && ecs->last_pose[id].raise == 0);
	ecs_tick(ecs);
	CHECK(ecs->position[id].x < 8.5f);
	ecs_free(ecs);
}
