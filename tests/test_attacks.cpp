/* The walkers hit the player, and the player loses its health */
#include "framework/test.hpp"

#include <classes/ECS/ECS.hpp>
#include <classes/Game/Simulation.hpp>
#include <cmath>

static t_ecs	*new_ecs()
{
	const t_terrain	flat = {NULL, [](void *) { return 1u; },
		[](void *, int, int, t_tile_rows *solid) { *solid = t_tile_rows(); return true; },
		[](void *, int, int, const t_tile_rows *) {}};
	t_ecs			*ecs = ecs_create(flat);

	ecs->settings.walker_damage = 1;
	ecs->settings.walker_speed = glm::vec2(0);
	ecs_set_player(ecs, glm::vec2(0.5f));
	return ecs;
}

static float	raise_in_snapshot(t_ecs *ecs)
{
	float blend;

	return ecs_read_snapshot(ecs, &blend)->curr[0].raise;
}

TEST(attacks_one_blow_for_each_attack)
{
	t_ecs	*ecs = new_ecs();
	float	highest = 0;

	ecs_spawn_walker(ecs, glm::vec2(1.4f, 0.5f));
	for (int tick = 1; tick <= 3 * ATTACK_END; tick++)
	{
		ecs_tick(ecs);
		highest = std::max(highest, raise_in_snapshot(ecs));
		CHECK(ecs->blows == (uint32_t)((tick + ATTACK_END - ATTACK_BLOW) / ATTACK_END * BLOW_UNIT));
	}
	CHECK(highest == 1);
	ecs_free(ecs);
}

TEST(attacks_not_from_far_and_not_without_damage)
{
	t_ecs *far = new_ecs(), *kind = new_ecs();

	ecs_spawn_walker(far, glm::vec2(0.5f + PLAYER_RADIUS + WALKER_RADIUS + ATTACK_REACH + 0.05f, 0.5f));
	kind->settings.walker_damage = 0;
	ecs_spawn_walker(kind, glm::vec2(1.4f, 0.5f));
	for (int tick = 0; tick < 2 * ATTACK_END; tick++)
	{
		ecs_tick(far);
		ecs_tick(kind);
		CHECK(raise_in_snapshot(far) == 0 && raise_in_snapshot(kind) == 0);
	}
	CHECK(far->blows == 0 && kind->blows == 0);
	ecs_free(far);
	ecs_free(kind);
}

/* The arms go on, but there is nobody under them */
TEST(attacks_the_player_can_step_back)
{
	t_ecs *ecs = new_ecs();

	ecs_spawn_walker(ecs, glm::vec2(1.4f, 0.5f));
	for (int tick = 1; tick <= 2 * ATTACK_END; tick++)
	{
		if (tick == ATTACK_BLOW)
			ecs_set_player(ecs, glm::vec2(-5, 0.5f));
		ecs_tick(ecs);
	}
	CHECK(ecs->blows == 0);
	CHECK(raise_in_snapshot(ecs) == 0);
	ecs_free(ecs);
}

TEST(attacks_a_brute_hits_harder)
{
	t_ecs *ecs = new_ecs();

	ecs->settings.walker_brutes = 100;
	ecs_spawn_walker(ecs, glm::vec2(1.4f, 0.5f));
	for (int tick = 0; tick < ATTACK_BLOW; tick++)
		ecs_tick(ecs);
	CHECK_NEAR((float)ecs->blows / BLOW_UNIT, 0.45 * 0.45 / (0.35 * 0.35), 0.001);
	ecs_free(ecs);
}

static Params	attack_params(float damage)
{
	Params params;

	params.world.seed = 42;
	params.world.stone_percent = 0;
	params.entities_count = 0;
	params.entities_at = {glm::vec2(1.5f, 0)};
	params.ecs.walker_damage = damage;
	return params;
}

TEST(attacks_hurt_the_player_who_heals_later)
{
	Simulation sim(attack_params(10));

	sim.waitForChunks();
	sim.frames(60);
	const float hurt = sim.player().GetHealth();
	CHECK(hurt < 100 && hurt >= 80);
	sim.ecs().settings.walker_damage = 0;
	sim.frames(60 * 6);
	CHECK(sim.player().GetHealth() > hurt);
	CHECK(sim.player().GetDeaths() == 0);
}

TEST(attacks_kill_the_player_who_starts_again)
{
	Simulation sim(attack_params(60));

	sim.waitForChunks();
	for (int frame = 0; frame < 60 * 5 && sim.player().GetDeaths() == 0; frame++)
		sim.frame();
	CHECK(sim.player().GetDeaths() == 1);
	CHECK(sim.player().GetHealth() == 100);
}
