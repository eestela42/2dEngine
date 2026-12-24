/* Who comes and who leaves: spawn, capacity, slots used again, clear, creation and end of the GPU crowd */
#include "gpu.hpp"

#include <chrono>
#include <algorithm>
#include <map>
#include <set>
#include <unistd.h>

#define FAR_PLAYER	glm::vec2(60.5f, 60.5f)

/* Walkers that stay where they are born */
static void	stand_still(t_ecs *ecs)
{
	ecs->settings.walker_speed = glm::vec2(0);
}

/*** Spawn ***/

/* the slot i is the walker i of the ECS, and the bombs stay in the ECS */
TEST(gpu_takes_the_walkers_of_the_ecs)
{
	t_scene scene;

	scene_make(&scene, glm::vec2(0), 100);
	scene.ecs->settings.walker_runners = 30;
	scene.ecs->settings.walker_brutes = 30;
	for (int i = 0; i < 200; i++)
	{
		if (i % 7 == 0)
			ecs_spawn_bomb(scene.ecs, glm::vec2(-80));
		ecs_spawn_walker(scene.ecs, glm::vec2(i % 20, i / 20) * 2.0f + 5.5f);
	}
	const std::vector<t_walker> before = cpu_walkers(scene.ecs);
	scene_start(&scene);
	const std::vector<t_walker> after = gpu_walkers(scene.crowd);

	REQUIRE(after.size() == before.size());
	for (size_t i = 0; i < before.size(); i++)
	{
		CHECK_EQ(after[i].slot, (int)i);
		CHECK_EQ(after[i].pos, before[i].pos);
		CHECK_NEAR(after[i].hp, before[i].hp, 0.001);
		CHECK_EQ(after[i].speed, before[i].speed);
		CHECK_EQ(after[i].radius, before[i].radius);
	}
	CHECK_EQ(ecs_count(scene.ecs, COMP_CHASE), 0);
	CHECK_EQ(ecs_count(scene.ecs, COMP_BOMB), 29);
	CHECK_EQ(gpu_crowd_alive(scene.crowd), 200);
}

/* 40 orders in one tick: only 16 are done in each tick, the others wait. Everybody in its own disc, nobody lost */
TEST(gpu_spawn_more_batches_than_a_tick_takes)
{
	t_scene				scene;
	std::map<int, int>	found;

	scene_make(&scene, glm::vec2(0), 200);
	stand_still(scene.ecs);
	scene_start(&scene, {2000, 12, {}});
	for (int i = 0; i < 40; i++)
		REQUIRE(ecs_send_walkers(scene.ecs, 1 + i, glm::vec2(i % 8, i / 8) * 40.0f - 140.0f, 15));
	for (int tick = 0; tick < 4; tick++)
		tick_at(scene.ecs, glm::vec2(0));
	const std::vector<t_walker> walkers = gpu_walkers(scene.crowd);
	int outside = 0;
	for (const t_walker &walker : walkers)
	{
		const glm::ivec2	disc = glm::ivec2(glm::round((walker.pos + 140.0f) / 40.0f));
		const float			dist = glm::distance(walker.pos, glm::vec2(disc) * 40.0f - 140.0f);

		found[disc.y * 8 + disc.x]++;
		outside += dist > 15.5f || dist < 15 * std::sqrt(0.1f) - 0.5f;		// no walker in the middle, as the ECS
	}
	CHECK_EQ(outside, 0);
	CHECK_EQ(walkers.size(), 40u * 41 / 2);
	CHECK_EQ(gpu_crowd_alive(scene.crowd), 40 * 41 / 2);
	for (int i = 0; i < 40; i++)
		CHECK_EQ(found[i], 1 + i);
}

TEST(gpu_spawn_nobody)
{
	t_scene scene;

	scene_make(&scene, glm::vec2(0), 50);
	scene_start(&scene);
	ecs_send_walkers(scene.ecs, 0, glm::vec2(0), 5);
	ecs_send_walkers(scene.ecs, -5, glm::vec2(0), 5);
	ecs_send_walkers(scene.ecs, 3, glm::vec2(10), 0);
	for (int tick = 0; tick < 3; tick++)
		tick_at(scene.ecs, glm::vec2(0));
	CHECK_EQ(gpu_count(scene.crowd), 3);
	CHECK_EQ(gpu_crowd_alive(scene.crowd), 3);
}

/* who finds no room is lost, and nobody else */
TEST(gpu_spawn_until_it_is_full)
{
	t_scene scene;

	scene_make(&scene, glm::vec2(0), 100);
	stand_still(scene.ecs);
	scene_start(&scene, {100, 8, {}});
	for (int i = 0; i < 5; i++)
		ecs_send_walkers(scene.ecs, 30, glm::vec2(-60 + i * 30, 0), 8);
	tick_at(scene.ecs, FAR_PLAYER);
	CHECK_EQ(gpu_count(scene.crowd), 100);
	CHECK_EQ(gpu_crowd_alive(scene.crowd), 100);
	/* full: these ones are lost, they do not take the place of somebody */
	std::vector<t_walker> before = gpu_walkers(scene.crowd);
	ecs_send_walkers(scene.ecs, 50, glm::vec2(0, 60), 8);
	tick_at(scene.ecs, FAR_PLAYER);
	std::vector<t_walker> after = gpu_walkers(scene.crowd);
	REQUIRE(after.size() == 100);
	for (int i = 0; i < 100; i++)
		CHECK_EQ(after[i].birth, before[i].birth);
}

/*
Hundreds of ticks where some die and some come, in 300 slots: each one is used many times.
Everybody is counted at each tick: the orders are the only ones to give walkers, the bombs the only ones to take them.
*/
static void	check_slots(int delay)
{
	t_scene					scene;
	t_scene_settings		settings;
	t_dice					dices(7);
	std::vector<int>		dead(1, 0);				// since the start, after each tick
	std::set<uint32_t>		births;
	int						sent = 0, wrong_count = 0, wrong_alive = 0, wrong_deaths = 0, twice = 0, wrong_place = 0;

	settings.capacity = 300;
	settings.crowd.delay = delay;
	scene_make(&scene, glm::vec2(0), 100);
	scene.ecs->settings.bomb_fuse = 0;
	scene.ecs->settings.bomb_damage = 1000;
	scene.ecs->settings.bomb_blast = {12, 0, 1};
	scene_start(&scene, settings);
	for (int tick = 1; tick <= 400; tick++)
	{
		const int room = 300 - gpu_crowd_alive(scene.crowd);		// as the engine promises: these ones find a slot
		const int count = std::min(room, (int)dice(&dices, 0, 60));

		if (count > 0)
		{
			ecs_send_walkers(scene.ecs, count / 2, glm::vec2(-30, 0), 20);
			ecs_send_walkers(scene.ecs, count - count / 2, glm::vec2(30, 0), 20);
		}
		sent += count > 0 ? count : 0;
		if (tick % 3 == 0)
			ecs_send_bomb(scene.ecs, glm::vec2(dice(&dices, -40, 40), dice(&dices, -10, 10)));
		tick_at(scene.ecs, glm::vec2(0));

		const std::vector<t_walker>	walkers = gpu_walkers(scene.crowd);
		const uint32_t				given = gpu_crowd_read<t_gpu_events>(scene.crowd, BUF_EVENTS, 1)[0].death_count;
		std::set<uint32_t>			now;
		for (const t_walker &walker : walkers)
			now.insert(walker.birth);
		births.insert(now.begin(), now.end());
		dead.push_back(sent - (int)walkers.size());
		twice += now.size() != walkers.size();
		wrong_count += (int)given != dead.back();
		wrong_alive += gpu_crowd_alive(scene.crowd) != sent - dead[std::max(0, tick - delay)];
		wrong_deaths += snapshot_of(scene.ecs)->death_count != dead[std::max(0, tick - delay)];
		wrong_place += count_wrong_places(walkers, &scene.land);
	}
	test_log("delay %d: %d came, %d died, %zu seen", delay, sent, dead.back(), births.size());
	CHECK_GT(sent, 2000);
	CHECK_EQ(wrong_count, 0);
	CHECK_EQ(wrong_alive, 0);
	CHECK_EQ(wrong_deaths, 0);
	CHECK_EQ(twice, 0);
	CHECK_EQ(wrong_place, 0);
}

TEST(gpu_slots_used_again_delay_1)
{
	check_slots(1);
}

TEST(gpu_slots_used_again_delay_2)
{
	check_slots(2);
}

TEST(gpu_slots_used_again_delay_3)
{
	check_slots(3);
}

/* out of the window, then in a chunk that is not loaded: they wait where they are, and walk when the ground is there */
TEST(gpu_spawn_where_nothing_is_known)
{
	t_scene			scene;
	const glm::vec2	place(1000.5f, -500.5f), missing(40, 40);

	scene_make(&scene, glm::vec2(0), 100);
	land_unload(&scene.land, 2, 2);
	scene_start(&scene, {1000, 4, {}});
	ecs_send_walkers(scene.ecs, 50, place, 10);
	ecs_send_walkers(scene.ecs, 20, missing, 5);
	tick_at(scene.ecs, glm::vec2(0));
	const std::vector<t_walker> before = gpu_walkers(scene.crowd);
	for (int tick = 0; tick < 20; tick++)
		tick_at(scene.ecs, glm::vec2(0));
	const std::vector<t_walker> after = gpu_walkers(scene.crowd);
	REQUIRE(before.size() == 70 && after.size() == 70);
	for (int i = 0; i < 70; i++)
		CHECK_EQ(after[i].pos, before[i].pos);
	CHECK_EQ(gpu_crowd_alive(scene.crowd), 70);
	/* it is loaded, and the player comes */
	scene.land.missing.assign(scene.land.missing.size(), 0);
	scene.land.version++;
	for (int tick = 0; tick < 200; tick++)
		tick_at(scene.ecs, glm::vec2(0));
	for (const t_walker &walker : gpu_walkers(scene.crowd))
		CHECK((glm::length(walker.pos) < 45) == (walker.slot >= 50));
	for (int tick = 0; tick < 200; tick++)
		tick_at(scene.ecs, place);
	for (const t_walker &walker : gpu_walkers(scene.crowd))
		CHECK((glm::distance(walker.pos, place) < 5) == (walker.slot < 50));
}

/* a place full of stones: they go to the nearest hole */
TEST(gpu_spawn_in_the_stones)
{
	t_scene scene;

	scene_make(&scene, glm::vec2(0), 100);
	for (int x = -30; x < 30; x++)
		for (int y = -30; y < 30; y++)
			land_set(&scene.land, x, y, x % 5 != 0 && y % 5 != 0);
	stand_still(scene.ecs);
	scene_start(&scene);
	ecs_send_walkers(scene.ecs, 500, glm::vec2(0), 25);
	for (int tick = 0; tick < 5; tick++)
	{
		tick_at(scene.ecs, FAR_PLAYER);
		CHECK_EQ(count_wrong_places(gpu_walkers(scene.crowd), &scene.land), 0);
	}
	CHECK_EQ(gpu_count(scene.crowd), 500);
}

/*** Clear ***/

static t_shot	slow_bullets(int count)
{
	t_shot shot = make_shot(glm::vec2(-40), glm::vec2(0, -1), 1);

	shot.bullets = count;
	shot.speed = 1;
	return shot;
}

static void	check_clear(int delay)
{
	t_scene				scene;
	t_scene_settings	settings;
	const t_shot		shot = slow_bullets(20);

	settings.capacity = 500;
	settings.crowd.delay = delay;
	scene_make(&scene, glm::vec2(0), 100);
	scene_start(&scene, settings);
	for (int round = 1; round <= 5; round++)
	{
		ecs_send_walkers(scene.ecs, 500, glm::vec2(0), 40);
		ecs_send_shot(scene.ecs, &shot);
		tick_at(scene.ecs, glm::vec2(0));
		CHECK_EQ(gpu_count(scene.crowd), 500);
		CHECK_EQ(gpu_bullets(scene.crowd), 20);
		/* these ones are sent before the clear: they leave too. More than 16 orders, so some would have waited */
		for (int i = 0; i < 30; i++)
			ecs_send_walkers(scene.ecs, 5, glm::vec2(0), 40);
		ecs_send_shot(scene.ecs, &shot);
		ecs_send_bomb(scene.ecs, glm::vec2(0));
		ecs_send_clear(scene.ecs);
		for (int tick = 1; tick <= delay + 1; tick++)
		{
			tick_at(scene.ecs, glm::vec2(0));
			CHECK_EQ(gpu_count(scene.crowd), 0);
			CHECK_EQ(gpu_bullets(scene.crowd), 0);
			CHECK_EQ(gpu_crowd_alive(scene.crowd), 0);		// at once: a clear does not wait for the events
		}
		CHECK_EQ(ecs_count(scene.ecs, COMP_BOMB), 0);
	}
	const t_snapshot *snapshot = snapshot_of(scene.ecs);
	CHECK_EQ(snapshot->death_count, 0);
	CHECK_EQ(snapshot->impact_count, 0);
	CHECK_EQ(snapshot->explosion_count, 0);
	for (const t_gpu_pose &pose : gpu_crowd_read<t_gpu_pose>(scene.crowd, BUF_POSE, 500 + GPU_CROWD_MAX_BULLETS))
		CHECK(pose.looks == 0);				// nobody is drawn
}

TEST(gpu_clear_delay_1)
{
	check_clear(1);
}

TEST(gpu_clear_delay_2)
{
	check_clear(2);
}

TEST(gpu_clear_delay_3)
{
	check_clear(3);
}

/* The ones who were dying in the tick of the clear are not deaths either */
TEST(gpu_clear_in_the_tick_of_a_bomb)
{
	t_scene scene;

	scene_make(&scene, glm::vec2(0), 100);
	scene.ecs->settings.bomb_fuse = 2.5f * ECS_DT;
	scene_start(&scene);
	ecs_send_walkers(scene.ecs, 300, glm::vec2(0), 10);
	ecs_send_bomb(scene.ecs, glm::vec2(0));
	for (int tick = 0; tick < 2; tick++)
		tick_at(scene.ecs, glm::vec2(0));
	ecs_send_clear(scene.ecs);
	for (int tick = 0; tick < 3; tick++)
		tick_at(scene.ecs, glm::vec2(0));
	CHECK_EQ(gpu_count(scene.crowd), 0);
	CHECK_EQ(snapshot_of(scene.ecs)->death_count, 0);
	CHECK_EQ(snapshot_of(scene.ecs)->explosion_count, 0);
}

/* The same orders on the CPU: what comes after the clear stays */
static void	orders_after_a_clear(t_ecs *ecs)
{
	const t_shot shot = slow_bullets(20);

	stand_still(ecs);
	ecs_send_walkers(ecs, 100, glm::vec2(0), 20);
	tick_at(ecs, FAR_PLAYER);
	ecs_send_clear(ecs);
	ecs_send_walkers(ecs, 50, glm::vec2(0), 20);
	ecs_send_shot(ecs, &shot);
	tick_at(ecs, FAR_PLAYER);
}

TEST(gpu_clear_then_spawn_in_the_same_tick)
{
	t_scene cpu, gpu;

	scene_make(&cpu, glm::vec2(0), 100);
	orders_after_a_clear(cpu.ecs);
	scene_make(&gpu, glm::vec2(0), 100);
	scene_start(&gpu);
	orders_after_a_clear(gpu.ecs);
	REQUIRE(ecs_count(cpu.ecs, COMP_CHASE) == 50);
	CHECK_EQ(gpu_count(gpu.crowd), 50);
}

TEST(gpu_clear_then_shoot_in_the_same_tick)
{
	t_scene cpu, gpu;

	scene_make(&cpu, glm::vec2(0), 100);
	orders_after_a_clear(cpu.ecs);
	scene_make(&gpu, glm::vec2(0), 100);
	scene_start(&gpu);
	orders_after_a_clear(gpu.ecs);
	REQUIRE(ecs_count(cpu.ecs, COMP_BULLET) == 20);
	CHECK_EQ(gpu_bullets(gpu.crowd), 20);
}

/* In the next tick everything works, if there is room for the old ones and the new ones: the CPU does not know yet */
TEST(gpu_clear_then_spawn_in_the_next_tick)
{
	for (int delay = 1; delay <= 3; delay++)
	{
		t_scene				scene;
		t_scene_settings	settings;

		settings.crowd.delay = delay;
		scene_make(&scene, glm::vec2(0), 100);
		scene_start(&scene, settings);
		ecs_send_walkers(scene.ecs, 500, glm::vec2(0), 40);
		tick_at(scene.ecs, glm::vec2(0));
		ecs_send_clear(scene.ecs);
		tick_at(scene.ecs, glm::vec2(0));
		ecs_send_walkers(scene.ecs, 500, glm::vec2(0), 40);
		tick_at(scene.ecs, glm::vec2(0));
		CHECK_EQ(gpu_count(scene.crowd), 500);
	}
}

TEST(gpu_clear_then_fill_again)
{
	t_scene				scene;
	t_scene_settings	settings;

	settings.capacity = 500;
	settings.crowd.delay = 3;
	scene_make(&scene, glm::vec2(0), 100);
	scene_start(&scene, settings);
	ecs_send_walkers(scene.ecs, 500, glm::vec2(0), 40);
	tick_at(scene.ecs, glm::vec2(0));
	ecs_send_clear(scene.ecs);
	tick_at(scene.ecs, glm::vec2(0));
	ecs_send_walkers(scene.ecs, 500, glm::vec2(0), 40);
	for (int tick = 0; tick < 5; tick++)
		tick_at(scene.ecs, glm::vec2(0));
	CHECK_EQ(gpu_count(scene.crowd), 500);
}

/* 40 bombs at once: only 8 for each tick, so 32 are still waiting when everybody leaves */
TEST(gpu_clear_forgets_the_bombs_that_wait)
{
	t_scene scene;

	scene_make(&scene, glm::vec2(0), 100);
	stand_still(scene.ecs);
	scene.ecs->settings.bomb_fuse = 0;
	scene_start(&scene);
	for (int i = 0; i < 40; i++)
		ecs_send_bomb(scene.ecs, glm::vec2(0));
	tick_at(scene.ecs, FAR_PLAYER);
	ecs_send_clear(scene.ecs);
	tick_at(scene.ecs, FAR_PLAYER);
	ecs_send_walkers(scene.ecs, 100, glm::vec2(0), 3);
	for (int tick = 0; tick < 8; tick++)
		tick_at(scene.ecs, FAR_PLAYER);
	CHECK_EQ(gpu_count(scene.crowd), 100);
}

/*** The life of the crowd itself ***/

/* Its shaders are not found: it is the only way to refuse on a good card */
TEST(gpu_refused_the_ecs_goes_on)
{
	t_scene	refused, twin;
	char	here[4096];
	bool	same = true;

	for (t_scene *scene : {&refused, &twin})
	{
		scene_make(scene, glm::vec2(0), 60);
		land_stones(&scene->land, 5, glm::vec2(0), 3);
		ecs_spawn_walkers(scene->ecs, 500, glm::vec2(0), 30);
	}
	REQUIRE(getcwd(here, sizeof(here)) != NULL);
	REQUIRE(chdir("/") == 0);
	refused.crowd = gpu_crowd_create(refused.ecs, 1000, 8, t_gpu_crowd_settings());
	REQUIRE(chdir(here) == 0);
	CHECK(refused.crowd == NULL);
	CHECK(refused.ecs->driver == NULL);
	CHECK_EQ(ecs_count(refused.ecs, COMP_CHASE), 500);
	for (int tick = 0; tick < 60; tick++)
		for (t_scene *scene : {&refused, &twin})
		{
			const t_shot shot = make_shot(glm::vec2(0), glm::vec2(std::cos(tick), std::sin(tick)), 10);
			ecs_send_shot(scene->ecs, &shot);
			if (tick % 20 == 0)
				ecs_send_bomb(scene->ecs, glm::vec2(5));
			tick_at(scene->ecs, glm::vec2(0));
		}
	const std::vector<t_walker> a = cpu_walkers(refused.ecs), b = cpu_walkers(twin.ecs);
	REQUIRE(a.size() == b.size());
	for (size_t i = 0; i < a.size(); i++)
		same = same && a[i].pos == b[i].pos && a[i].hp == b[i].hp;
	CHECK(same);
	CHECK_EQ(refused.ecs->death_count, twin.ecs->death_count);
	CHECK_GT(twin.ecs->death_count, 20);
}

/* Freed in the middle of a war, then again on the GPU */
TEST(gpu_freed_the_ecs_goes_on)
{
	t_scene scene;

	scene_make(&scene, glm::vec2(0), 60);
	scene.ecs->settings.bomb_fuse = 0;
	for (int round = 0; round < 3; round++)
	{
		const t_shot shot = make_shot(glm::vec2(0), glm::vec2(1, 0.2f), 10);

		scene_start(&scene);
		ecs_send_walkers(scene.ecs, 200, glm::vec2(0), 20);
		ecs_send_shot(scene.ecs, &shot);
		for (int tick = 0; tick < 10; tick++)
			tick_at(scene.ecs, glm::vec2(0));
		CHECK_GT(gpu_count(scene.crowd), 150);
		gpu_crowd_free(scene.crowd, scene.ecs);
		scene.crowd = NULL;
		CHECK(scene.ecs->driver == NULL);

		const int	dead = scene.ecs->death_count;
		const int	before = ecs_count(scene.ecs, COMP_CHASE);
		ecs_send_walkers(scene.ecs, 100, glm::vec2(20, 0), 3);
		tick_at(scene.ecs, glm::vec2(0));
		CHECK_EQ(ecs_count(scene.ecs, COMP_CHASE), before + 100);
		ecs_send_bomb(scene.ecs, glm::vec2(20, 0));
		for (int tick = 0; tick < 10; tick++)
			tick_at(scene.ecs, glm::vec2(0));
		CHECK_GT(scene.ecs->death_count, dead + 50);
		CHECK_EQ(ecs_count(scene.ecs, COMP_CHASE), before + 100 - (scene.ecs->death_count - dead));
		ecs_send_clear(scene.ecs);
		tick_at(scene.ecs, glm::vec2(0));
	}
}

/* More walkers in the ECS than slots: the first ones are kept, and it still works */
TEST(gpu_less_slots_than_walkers)
{
	t_scene scene;

	scene_make(&scene, glm::vec2(0), 60);
	ecs_spawn_walkers(scene.ecs, 150, glm::vec2(0), 20);
	scene_start(&scene, {100, 8, {}});
	for (int tick = 0; tick < 5; tick++)
	{
		ecs_send_walkers(scene.ecs, 10, glm::vec2(0), 20);
		tick_at(scene.ecs, glm::vec2(0));
	}
	CHECK_EQ(gpu_count(scene.crowd), 100);
	CHECK_EQ(gpu_crowd_alive(scene.crowd), 100);
}

/* The first pose is where they were in the ECS, else the first images show them coming from 0 0 */
TEST(gpu_first_poses)
{
	t_scene scene;

	scene_make(&scene, glm::vec2(0), 60);
	ecs_spawn_walkers(scene.ecs, 100, glm::vec2(20), 10);
	scene_start(&scene);
	tick_at(scene.ecs, glm::vec2(0));
	const auto	last = gpu_crowd_read<t_gpu_pose>(scene.crowd, BUF_POSE_LAST, 100);
	const auto	now = gpu_crowd_read<t_gpu_pose>(scene.crowd, BUF_POSE, 100);
	int			wrong = 0;
	for (int i = 0; i < 100; i++)
		wrong += glm::distance(last[i].pos, now[i].pos) > 1;
	CHECK_EQ(wrong, 0);
}

/* ecs_set_driver takes them out of the ECS: "the driver must have copied them" (ECS.hpp) */
TEST(gpu_takes_the_bullets_of_the_ecs)
{
	t_scene			scene;
	const t_shot	shot = slow_bullets(20);

	scene_make(&scene, glm::vec2(0), 60);
	ecs_send_shot(scene.ecs, &shot);
	tick_at(scene.ecs, glm::vec2(0));
	REQUIRE(ecs_count(scene.ecs, COMP_BULLET) == 20);
	scene_start(&scene);
	tick_at(scene.ecs, glm::vec2(0));
	CHECK_EQ(ecs_count(scene.ecs, COMP_BULLET) + gpu_bullets(scene.crowd), 20);
}

/* Their pass is skipped when nobody shoots: what was drawn last must be gone from both buffers of poses */
TEST(gpu_bullets_leave_nothing_behind)
{
	for (const bool cleared : {false, true})
	{
		t_scene	scene;
		t_shot	shot = slow_bullets(20);

		scene_make(&scene, glm::vec2(0), 60);
		scene_start(&scene);
		for (int round = 0; round < 2; round++)
		{
			ecs_send_shot(scene.ecs, &shot);
			tick_at(scene.ecs, glm::vec2(0));
			REQUIRE(gpu_bullets(scene.crowd) == 20);
			if (cleared)
				ecs_send_clear(scene.ecs);
			const int life = cleared ? 0 : (int)(shot.range / (shot.speed * ECS_DT));
			for (int tick = 0; tick < life + 6; tick++)
				tick_at(scene.ecs, glm::vec2(0));
			CHECK_EQ(gpu_bullets(scene.crowd), 0);
			for (const int buffer : {BUF_POSE, BUF_POSE_LAST})
			{
				const auto	poses = gpu_crowd_read<t_gpu_pose>(scene.crowd, buffer, scene.crowd->tick.capacity + GPU_CROWD_MAX_BULLETS);
				int			left = 0;
				for (int i = scene.crowd->tick.capacity; i < (int)poses.size(); i++)
					left += poses[i].looks != 0;
				CHECK_EQ(left, 0);
			}
		}
	}
}

/*** The bodies ***/

typedef struct s_body
{
	glm::vec2	pos;
	float		height;
	float		lean;			// -1: on its back, 0: it stands, 1: on its face
	float		scale;
}	t_body;

/* Read from the poses, as the display does */
static std::vector<t_body>	gpu_bodies(const t_gpu_crowd *crowd, int buffer = BUF_POSE)
{
	const int						first = crowd->tick.first_body;
	const std::vector<t_gpu_pose>	poses = gpu_crowd_read<t_gpu_pose>(crowd, buffer, first + crowd->tick.max_bodies);
	std::vector<t_body>				bodies;

	for (size_t i = first; i < poses.size(); i++)
	{
		const glm::vec4 looks = glm::unpackUnorm4x8(poses[i].looks);

		if (looks.z > 0)
			bodies.push_back({poses[i].pos, looks.y * 4 - 1, looks.w * 3 - 2, looks.z * 4});
	}
	return bodies;
}

/* A bomb on 400 walkers, far from the player: nobody has a ragdoll, everybody has a body */
TEST(gpu_bodies_stay_then_go)
{
	t_scene				scene;
	t_scene_settings	settings;
	int					told = 0;

	settings.crowd.bodies = 1000;
	scene_make(&scene, glm::vec2(0), 60);
	land_stones(&scene.land, 3, glm::vec2(0), 3);
	scene.ecs->settings.bodies_time = 3;
	scene.ecs->settings.bomb_fuse = 0;
	scene.ecs->settings.bomb_blast = {12, 0, 1};
	scene.ecs->settings.bomb_damage = 1000;
	scene_start(&scene, settings);
	ecs_send_walkers(scene.ecs, 400, glm::vec2(0), 5);
	tick_at(scene.ecs, glm::vec2(50));
	CHECK_EQ((int)gpu_bodies(scene.crowd).size(), 0);
	ecs_send_bomb(scene.ecs, glm::vec2(0));
	tick_at(scene.ecs, glm::vec2(50));
	CHECK_EQ((int)gpu_bodies(scene.crowd).size(), 400);
	for (const t_body &body : gpu_bodies(scene.crowd, BUF_POSE_LAST))		// it was standing where it was seen
		CHECK(std::abs(body.lean) < 0.01f && std::abs(body.height) < 0.01f);
	float highest = 0;
	for (int tick = 0; tick < 30; tick++)
	{
		tick_at(scene.ecs, glm::vec2(50));
		for (const t_body &body : gpu_bodies(scene.crowd))
			highest = std::max(highest, body.height);
	}
	const t_snapshot *snapshot = snapshot_of(scene.ecs);
	CHECK_EQ(snapshot->death_count, 400);
	for (int i = 0; i < 400; i++)
		told += snapshot->deaths[i].has_body;
	CHECK_EQ(told, 400);
	CHECK_GT(highest, 0.5f);
	const std::vector<t_body> lying = gpu_bodies(scene.crowd);
	int faces = 0;
	CHECK_EQ((int)lying.size(), 400);
	for (const t_body &body : lying)
	{
		CHECK_GT(std::abs(body.lean), 0.99f);
		CHECK_NEAR(body.height, 0, 0.01);
		CHECK_EQ((int)tiles_under_box(&scene.ecs->tiles, body.pos, 0.2f), 0);
		faces += body.lean > 0;
	}
	CHECK(faces > 20 && faces < 380);
	/* they do not move any more, then they are gone */
	const std::vector<t_body> before = gpu_bodies(scene.crowd);
	tick_at(scene.ecs, glm::vec2(50));
	const std::vector<t_body> after = gpu_bodies(scene.crowd);
	REQUIRE(after.size() == before.size());
	for (size_t i = 0; i < after.size(); i++)
		CHECK_NEAR(glm::distance(after[i].pos, before[i].pos), 0, 0.01);
	for (int tick = 0; tick < 32; tick++)
		tick_at(scene.ecs, glm::vec2(50));
	CHECK_EQ((int)gpu_bodies(scene.crowd, BUF_POSE).size(), 0);
	CHECK_EQ((int)gpu_bodies(scene.crowd, BUF_POSE_LAST).size(), 0);
}

/* Close to the player they are ragdolls. More dead than places: the oldest bodies go */
TEST(gpu_bodies_near_and_too_many)
{
	t_scene				scene;
	t_scene_settings	settings;

	settings.crowd.bodies = 100;
	scene_make(&scene, glm::vec2(0), 60);
	scene.ecs->settings.bodies_time = 100;
	scene.ecs->settings.bomb_fuse = 0;
	scene.ecs->settings.bomb_blast = {12, 0, 1};
	scene.ecs->settings.bomb_damage = 1000;
	scene_start(&scene, settings);
	for (const glm::vec2 player : {glm::vec2(3), glm::vec2(50), glm::vec2(50)})
	{
		ecs_send_walkers(scene.ecs, 80, glm::vec2(0), 5);
		tick_at(scene.ecs, player);
		ecs_send_bomb(scene.ecs, glm::vec2(0));
		for (int tick = 0; tick < 3; tick++)
			tick_at(scene.ecs, player);
		CHECK_EQ((int)gpu_bodies(scene.crowd).size(), std::min(100, 80 * (int)(scene.crowd->events.body_count / 80)));
		CHECK_EQ((int)scene.crowd->events.body_count, scene.ecs->death_count - 80);
	}
}

/*** They climb out of the ground ***/

static std::vector<int>	gpu_raises(const t_scene *scene, int count)
{
	std::vector<int> raises;

	for (const t_gpu_pose &pose : gpu_crowd_read<t_gpu_pose>(scene->crowd, BUF_POSE, count))
		raises.push_back(pose.looks >> 24);
	return raises;
}

/* The walkers of the ECS go on with their climb on the card, and hit the player in the same tick after it */
TEST(gpu_rise_as_the_cpu)
{
	t_scene	cpu, gpu;
	int		wrong = 0;

	for (t_scene *scene : {&cpu, &gpu})
	{
		scene_make(scene, glm::vec2(0), 60);
		scene->ecs->settings.walker_speed = glm::vec2(0);
		scene->ecs->settings.walker_damage = 1;
		scene->ecs->settings.rise_time = 1;
		for (int i = 0; i < 100; i++)
			ecs_spawn_walker(scene->ecs, glm::vec2(i / 10, i % 10) * 1.5f);
	}
	scene_start(&gpu);
	uint32_t blows = 0;
	for (int tick = 0; tick < 70; tick++)
	{
		tick_at(cpu.ecs, glm::vec2(5.25f, 4.5f));
		tick_at(gpu.ecs, glm::vec2(5.25f, 4.5f));
		const std::vector<int>	raises = gpu_raises(&gpu, 100);
		const t_snapshot		*snapshot = snapshot_of(cpu.ecs);
		for (int i = 0; i < 100; i++)
			wrong += std::abs(raises[i] - (snapshot->curr[i].raise + 1) * 85) > 1.01f;
		wrong += gpu.ecs->blows != blows;				// one tick late
		blows = cpu.ecs->blows;
	}
	CHECK_EQ(wrong, 0);
	CHECK_GT(blows, 0u);
}

/* The ones that the card makes: in the ground, all out after twice the time, and they walk only then */
TEST(gpu_rise_of_the_new_ones)
{
	t_scene	scene;

	scene_make(&scene, glm::vec2(0), 60);
	scene.ecs->settings.rise_time = 1;
	scene_start(&scene);
	ecs_send_walkers(scene.ecs, 200, glm::vec2(0), 40);
	tick_at(scene.ecs, glm::vec2(50));
	tick_at(scene.ecs, glm::vec2(50));
	for (int raise : gpu_raises(&scene, 200))
		CHECK_GT(raise, 235);
	for (int tick = 0; tick < 20; tick++)
		tick_at(scene.ecs, glm::vec2(50));
	int climb = 0;
	for (int raise : gpu_raises(&scene, 200))
		climb += raise > 170;
	CHECK(climb > 50 && climb < 200);
	for (int tick = 0; tick < 21; tick++)
		tick_at(scene.ecs, glm::vec2(50));
	for (int raise : gpu_raises(&scene, 200))
		CHECK_EQ(raise, 85);				// 0: the arms are down
	for (int tick = 0; tick < 10; tick++)
		tick_at(scene.ecs, glm::vec2(50));
	for (const t_walker &walker : gpu_walkers(scene.crowd))
		CHECK_GT(glm::length(walker.v), 0.1f);
}

/*** The start ***/

static double	tick_ms(t_scene *scene)
{
	const auto start = std::chrono::steady_clock::now();

	tick_at(scene->ecs, glm::vec2(30));
	glFinish();
	return std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - start).count();
}

/* The shaders are finished when they are loaded, not at their first use: that took 500 ms in the first tick, and more at the first spit */
TEST(gpu_nothing_is_slow_the_first_time)
{
	t_scene				scene;
	t_scene_settings	settings;

	settings.crowd.bodies = 100;
	scene_make(&scene, glm::vec2(0), 60);
	scene_start(&scene, settings);
	const double first = tick_ms(&scene);
	scene.ecs->settings.spitters = 100;
	scene.ecs->settings.spit_range = 60;
	scene.ecs->settings.rivals = 50;
	scene.ecs->settings.exploders = 100;
	scene.ecs->settings.burn_time = 1;
	const t_shot shot = make_shot(glm::vec2(0.5f), glm::vec2(1, 0), 1);
	ecs_send_shot(scene.ecs, &shot);
	ecs_send_walkers(scene.ecs, 500, glm::vec2(0), 20);
	const double all = tick_ms(&scene);
	ecs_send_clear(scene.ecs);
	const double cleared = tick_ms(&scene);
	test_log("first tick %.1f ms, everything at once %.1f ms, clear %.1f ms", first, all, cleared);
	/* a big margin: other programs can use the card. One big shader alone is 50 to 70 ms, all of them 500 */
	CHECK_LT(first, 150);
	CHECK_LT(all, 100);
	CHECK_LT(cleared, 100);
}

/*** They leap ***/

/* One leap at most, and too far to touch: only the pushes are not the same on both sides */
TEST(gpu_leap_as_the_cpu)
{
	t_scene	cpu, gpu;
	int		wrong = 0, in_air = 0;

	for (t_scene *scene : {&cpu, &gpu})
	{
		scene_make(scene, glm::vec2(0), 60);
		scene->ecs->settings.walker_speed = glm::vec2(2);
		scene->ecs->settings.leapers = 40;
		for (int i = 0; i < 400; i++)
			ecs_spawn_walker(scene->ecs, (glm::vec2(i / 20, i % 20) - 10.0f) * 2.5f);
	}
	scene_start(&gpu);
	for (int tick = 0; tick < 48; tick++)
	{
		tick_at(cpu.ecs, glm::vec2(55));
		tick_at(gpu.ecs, glm::vec2(55));
		const std::vector<int>			raises = gpu_raises(&gpu, 400);
		const std::vector<glm::vec2>	places = gpu_crowd_read<glm::vec2>(gpu.crowd, BUF_POSITION, 400);
		const t_snapshot				*snapshot = snapshot_of(cpu.ecs);
		for (int i = 0; i < 400; i++)
		{
			wrong += std::abs(raises[i] - (snapshot->curr[i].raise + 1) * 85) > 1.01f;
			wrong += glm::distance(places[i], cpu.ecs->position[i]) > 0.01f;
			in_air += raises[i] < 85;
		}
	}
	CHECK_EQ(wrong, 0);
	CHECK_GT(in_air, 1000);
}

/* As leap_over_the_others */
TEST(gpu_leap_over_the_others)
{
	t_scene scene;

	scene_make(&scene, glm::vec2(0), 60);
	scene.ecs->settings.walker_speed = glm::vec2(0);
	scene.ecs->settings.leapers = 1;
	for (float x : {0.5f, 0.6f})
		ecs_spawn_walker(scene.ecs, glm::vec2(x, 0.5f));
	scene.ecs->tick = LEAP_PERIOD;
	scene_start(&scene);
	const auto apart = [&]() {
		const std::vector<glm::vec2> places = gpu_crowd_read<glm::vec2>(scene.crowd, BUF_POSITION, 2);
		return glm::distance(places[0], places[1]);
	};
	for (int tick = 1; tick < LEAP_TICKS; tick++)
	{
		tick_at(scene.ecs, glm::vec2(50));
		CHECK_NEAR(apart(), 0.1, 0.001);
	}
	tick_at(scene.ecs, glm::vec2(50));
	CHECK_GT(apart(), 0.6);
}
