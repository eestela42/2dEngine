/* Walkers that explode when they die, and the chains that it makes */
#include "framework/test.hpp"

#include <classes/ECS/ECS.hpp>
#include <vector>

static t_ecs	*new_ecs(float health, int exploders = 100)
{
	const t_terrain	flat = {NULL, [](void *) { return 1u; },
		[](void *, int, int, t_tile_rows *solid) { *solid = t_tile_rows(); return true; },
		[](void *, int, int, const t_tile_rows *) {}};
	t_ecs			*ecs = ecs_create(flat);

	ecs->settings.walker_speed = glm::vec2(0);
	ecs->settings.walker_health = health;
	ecs->settings.exploders = exploders;
	ecs_set_player(ecs, glm::vec2(0, 50));
	return ecs;
}

static int	alive(const t_ecs *ecs)
{
	return ecs_count(ecs, COMP_CHASE);
}

TEST(burst_nobody_by_default)
{
	t_ecs *ecs = new_ecs(1, t_ecs_settings().exploders);

	for (int i = 0; i < 100; i++)
		ecs_spawn_walker(ecs, glm::vec2(i % 10, i / 10));
	ecs->health[55].hp = 0;
	for (int tick = 0; tick < 5; tick++)
		ecs_tick(ecs);
	CHECK_EQ(alive(ecs), 99);
	CHECK(ecs->bursts.empty());
	ecs_free(ecs);
}

/* 1.5 block between them: the next one is in the burst, not the one after it */
TEST(burst_goes_one_step_per_tick)
{
	t_ecs *ecs = new_ecs(1);

	for (int i = 0; i < 40; i++)
		ecs_spawn_walker(ecs, glm::vec2(i * 1.5f - 30, 0.5f));
	ecs->health[20].hp = 0;
	for (int tick = 0; tick < 19; tick++)
	{
		ecs_tick(ecs);
		CHECK_EQ(alive(ecs), 40 - (2 * tick + 1));
	}
	for (int tick = 0; tick < 3; tick++)
		ecs_tick(ecs);
	CHECK_EQ(alive(ecs), 0);
	ecs_free(ecs);
}

/* Against a loop on everybody, across the sides of the cells and of the negative numbers too */
TEST(burst_hurts_by_distance)
{
	for (const glm::vec2 center : {glm::vec2(0), glm::vec2(511.9f, -512.1f), glm::vec2(-3000, 77)})
	{
		t_ecs					*ecs = new_ecs(1000);
		std::vector<glm::vec2>	bombs;

		ecs_set_player(ecs, center + 50.0f);
		for (int i = 0; i < 900; i++)
			ecs_spawn_walker(ecs, center + (glm::vec2(i % 30, i / 30) - 14.5f) * 0.95f);
		for (int id = 0; id < 900; id += 41)
		{
			ecs->health[id].hp = 0;
			bombs.push_back(ecs->position[id]);
		}
		ecs_tick(ecs);
		CHECK_EQ((int)ecs->bursts.size(), (int)bombs.size());
		ecs_tick(ecs);
		int hurt = 0;
		ECS_EACH(ecs, id, COMP_CHASE)
		{
			float power = 0;

			for (const glm::vec2 &bomb : bombs)
				power += burst_power(glm::distance(bomb, ecs->position[id]));
			hurt += power > 0;
			CHECK_NEAR(ecs->health[id].hp, 1000 - ecs->settings.burst_damage * power, 0.02);
			CHECK_LT(glm::length(ecs->velocity[id].v), BURST_FASTEST + 0.01f);
		}
		CHECK_GT(hurt, 200);
		CHECK(ecs->bursts.empty());
		ecs_free(ecs);
	}
}

TEST(burst_hurts_the_player)
{
	t_ecs *ecs = new_ecs(1);

	ecs_set_player(ecs, glm::vec2(0.5f));
	ecs_spawn_walker(ecs, glm::vec2(1.5f, 0.5f));		// half of the way
	ecs_spawn_walker(ecs, glm::vec2(9.5f, 0.5f));
	ecs->health[0].hp = ecs->health[1].hp = 0;
	ecs_tick(ecs);
	CHECK_EQ(ecs->burst_hits, BLOW_UNIT / 2u);
	ecs_tick(ecs);
	CHECK_EQ(ecs->burst_hits, BLOW_UNIT / 2u);
	ecs_free(ecs);
}

/* The dead of the last tick must not hurt who comes after a clear */
TEST(burst_forgotten_at_a_clear)
{
	t_ecs *ecs = new_ecs(1);

	ecs_spawn_walker(ecs, glm::vec2(0.5f));
	ecs->health[0].hp = 0;
	ecs_tick(ecs);
	CHECK_EQ((int)ecs->bursts.size(), 1);
	ecs_send_clear(ecs);
	ecs_send_walkers(ecs, 1, glm::vec2(1.0f, 0.5f), 0);
	for (int tick = 0; tick < 3; tick++)
		ecs_tick(ecs);
	CHECK_EQ(alive(ecs), 1);
	ecs_free(ecs);
}

/* The sliders of the game */
TEST(settings_change_in_the_middle)
{
	t_ecs			*ecs = new_ecs(1, 0);
	t_ecs_settings	settings = ecs->settings;
	const int		changes = ecs->chase_changes;

	settings.exploders = 30;
	settings.burn_time = 3;
	CHECK(ecs_send_settings(ecs, settings));
	ecs_tick(ecs);
	CHECK_EQ(ecs->settings.exploders, 30);
	CHECK_EQ(ecs->settings.burn_time, 3.0f);
	CHECK_EQ(ecs->chase_changes, changes);
	settings.chase = CHASE_LINE;
	ecs_send_settings(ecs, settings);
	ecs_tick(ecs);
	CHECK_EQ(ecs->chase_changes, changes + 1);
	ecs_free(ecs);
}
