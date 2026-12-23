/* A hit stops a walker for a moment */
#include "framework/test.hpp"

#include <classes/ECS/ECS.hpp>

static t_ecs	*staggering(float seconds)
{
	const t_terrain	flat = {NULL, [](void *) { return 1u; },
		[](void *, int, int, t_tile_rows *solid) { *solid = t_tile_rows(); return true; },
		[](void *, int, int, const t_tile_rows *) {}};
	t_ecs			*ecs = ecs_create(flat);

	ecs->settings.stagger_time = seconds;
	ecs_set_player(ecs, glm::vec2(0.5f));
	return ecs;
}

/* A shot that hits it in this tick */
static void	shoot(t_ecs *ecs, glm::vec2 at)
{
	t_shot shot = {};

	shot.pos = at - glm::vec2(2, 0);
	shot.dir = glm::vec2(1, 0);
	shot.bullets = 1;
	shot.speed = 100;
	shot.range = 5;
	shot.damage = 1;
	ecs_send_shot(ecs, &shot);
	ecs_tick(ecs);
}

/* It nearly stops, then walks again. Without the option it does not */
TEST(stagger_stops_the_walk)
{
	for (float time : {0.0f, 0.5f})
	{
		t_ecs	*ecs = staggering(time);
		int		slow = 0;

		ecs->settings.walker_health = 100;
		const int id = ecs_spawn_walker(ecs, glm::vec2(30.5f, 0.5f));
		for (int tick = 0; tick < 20; tick++)
			ecs_tick(ecs);
		const float fast = glm::length(ecs->velocity[id].v);
		shoot(ecs, ecs->position[id]);
		CHECK_GT(ecs->health[id].hurt_time, 0.0f);
		for (int tick = 0; tick < 30; tick++)
		{
			ecs_tick(ecs);
			slow += glm::length(ecs->velocity[id].v) < 0.3f * fast;
		}
		CHECK(time > 0 ? slow >= 5 && slow < 15 : slow == 0);
		CHECK_NEAR(glm::length(ecs->velocity[id].v), fast, 0.1f * fast);
		CHECK(ecs_has(ecs, id, COMP_CHASE));
		ecs_free(ecs);
	}
}

/* The attack is lost: shot often enough, it never hits the player */
TEST(stagger_stops_the_attack)
{
	for (float time : {0.0f, 0.3f})
	{
		t_ecs *ecs = staggering(time);

		ecs->settings.walker_damage = 1;
		ecs->settings.walker_health = 100000;
		ecs->settings.walker_speed = glm::vec2(0);
		const int id = ecs_spawn_walker(ecs, glm::vec2(1.3f, 0.5f));
		for (int tick = 0; tick < 100; tick++)
		{
			if (tick % 4 == 0)
			{
				ecs->position[id] = glm::vec2(1.3f, 0.5f);			// the shots push it
				ecs->health[id].hurt_time = hurt_for(&ecs->settings, 0.15f);
			}
			ecs_tick(ecs);
		}
		CHECK_EQ(ecs->blows > 0, time == 0);
		ecs_free(ecs);
	}
}

/* The light says how much it leans: from all to nothing, and never the light of a fire */
TEST(stagger_light)
{
	t_ecs_settings settings;

	CHECK(hurt_light(&settings, 0.01f) == 1);
	settings.stagger_time = 0.4f;
	CHECK(hurt_light(&settings, 0.4f) == 1);
	CHECK(hurt_light(&settings, 0.2f) < 0.9f && hurt_light(&settings, 0.001f) > FLASH_FIRE);
}
