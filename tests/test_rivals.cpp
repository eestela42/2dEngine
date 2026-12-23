/* Two camps: they hurt each other when they meet. And the healers */
#include "framework/test.hpp"

#include <classes/ECS/ECS.hpp>

/* A line of walkers that stand still, all closer than the reach of their arms */
static t_ecs	*line_of_rivals(int count, int rivals)
{
	const t_terrain	flat = {NULL, [](void *) { return 1u; },
		[](void *, int, int, t_tile_rows *solid) { *solid = t_tile_rows(); return true; },
		[](void *, int, int, const t_tile_rows *) {}};
	t_ecs			*ecs = ecs_create(flat);

	ecs->settings.walker_speed = glm::vec2(0);
	ecs->settings.walker_health = 100;
	ecs->settings.rivals = rivals;
	ecs->settings.rival_damage = ECS_TICK_RATE;			// 1 per tick
	ecs_set_player(ecs, glm::vec2(0, 50));
	for (int i = 0; i < count; i++)
		ecs_spawn_walker(ecs, glm::vec2(i * 0.72f, 0.5f));
	return ecs;
}

TEST(rivals_are_the_asked_part)
{
	t_ecs_settings settings;

	for (int rivals : {0, 1, 30, 50, 100})
	{
		int count = 0;

		settings.rivals = rivals;
		for (uint32_t id = 0; id < 10000; id++)
			count += camp_of(&settings, id);
		CHECK_EQ(count, rivals * 100);
	}
}

/* Each enemy that it touches takes 1 per tick, a friend takes nothing */
TEST(rivals_hurt_each_other_only)
{
	t_ecs *ecs = line_of_rivals(40, 50);

	ecs_tick(ecs);
	int fights = 0;
	for (int id = 0; id < 40; id++)
	{
		int enemies = 0;

		for (int other : {id - 1, id + 1})
			enemies += other >= 0 && other < 40 && camp_of(&ecs->settings, id) != camp_of(&ecs->settings, other);
		CHECK_NEAR(ecs->health[id].hp, 100 - enemies, 0.001);
		CHECK_EQ(ecs->chase[id].attack > 0, enemies > 0);		// its arms move
		fights += enemies;
	}
	CHECK_GT(fights, 10);
	ecs_free(ecs);
}

TEST(rivals_one_camp_is_at_peace)
{
	for (int rivals : {0, 100})
	{
		t_ecs *ecs = line_of_rivals(20, rivals);

		for (int tick = 0; tick < 20; tick++)
			ecs_tick(ecs);
		for (int id = 0; id < 20; id++)
			CHECK(ecs->health[id].hp == 100 && ecs->chase[id].attack == 0);
		ecs_free(ecs);
	}
}

/* Until no enemy is next to another. The display knows the camp of the dead */
TEST(rivals_fight_to_the_death)
{
	t_ecs	*ecs = line_of_rivals(40, 50);
	int		camps[2] = {0, 0};

	for (int tick = 0; tick < 300; tick++)
	{
		const int before = ecs->death_count;

		ecs_tick(ecs);
		for (int i = before; i < ecs->death_count; i++)
			camps[ecs->deaths[i % ECS_MAX_DEATHS].clothes]++;
	}
	CHECK_GT(camps[0], 0);
	CHECK_GT(camps[1], 0);
	for (int id = 0; id + 1 < 40; id++)
		CHECK(!ecs_has(ecs, id, COMP_CHASE) || !ecs_has(ecs, id + 1, COMP_CHASE)
			|| camp_of(&ecs->settings, id) == camp_of(&ecs->settings, id + 1));
	ecs_free(ecs);
}

/* Each healer that it touches gives 1 per tick, of its camp only, and never to itself. Nobody gets more than its full life */
TEST(healers_give_life_to_their_camp)
{
	t_ecs *ecs = line_of_rivals(100, 50);

	ecs->settings.healers = 30;
	ecs->settings.heal_power = ECS_TICK_RATE;
	ecs->settings.rival_damage = 0;
	for (int id = 0; id < 100; id++)
		ecs->health[id].hp = 50;
	ecs->health[99].hp = 100;
	ecs_tick(ecs);
	int healed = 0;
	for (int id = 0; id < 99; id++)
	{
		int healers = 0;

		for (int other : {id - 1, id + 1})
			healers += other >= 0 && camp_of(&ecs->settings, id) == camp_of(&ecs->settings, other) && heals(&ecs->settings, other);
		CHECK_NEAR(ecs->health[id].hp, 50 + healers, 0.001);
		healed += healers;
	}
	CHECK_GT(healed, 10);
	for (int tick = 0; tick < 100; tick++)
		ecs_tick(ecs);
	for (int id = 0; id < 100; id++)
		CHECK(ecs->health[id].hp <= 100);
	ecs_free(ecs);
}

/* The dead stay dead, and a brute has more life to get back */
TEST(healers_and_the_limits)
{
	t_ecs *ecs = line_of_rivals(3, 0);

	ecs->settings.healers = 100;
	ecs->settings.heal_power = 100000;
	ecs->health[0].hp = 1;
	ecs->health[1].hp = -1;
	ecs->collider[2].radius = 0.45f;					// a brute, 5 times the health
	ecs_tick(ecs);
	CHECK(ecs->health[0].hp == 100);
	CHECK(!ecs_has(ecs, 1, COMP_CHASE));
	CHECK(ecs->health[2].hp == 500);
	ecs_free(ecs);
}
