/* The fire: a bomb starts it, it goes from one walker to the next one, and it kills */
#include "framework/test.hpp"

#include <classes/ECS/ECS.hpp>
#include <vector>

/* A line of walkers that touch each other but do not move */
static t_ecs	*line_of_walkers(int count, float space)
{
	const t_terrain	flat = {NULL, [](void *) { return 1u; },
		[](void *, int, int, t_tile_rows *solid) { *solid = t_tile_rows(); return true; },
		[](void *, int, int, const t_tile_rows *) {}};
	t_ecs			*ecs = ecs_create(flat);

	ecs->settings.walker_speed = glm::vec2(0);
	ecs->settings.walker_health = 1000;
	ecs->settings.burn_time = 1;
	ecs->settings.burn_spread = ECS_TICK_RATE;			// always
	ecs_set_player(ecs, glm::vec2(0, 50));
	for (int i = 0; i < count; i++)
		ecs_spawn_walker(ecs, glm::vec2(i * space, 0.5f));
	return ecs;
}

static int	burning(const t_ecs *ecs)
{
	int count = 0;

	ECS_EACH(ecs, id, COMP_CHASE)
		count += ecs->health[id].burn > 0;
	return count;
}

/* One neighbour per tick, never two: the order of the pairs must not matter */
TEST(fire_goes_from_one_to_the_next)
{
	t_ecs *ecs = line_of_walkers(10, 0.69f);

	ecs->health[0].burn = 20;
	for (int tick = 1; tick < 10; tick++)
	{
		ecs_tick(ecs);
		for (int id = 0; id < 10; id++)
			CHECK_EQ(ecs->health[id].burn > 0, id <= tick);
	}
	ecs_free(ecs);
}

TEST(fire_does_not_jump_and_goes_out)
{
	t_ecs *ecs = line_of_walkers(5, 1.0f);

	ecs->health[2].burn = burn_ticks(&ecs->settings);
	for (int tick = 0; tick < ECS_TICK_RATE - 1; tick++)
		ecs_tick(ecs);
	CHECK_EQ(burning(ecs), 1);
	ecs_tick(ecs);
	CHECK_EQ(burning(ecs), 0);
	CHECK_NEAR(ecs->health[2].hp, 1000 - ecs->settings.burn_damage, 0.01);
	CHECK(ecs->health[1].hp == 1000);
	ecs_free(ecs);
}

TEST(fire_kills_without_throwing_the_body)
{
	t_ecs *ecs = line_of_walkers(1, 1);

	ecs->health[0].hp = 0.1f;
	ecs->health[0].up = 5;						// an old wound
	ecs->health[0].burn = 100;
	for (int tick = 0; tick < 10; tick++)
		ecs_tick(ecs);
	CHECK_EQ(ecs->death_count, 1);
	CHECK(ecs->deaths[0].velocity.y == 0);
	CHECK(!(ecs->mask[0] & COMP_CHASE));
	ecs_free(ecs);
}

TEST(fire_is_started_by_a_bomb_only_when_asked)
{
	for (const float time : {0.0f, 1.0f})
	{
		t_ecs *ecs = line_of_walkers(3, 1.0f);

		ecs->settings.burn_time = time;
		ecs->settings.bomb_fuse = 0;
		ecs_spawn_bomb(ecs, glm::vec2(1, 0.5f));
		ecs_tick(ecs);
		CHECK_EQ(burning(ecs), time > 0 ? 3 : 0);
		ecs_free(ecs);
	}
}

/* The display knows who burns, and a hit is still seen on it */
TEST(fire_is_seen)
{
	t_ecs	*ecs = line_of_walkers(1, 1);
	float	blend;

	ecs->health[0].burn = 100;
	ecs->health[0].hurt_time = 0.12f;
	ecs_tick(ecs);
	CHECK(ecs_read_snapshot(ecs, &blend)->curr[0].flash == 1);
	for (int tick = 0; tick < 20; tick++)
	{
		ecs_tick(ecs);
		const float flash = ecs_read_snapshot(ecs, &blend)->curr[0].flash;
		CHECK(tick < 2 || (flash > 0.2f && flash < FLASH_FIRE));
	}
	ecs_free(ecs);
}

/* The same fire with any number of threads */
TEST(fire_is_the_same_with_more_threads)
{
	std::vector<int> burn[2];

	for (int i = 0; i < 2; i++)
	{
		t_ecs *ecs = line_of_walkers(0, 1);

		ecs->settings.threads = i ? 8 : 1;
		ecs->settings.burn_spread = 5;
		ecs_spawn_walkers(ecs, 3000, glm::vec2(0), 20);
		for (int id = 0; id < 3000; id += 100)
			ecs->health[id].burn = 20;
		for (int tick = 0; tick < 30; tick++)
			ecs_tick(ecs);
		for (int id = 0; id < 3000; id++)
			burn[i].push_back(ecs->health[id].burn);
		CHECK_GT(burning(ecs), 30);
		ecs_free(ecs);
	}
	CHECK(burn[0] == burn[1]);
}
