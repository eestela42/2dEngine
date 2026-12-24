/* The kinds of enemies: runners, brutes, and what their size changes */
#include "framework/test.hpp"

#include <classes/ECS/ECS.hpp>
#include <cmath>

static t_ecs	*new_ecs(int runners, int brutes)
{
	const t_terrain	flat = {NULL, [](void *) { return 1u; },
		[](void *, int, int, t_tile_rows *solid) { *solid = t_tile_rows(); return true; },
		[](void *, int, int, const t_tile_rows *) {}};
	t_ecs			*ecs = ecs_create(flat);

	ecs->settings.walker_runners = runners;
	ecs->settings.walker_brutes = brutes;
	ecs->settings.threads = 1;
	return ecs;
}

static int	count_kind(const t_ecs *ecs, int kind)
{
	int count = 0;

	ECS_EACH(ecs, id, COMP_CHASE)
		count += ecs->collider[id].radius == g_walker_kinds[kind].radius;
	return count;
}

TEST(kinds_only_walkers_by_default)
{
	t_ecs *ecs = new_ecs(t_ecs_settings().walker_runners, t_ecs_settings().walker_brutes);

	ecs_spawn_walkers(ecs, 1000, glm::vec2(0), 100);
	CHECK(count_kind(ecs, KIND_WALKER) == 1000);
	ecs_free(ecs);
}

TEST(kinds_have_their_share)
{
	t_ecs *ecs = new_ecs(25, 5);

	ecs_spawn_walkers(ecs, 10000, glm::vec2(0), 200);
	CHECK(std::abs(count_kind(ecs, KIND_RUNNER) - 2500) < 200);
	CHECK(std::abs(count_kind(ecs, KIND_BRUTE) - 500) < 100);
	CHECK(count_kind(ecs, KIND_RUNNER) + count_kind(ecs, KIND_BRUTE) + count_kind(ecs, KIND_WALKER) == 10000);
	ecs_free(ecs);
}

TEST(kinds_never_touch_further_than_the_grid_looks)
{
	for (const t_walker_kind &kind : g_walker_kinds)
		CHECK(kind.radius > 0 && kind.radius <= (&kind == &g_walker_kinds[KIND_GIANT] ? 0.95f : 0.45f));
}

/* Shots until it dies, each one with the health of a walker */
static int	shots_to_kill(int runners, int brutes)
{
	t_ecs	*ecs = new_ecs(runners, brutes);
	t_shot	shot = {};
	int		shots = 0;

	ecs->settings.walker_health = 100;
	ecs->settings.walker_speed = glm::vec2(0);
	ecs_spawn_walker(ecs, glm::vec2(5, 0));
	shot.dir = glm::vec2(1, 0);
	shot.bullets = 1;
	shot.speed = 200;
	shot.range = 40;
	shot.damage = 100;
	while (shots < 50 && ecs->death_count == 0)
	{
		shots++;
		ecs_send_shot(ecs, &shot);
		for (int i = 0; i < 10; i++)
			ecs_tick(ecs);
	}
	/* its body has its size */
	CHECK(std::fabs(ecs->deaths[0].scale - (brutes ? 0.45f : runners ? 0.28f : 0.35f) / WALKER_RADIUS) < 0.001f);
	ecs_free(ecs);
	return shots;
}

TEST(kinds_a_brute_is_hard_to_kill)
{
	CHECK(shots_to_kill(0, 0) == 1);
	CHECK(shots_to_kill(100, 0) == 1);
	CHECK(shots_to_kill(0, 100) == 5);
}

/* How far each of two walkers on the same line goes when they are inside each other */
static glm::vec2	pushes(int first_runners, int first_brutes, int then_runners, int then_brutes)
{
	t_ecs *ecs = new_ecs(first_runners, first_brutes);

	ecs->settings.walker_speed = glm::vec2(0);
	ecs_set_player(ecs, glm::vec2(100, 100));
	const int a = ecs_spawn_walker(ecs, glm::vec2(4.4f, 4.5f));
	ecs->settings.walker_runners = then_runners;
	ecs->settings.walker_brutes = then_brutes;
	const int b = ecs_spawn_walker(ecs, glm::vec2(4.6f, 4.5f));
	for (int i = 0; i < 3; i++)
		ecs_tick(ecs);
	const glm::vec2	moved(4.4f - ecs->position[a].x, ecs->position[b].x - 4.6f);
	const float		room = ecs->collider[a].radius + ecs->collider[b].radius;
	CHECK(ecs->position[b].x - ecs->position[a].x > room - 0.01f);
	ecs_free(ecs);
	return moved;
}

TEST(kinds_the_heavy_pushes_the_light)
{
	const glm::vec2 same = pushes(0, 0, 0, 0), heavy = pushes(0, 100, 100, 0);

	CHECK(std::fabs(same.x - same.y) < 0.001f);
	/* 0.45 and 0.28: 2.6 times heavier */
	CHECK(heavy.x > 0 && std::fabs(heavy.y / heavy.x - 2.58f) < 0.1f);
}
