/*
How many enemies a bullet goes through: {from, to, percent} has to be what really happens.
*/
#include "framework/test.hpp"

#include <classes/ECS/Pierce.hpp>
#include <classes/Game/GunList.hpp>

/* the exact part of the bullets that goes through from..to enemies, in % */
static double	part_in_range(const t_pierce_odds *odds, int from, int to)
{
	double	arrives = 1, part = 0;

	for (int through = 0; through <= to; through++)
	{
		const double chance = pierce_chance(odds, through + 1);

		if (through >= from)
			part += arrives * (1 - chance);
		arrives *= chance;
	}
	return 100 * part;
}

TEST(pierce_percentage_is_the_one_asked)
{
	const t_pierce asked[] = {{5, 7, 50}, {5, 7, 75}, {1, 2, 75}, {13, 17, 75}, {0, 0, 80}, {0, 3, 60}, {1, 1, 90},
		{1, 20, 30}, {1, 50, 5}, {2, 40, 60}, {10, 10, 20}, {90, 100, 95}, {99, 100, 99.9f}, {7, 5, 50}, {5, 7, 100}, {0, 0, 100}};

	for (const t_pierce &pierce : asked)
	{
		const t_pierce_odds	odds = pierce_odds(&pierce);
		const int			from = std::min(pierce.from, pierce.to), to = std::max(pierce.from, pierce.to);
		const double		part = part_in_range(&odds, from, to);

		test_log("%.0f to %.0f, %.0f%%: got %.1f%%", pierce.from, pierce.to, pierce.percent, part);
		CHECK_NEAR(part, pierce.percent, 0.1);
		/* smaller at each enemy, until it stops */
		for (int hit = 1; hit < 2000; hit++)
		{
			const float chance = pierce_chance(&odds, hit), next = pierce_chance(&odds, hit + 1);
			REQUIRE(chance >= 0 && chance <= 1);
			REQUIRE(next <= chance + 1e-6f);
		}
		CHECK_LT(pierce_chance(&odds, 2000), 0.9);
	}
}

/* real bullets in the ECS, in a line of enemies longer than what they can go through */
TEST(pierce_real_bullets)
{
	const int shots = 1500;

	for (int gun = 0; gun < GUN_COUNT; gun++)
	{
		Simulation		sim(test_params("open_field.conf", "walkers.health = 1000000\nwalkers.speed = 0 0"));
		const t_pierce	pierce = g_guns[gun].info.pierce;
		t_ecs			*ecs = &sim.ecs();
		int				inside = 0, less = 0, most = 0;

		REQUIRE(sim.waitForChunks());
		for (int i = 0; i < 40; i++)
		{
			const int id = ecs_spawn(ecs, COMP_POSITION | COMP_COLLIDER | COMP_HEALTH, glm::vec2(2 + i * 0.3f, 10.5f));
			ecs->collider[id].radius = 0.35f;
			ecs->health[id].hp = 1e9f;
		}
		const t_shot shot = {glm::vec2(0.5f, 10.5f), glm::vec2(1, 0), 1, 0, 400, 40, 1, glm::vec3(0), pierce};
		for (int i = 0; i < shots; i++)
		{
			const int before = ecs->impact_count;

			ecs_spawn_bullets(ecs, &shot);
			for (int t = 0; t < 4; t++)
				ecs_tick(ecs);
			const int through = ecs->impact_count - before - 1;
			inside += through >= pierce.from && through <= pierce.to;
			less += through < pierce.from;
			most = std::max(most, through);
		}
		const float percent = 100.0f * inside / shots;
		test_log("%s: %.1f%% go through %.0f to %.0f, %.1f%% less, the best one %d", g_guns[gun].info.name, percent,
			pierce.from, pierce.to, 100.0f * less / shots, most);
		CHECK_NEAR(percent, pierce.percent, 5);
	}
}

/* 8 bullets at once on enemies that die in one hit: a dead one does not stop the others */
TEST(pierce_a_dead_enemy_stops_nothing)
{
	Simulation	sim(test_params("open_field.conf", "walkers.speed = 0 0"));
	t_ecs		*ecs = &sim.ecs();

	REQUIRE(sim.waitForChunks());
	for (int i = 0; i < 10; i++)
	{
		const int id = ecs_spawn(ecs, COMP_POSITION | COMP_COLLIDER | COMP_HEALTH, glm::vec2(2 + i, 10.5f));
		ecs->collider[id].radius = 0.35f;
		ecs->health[id].hp = 1;
	}
	const t_shot shot = {glm::vec2(0.5f, 10.5f), glm::vec2(1, 0), 8, 0, 400, 40, 1, glm::vec3(0), {0, 0, 100}};
	ecs_spawn_bullets(ecs, &shot);
	ecs_tick(ecs);
	CHECK_EQ(ecs->impact_count, 8);
	CHECK_EQ(ecs_count(ecs, COMP_HEALTH), 2);
}
