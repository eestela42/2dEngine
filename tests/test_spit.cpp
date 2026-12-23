/* The walkers that spit: where it lands, what stops it, and what it does to the player */
#include "framework/test.hpp"

#include <classes/ECS/ECS.hpp>
#include <classes/Game/Simulation.hpp>

/* Flat, with one block at 5 0 when it is asked */
static t_ecs	*new_ecs(bool wall)
{
	static bool	walls[2] = {false, true};
	const t_terrain	land = {&walls[wall], [](void *) { return 1u; },
		[](void *ctx, int x, int y, t_tile_rows *solid)
		{
			*solid = t_tile_rows();
			if (*(bool *)ctx && x == 0 && y == 0)
				solid->row[5] = 1;
			return true;
		},
		[](void *, int, int, const t_tile_rows *) {}};
	t_ecs			*ecs = ecs_create(land);

	ecs->settings.walker_speed = glm::vec2(0);
	ecs->settings.spitters = 100;
	ecs->settings.spit_every = 1;
	ecs_set_player(ecs, glm::vec2(0.5f));
	return ecs;
}

static int	count_spits(const t_ecs *ecs)
{
	int count = 0;

	ECS_EACH(ecs, id, COMP_SPIT)
		count++;
	return count;
}

TEST(spit_hits_who_does_not_move)
{
	t_ecs *ecs = new_ecs(false);

	ecs_spawn_walker(ecs, glm::vec2(10.5f, 0.5f));
	for (int tick = 0; tick < 5 * ECS_TICK_RATE; tick++)
		ecs_tick(ecs);
	CHECK(ecs->spit_hits == 4);					// one per second, and the last one is still flying
	CHECK_EQ(count_spits(ecs), 1);
	ecs_free(ecs);
}

TEST(spit_misses_who_walks_away)
{
	t_ecs *ecs = new_ecs(false);

	ecs_spawn_walker(ecs, glm::vec2(10.5f, 0.5f));
	for (int tick = 0; tick < 5 * ECS_TICK_RATE; tick++)
	{
		ecs_set_player(ecs, glm::vec2(0.5f, 0.5f + 5 * sinf(tick * 0.05f)));
		ecs_tick(ecs);
	}
	CHECK(ecs->spit_hits < 2);
	ecs_free(ecs);
}

/* They do not see the player, then the player hides while it flies */
TEST(spit_does_not_go_through_a_wall)
{
	t_ecs *ecs = new_ecs(true);

	ecs_spawn_walker(ecs, glm::vec2(10.5f, 0.5f));
	for (int tick = 0; tick < 3 * ECS_TICK_RATE; tick++)
	{
		ecs_tick(ecs);
		CHECK_EQ(count_spits(ecs), 0);
	}
	ecs_spawn_spit(ecs, glm::vec2(10.5f, 0.5f), glm::vec2(-1, 0), 10);
	const int id = ecs->end - 1;
	for (int tick = 0; tick < 2 * ECS_TICK_RATE && ecs_has(ecs, id, COMP_SPIT); tick++)
	{
		ecs_tick(ecs);
		CHECK_GT(ecs->position[id].x, 5.99f);
	}
	CHECK_EQ(count_spits(ecs), 0);
	CHECK(ecs->spit_hits == 0);
	ecs_free(ecs);
}

TEST(spit_only_from_the_right_distance)
{
	for (const float distance : {1.5f, 15.0f, 21.0f})
	{
		t_ecs	*ecs = new_ecs(false);
		int		most = 0;

		ecs_spawn_walker(ecs, glm::vec2(0.5f + distance, 0.5f));
		for (int tick = 0; tick < 2 * ECS_TICK_RATE; tick++)
		{
			ecs_tick(ecs);
			most = std::max(most, count_spits(ecs));
		}
		CHECK_EQ(most > 0, distance == 15);
		ecs_free(ecs);
	}
}

/* The part that was asked, and never all in the same tick */
TEST(spit_from_a_part_of_the_walkers)
{
	t_ecs_settings settings;

	settings.spitters = 30;
	for (int tick = 0; tick < 100; tick++)
	{
		int now = 0;
		for (int id = 0; id < 60000; id++)
			now += spits_now(&settings, tick, id);
		CHECK_NEAR(now, 60000 * 0.3 / spit_period(&settings), 60);
	}
}

/* It starts at the mouth, and ends on the ground */
TEST(spit_goes_up_and_falls)
{
	float highest = 0;

	for (int i = 0; i <= 20; i++)
		highest = std::max(highest, spit_height(20 - i, 20));
	CHECK_NEAR(spit_height(20, 20), 1.3, 0.001);
	CHECK_NEAR(spit_height(0, 20), 0, 0.001);
	CHECK(highest > 1.8f && highest < 4);			// 4: all that a pose can say
}

TEST(spit_hurts_the_player)
{
	Params params;

	params.world.seed = 42;
	params.world.stone_percent = 0;
	params.entities_count = 0;
	params.entities_at = {glm::vec2(8, 0)};
	params.ecs.walker_speed = glm::vec2(0);
	params.ecs.spitters = 100;
	params.ecs.spit_every = 0.5f;
	Simulation sim(params);
	sim.waitForChunks();
	sim.frames(60 * 2);
	CHECK(sim.player().GetHealth() < 100);
	CHECK(sim.player().GetHealth() == 100 - 5 * (float)sim.ecs().spit_hits);
}

/*** Puddles ***/

static bool	is_puddle(const t_ecs *ecs, int id)
{
	return ecs_has(ecs, id, COMP_SPIT) && ecs->bullet[id].range < 0;
}

/* A spit of 5 blocks, and the player further. Returns its id, on the ground */
static int	make_puddle(t_ecs *ecs)
{
	ecs->settings.puddle_time = 2;
	ecs_set_player(ecs, glm::vec2(30.5f));
	ecs_spawn_spit(ecs, glm::vec2(10.5f, 0.5f), glm::vec2(-1, 0), 5);
	const int id = ecs->end - 1;
	for (int tick = 0; tick < 20 && !is_puddle(ecs, id); tick++)
		ecs_tick(ecs);
	return id;
}

TEST(puddle_none_by_default)
{
	t_ecs *ecs = new_ecs(false);

	ecs_set_player(ecs, glm::vec2(30.5f));
	ecs_spawn_spit(ecs, glm::vec2(10.5f, 0.5f), glm::vec2(-1, 0), 5);
	for (int tick = 0; tick < 20; tick++)
	{
		ecs_tick(ecs);
		CHECK(!is_puddle(ecs, ecs->end - 1));
	}
	CHECK_EQ(count_spits(ecs), 0);
	ecs_free(ecs);
}

TEST(puddle_where_it_lands_and_for_its_time)
{
	t_ecs		*ecs = new_ecs(false);
	const int	id = make_puddle(ecs);
	int			ticks = 0;

	REQUIRE(is_puddle(ecs, id));
	CHECK_NEAR(ecs->position[id].x, 5.5, 0.01);
	for (; is_puddle(ecs, id) && ticks < 1000; ticks++)
		ecs_tick(ecs);
	CHECK_EQ(ticks, 2 * ECS_TICK_RATE);
	CHECK_EQ(count_spits(ecs), 0);
	ecs_free(ecs);
}

/* Only inside, and two puddles hurt as one */
TEST(puddle_hurts_who_stands_in_it)
{
	t_ecs *ecs = new_ecs(false);

	make_puddle(ecs);
	make_puddle(ecs);
	CHECK(ecs->puddle_hits == 0);
	ecs_set_player(ecs, glm::vec2(5.5f, 1.4f));
	ecs_tick(ecs);
	CHECK(ecs->puddle_hits == 0);
	ecs_set_player(ecs, glm::vec2(5.5f, 1.2f));
	for (int tick = 0; tick < 5; tick++)
		ecs_tick(ecs);
	CHECK(ecs->puddle_hits == 5);
	ecs_free(ecs);
}

/* It already gave what it had */
TEST(puddle_not_from_a_spit_that_hits)
{
	t_ecs *ecs = new_ecs(false);

	ecs->settings.puddle_time = 2;
	ecs_spawn_spit(ecs, glm::vec2(5.5f, 0.5f), glm::vec2(-1, 0), 5);
	for (int tick = 0; tick < 20; tick++)
		ecs_tick(ecs);
	CHECK(ecs->spit_hits == 1);
	CHECK(ecs->puddle_hits == 0);
	CHECK_EQ(count_spits(ecs), 0);
	ecs_free(ecs);
}
