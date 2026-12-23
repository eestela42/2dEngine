/* Where they walk: the ground around the player, the two ways to chase, the pushes, and the same run twice */
#include "gpu.hpp"

#include <algorithm>
#include <cstring>

/*** The ground ***/

/*
Bullets in all directions tell where the stones are for the GPU. land_ray is a loop on all the stones of the test.
Nobody must be on their way. The land may change just before: it is seen in the same tick.
*/
static void	check_ground(t_scene *scene, glm::vec2 player, glm::vec2 from, t_dice *dices, const char *when, float range = 40)
{
	std::vector<glm::vec2>	expected;
	int						wrong = 0;

	const int before = snapshot_of(scene->ecs)->impact_count;
	for (int tries = 0; tries < 60; tries++)
	{
		const float		angle = dice(dices, 0, 2 * (float)M_PI), e = 0.0005f;
		const glm::vec2	dir(std::cos(angle), std::sin(angle));
		t_shot			shot = make_shot(from, dir, 1);
		shot.range = range;
		const float		dist = land_ray(&scene->land, from, dir, range + 0.1f);

		/* too close to the corner of a stone, or to the end of the bullet: the last bit decides */
		if (std::abs(dist - range) < 0.05f
			|| std::abs(land_ray(&scene->land, from, glm::vec2(std::cos(angle + e), std::sin(angle + e)), range + 0.1f) - dist) > 0.2f
			|| std::abs(land_ray(&scene->land, from, glm::vec2(std::cos(angle - e), std::sin(angle - e)), range + 0.1f) - dist) > 0.2f)
			continue;
		if (dist < range)
			expected.push_back(from + dir * dist);
		ecs_send_shot(scene->ecs, &shot);
	}
	for (int tick = 0; tick <= scene->crowd->settings.delay; tick++)
		tick_at(scene->ecs, player);
	const t_snapshot *snapshot = snapshot_of(scene->ecs);
	CHECK_EQ(snapshot->impact_count - before, (int)expected.size());
	CHECK_GT(expected.size(), 5u);
	for (const glm::vec2 &place : expected)
	{
		float nearest = 1e9f;
		for (int i = before; i < snapshot->impact_count; i++)
			nearest = std::min(nearest, glm::distance(snapshot->impacts[i % ECS_MAX_IMPACTS].pos, place));
		wrong += nearest > 0.02f;
	}
	if (wrong)
		test_log("%s, at %.1f %.1f: %d walls of %zu are not where they should be", when, from.x, from.y, wrong, expected.size());
	CHECK_EQ(wrong, 0);
}

static glm::ivec2	chunk_at(glm::vec2 pos)
{
	return glm::ivec2(glm::floor(pos / (float)TILES_SIZE));
}

/* Walks and jumps, on both sides of 0. The window has 9 x 9 chunks: each slot is used by many chunks */
TEST(gpu_ground_when_the_player_moves)
{
	t_scene	scene;
	t_dice	dices(1);

	scene_make(&scene, glm::vec2(0), 700);
	land_stones(&scene.land, 3, glm::vec2(0), 0);
	scene_start(&scene, {10, 4, {}});
	for (int step = 0; step < 60; step++)
	{
		const glm::vec2 player = glm::vec2(3.7f, -2.9f) * (float)(step * 3) + 0.5f;
		if (!land_solid(&scene.land, (int)std::floor(player.x), (int)std::floor(player.y)))
			check_ground(&scene, player, player, &dices, "walking");
	}
	for (int step = 0; step < 40; step++)
	{
		const glm::vec2 player(dice(&dices, -600, 600), dice(&dices, -600, 600));
		if (!land_solid(&scene.land, (int)std::floor(player.x), (int)std::floor(player.y)))
			check_ground(&scene, player, player, &dices, "after a jump");
	}
}

/* Dug, filled, unloaded, loaded: near the player, and while they are away */
TEST(gpu_ground_when_it_changes)
{
	t_scene			scene;
	t_dice			dices(2);
	const glm::vec2	home(-100.5f, 37.5f), away(200.5f, -150.5f);

	scene_make(&scene, glm::vec2(0), 300);
	land_stones(&scene.land, 3, home, 2);
	land_set(&scene.land, 200, -151, false);
	scene_start(&scene, {10, 4, {}});
	for (int step = 0; step < 60; step++)
	{
		const glm::ivec2	chunk = chunk_at(home) + glm::ivec2(dice(&dices, -2, 3), dice(&dices, -2, 3));
		const int			place = (chunk.x - scene.land.corner.x) * scene.land.side + chunk.y - scene.land.corner.y;

		check_ground(&scene, home, home, &dices, "before");
		if (step % 3 == 2)			// it changes while nobody looks
			check_ground(&scene, away, away, &dices, "away");
		if (chunk != chunk_at(home))
			scene.land.missing[place] = step % 2;
		for (int i = 0; i < 40; i++)
		{
			const glm::vec2 stone = home + glm::vec2(dice(&dices, -30, 30), dice(&dices, -30, 30));
			if (glm::distance(stone, home) > 2)
				land_set(&scene.land, (int)std::floor(stone.x), (int)std::floor(stone.y), i % 2);
		}
		if (step % 3 == 1)
			check_ground(&scene, away, away, &dices, "away");
	}
	/* and by a bomb */
	ecs_send_bomb(scene.ecs, home);
	scene.ecs->settings.bomb_fuse = 0;
	tick_at(scene.ecs, home);
	check_ground(&scene, home, home, &dices, "after a bomb");
}

/* The biggest window, and the smallest one */
TEST(gpu_ground_every_window)
{
	for (const int window : {-1, 1, 2, 63, 100})
	{
		t_scene	scene;
		t_dice	dices(3);

		scene_make(&scene, glm::vec2(0), 1200);
		for (int i = 0; i < 40; i++)			// a ring of stones, in the smallest window
			land_set(&scene.land, (int)std::floor(10 * std::cos(i)), (int)std::floor(10 * std::sin(i)), true);
		land_set(&scene.land, 1000, 0, true);
		land_set(&scene.land, 1000, 1, true);
		scene_start(&scene, {10, window, {}});
		check_ground(&scene, glm::vec2(0.5f), glm::vec2(0.5f), &dices, "small and big windows", 15);
		if (window < 63)
			continue;
		const t_shot shot = make_shot(glm::vec2(980.5f, 0.5f), glm::vec2(1, 0), 1);
		const int before = snapshot_of(scene.ecs)->impact_count;
		ecs_send_shot(scene.ecs, &shot);
		tick_at(scene.ecs, glm::vec2(0.5f));
		tick_at(scene.ecs, glm::vec2(0.5f));
		const t_snapshot *snapshot = snapshot_of(scene.ecs);
		REQUIRE(snapshot->impact_count == before + 1);
		CHECK_NEAR(snapshot->impacts[before % ECS_MAX_IMPACTS].pos.x, 1000, 0.01);
	}
}

/*** The walk ***/

/*
The rules without the pushes: every walker does the same as the one of the ECS. Only a corner is luck, when
the flow field does not know the way: who was once in one is not compared.
place: the middle of the war. far from 0 the floats have less bits.
*/
static void	check_walk(glm::vec2 place, bool move, bool change_chase, int most_wrong)
{
	t_scene				cpu, gpu;
	t_scene_settings	settings;
	int					wrong = 0, count = 3000;
	std::vector<char>	lucky(count, 0);

	settings.crowd.push_passes = 0;
	settings.capacity = count;
	settings.window = 10;
	for (t_scene *scene : {&cpu, &gpu})
	{
		scene_make(scene, place, 160);
		land_stones(&scene->land, 5, place, 3);
		scene->ecs->settings.walker_runners = scene->ecs->settings.walker_brutes = 20;
		scene->ecs->settings.flow_radius = 48;
		ecs_spawn_walkers(scene->ecs, count, place, 90);
	}
	for (int id = 0; id < count; id++)
		cpu.ecs->mask[id] &= ~COMP_PUSH;
	scene_start(&gpu, settings);
	const std::vector<t_walker> start = gpu_walkers(gpu.crowd);
	for (int tick = 0; tick < 120; tick++)
	{
		const glm::vec2 player = place + 0.5f + (move ? 0.25f * tick : 0) * glm::vec2(-1, 0.6f);
		for (t_scene *scene : {&cpu, &gpu})
		{
			if (change_chase && tick % 12 == 0)
				ecs_send_chase(scene->ecs, tick / 12 % 3 ? CHASE_FLOW : CHASE_LINE, 16 << (tick / 12 % 4));
			tick_at(scene->ecs, player);
		}
		for (int id = 0; id < count; id++)
			lucky[id] |= cpu.ecs->collider[id].hit.x && cpu.ecs->collider[id].hit.y;
	}
	const std::vector<t_walker> a = cpu_walkers(cpu.ecs), b = gpu_walkers(gpu.crowd);
	REQUIRE((int)a.size() == count && (int)b.size() == count);
	int walked = 0;
	for (int i = 0; i < count; i++)
	{
		wrong += !lucky[i] && glm::distance(a[i].pos, b[i].pos) > 0.05f;
		walked += glm::distance(start[i].pos, b[i].pos) > 5;
	}
	const int corners = std::count(lucky.begin(), lucky.end(), 1);
	test_log("%d walkers are somewhere else, %d were in a corner, %d walked", wrong, corners, walked);
	CHECK_LE(wrong, most_wrong);
	CHECK_LT(corners, count / 5);
	CHECK_GT(walked, count * 3 / 4);
	CHECK_EQ(count_wrong_places(b, &gpu.land), 0);
}

TEST(gpu_walk_as_the_cpu)
{
	check_walk(glm::vec2(0), false, false, 0);
}

TEST(gpu_walk_as_the_cpu_when_the_player_moves)
{
	check_walk(glm::vec2(0), true, false, 0);
}

TEST(gpu_walk_as_the_cpu_far_away)
{
	check_walk(glm::vec2(-7000, -9000), true, false, 0);
}

/* straight and flow field, with 16 to 128 blocks, changed every 12 ticks */
TEST(gpu_walk_as_the_cpu_when_the_chase_changes)
{
	check_walk(glm::vec2(0), true, true, 0);
}

/* A long wall and the player behind it: with the flow field they go around, straight they do not */
TEST(gpu_walk_around_a_wall)
{
	for (const int chase : {CHASE_FLOW, CHASE_LINE})
	{
		t_scene scene;
		int		arrived = 0;

		scene_make(&scene, glm::vec2(0), 100);
		for (int y = -20; y <= 20; y++)
			land_set(&scene.land, 5, y, true);
		for (int x = 5; x < 15; x++)
			land_set(&scene.land, x, -20, true), land_set(&scene.land, x, 20, true);
		scene.ecs->settings.walker_speed = glm::vec2(4);
		scene_start(&scene);
		ecs_send_chase(scene.ecs, chase, 64);
		ecs_send_walkers(scene.ecs, 100, glm::vec2(12, 0), 5);
		for (int tick = 0; tick < 700; tick++)
			tick_at(scene.ecs, glm::vec2(-5.5f, 0.5f));
		const std::vector<t_walker> walkers = gpu_walkers(scene.crowd);
		for (const t_walker &walker : walkers)
			arrived += walker.pos.x < 5;
		CHECK_EQ(walkers.size(), 100u);
		CHECK_EQ(arrived, chase == CHASE_FLOW ? 100 : 0);
		CHECK_EQ(count_wrong_places(walkers, &scene.land), 0);
	}
}

/* The player jumps 5000 blocks away and comes back: who is out of the window has not moved */
TEST(gpu_the_player_goes_away_and_comes_back)
{
	t_scene scene;

	scene_make(&scene, glm::vec2(0), 100);
	land_stones(&scene.land, 5, glm::vec2(0), 3);
	scene_start(&scene, {1000, 5, {}});
	ecs_send_walkers(scene.ecs, 1000, glm::vec2(0), 40);
	for (int tick = 0; tick < 20; tick++)
		tick_at(scene.ecs, glm::vec2(0));
	const std::vector<t_walker> before = gpu_walkers(scene.crowd);
	for (int tick = 0; tick < 30; tick++)
		tick_at(scene.ecs, glm::vec2(-5000, 3000));
	const std::vector<t_walker> away = gpu_walkers(scene.crowd);
	REQUIRE(before.size() == 1000 && away.size() == 1000);
	for (int i = 0; i < 1000; i++)
		CHECK_EQ(away[i].pos, before[i].pos);
	for (int tick = 0; tick < 60; tick++)
		tick_at(scene.ecs, glm::vec2(0));
	const std::vector<t_walker> back = gpu_walkers(scene.crowd);
	float a = 0, b = 0;
	for (int i = 0; i < 1000; i++)
		a += glm::length(before[i].pos), b += glm::length(back[i].pos);
	CHECK_LT(b, a * 0.8f);
	CHECK_EQ(count_wrong_places(back, &scene.land), 0);
}

/* Everything at once on a land full of stones: nobody ever in one, while bombs dig and chunks leave */
TEST(gpu_nobody_in_a_wall)
{
	t_scene	scene;
	t_dice	dices(9);
	int		wrong = 0;

	scene_make(&scene, glm::vec2(-300, 300), 400);
	land_stones(&scene.land, 12, glm::vec2(-300, 300), 0);
	scene.ecs->settings.walker_runners = scene.ecs->settings.walker_brutes = 20;
	scene.ecs->settings.walker_health = 1000;
	scene.ecs->settings.bomb_fuse = 0.2f;
	scene.ecs->settings.bomb_push = 60;
	scene_start(&scene, {5000, 6, {}});
	ecs_send_walkers(scene.ecs, 5000, glm::vec2(-300, 300), 50);
	for (int tick = 0; tick < 200; tick++)
	{
		const glm::vec2 player = glm::vec2(-300.5f, 300.5f) + 0.35f * tick * glm::vec2(1, -1);
		ecs_send_bomb(scene.ecs, player + glm::vec2(dice(&dices, -15, 15), dice(&dices, -15, 15)));
		tick_at(scene.ecs, player);
		if (tick % 5 == 0)
			wrong += count_wrong_places(gpu_walkers(scene.crowd), &scene.land);
	}
	CHECK_EQ(wrong, 0);
	CHECK_EQ(gpu_crowd_read<t_gpu_events>(scene.crowd, BUF_EVENTS, 1)[0].death_count + gpu_count(scene.crowd), 5000u);
}

/*** The pushes ***/

/*
Everybody around the player, all the kinds, and the player has room. The 8 passes of the GPU leave more room than the 4
of the CPU: the overlap is 0.16 and not 0.23, and the crowd is 17% wider. With 4 passes it is 0.25, and as wide.
*/
TEST(gpu_crowd_as_squeezed_as_the_cpu)
{
	t_scene cpu, gpu;

	for (t_scene *scene : {&cpu, &gpu})
	{
		scene_make(scene, glm::vec2(0), 60);
		scene->ecs->settings.walker_runners = 30;
		scene->ecs->settings.walker_brutes = 10;
		ecs_spawn_walkers(scene->ecs, 1500, glm::vec2(0), 30);
	}
	scene_start(&gpu, {1500, 8, {}});
	for (int tick = 0; tick < 300; tick++)
		for (t_scene *scene : {&cpu, &gpu})
			tick_at(scene->ecs, glm::vec2(0.5f));
	const std::vector<t_walker>	a = cpu_walkers(cpu.ecs), b = gpu_walkers(gpu.crowd);
	float						far[2] = {0, 0}, inside = 0;

	REQUIRE(a.size() == 1500 && b.size() == 1500);
	for (int i = 0; i < 1500; i++)
	{
		far[0] += glm::distance(a[i].pos, glm::vec2(0.5f)) / 1500;
		far[1] += glm::distance(b[i].pos, glm::vec2(0.5f)) / 1500;
		inside = std::max(inside, PLAYER_RADIUS + b[i].radius - b[i].squeeze - glm::distance(b[i].pos, glm::vec2(0.5f)));
	}
	test_log("overlap %.3f on the CPU, %.3f on the GPU. Distance to the player %.2f, %.2f", mean_overlap(a), mean_overlap(b), far[0], far[1]);
	CHECK_LT(mean_overlap(b), mean_overlap(a) * 0.95f);
	CHECK_NEAR(far[1] / far[0], 1.12, 0.12);
	CHECK_LT(inside, 0.05f);
}

/* Two bodies at the same place, or one in the other: apart after one tick, the heavy one moves less */
TEST(gpu_push_two_bodies)
{
	t_scene scene;

	scene_make(&scene, glm::vec2(0), 60);
	scene.ecs->settings.walker_speed = glm::vec2(0);
	ecs_spawn_walker(scene.ecs, glm::vec2(10.5f, 0.5f));
	ecs_spawn_walker(scene.ecs, glm::vec2(10.5f, 0.5f));
	scene.ecs->settings.walker_brutes = 100;
	ecs_spawn_walker(scene.ecs, glm::vec2(-15.9f, -15.9f));			// on the corner of 4 chunks
	scene.ecs->settings.walker_brutes = 0, scene.ecs->settings.walker_runners = 100;
	ecs_spawn_walker(scene.ecs, glm::vec2(-16.1f, -16.1f));
	scene_start(&scene);
	tick_at(scene.ecs, glm::vec2(0));
	const std::vector<t_walker> walkers = gpu_walkers(scene.crowd);
	REQUIRE(walkers.size() == 4);
	CHECK_NEAR(glm::distance(walkers[0].pos, walkers[1].pos), 0.7, 0.01);
	CHECK_NEAR(glm::distance(walkers[2].pos, walkers[3].pos), 0.45 + 0.28, 0.01);
	const float brute = glm::distance(walkers[2].pos, glm::vec2(-15.9f)), runner = glm::distance(walkers[3].pos, glm::vec2(-16.1f));
	CHECK_NEAR(runner / brute, (0.45 * 0.45) / (0.28 * 0.28), 0.1);
}

/* A door of one block and 60 walkers: without the squeeze two of them lock it */
TEST(gpu_the_door_is_not_locked)
{
	t_scene scene;
	int		passed = 0;

	scene_make(&scene, glm::vec2(0), 60);
	for (int y = -40; y <= 40; y++)
		if (y != 0)
			land_set(&scene.land, 5, y, true);
	scene_start(&scene);
	ecs_send_walkers(scene.ecs, 60, glm::vec2(14, 0), 7);
	for (int tick = 0; tick < 800; tick++)
		tick_at(scene.ecs, glm::vec2(-15.5f, 0.5f));
	for (const t_walker &walker : gpu_walkers(scene.crowd))
		passed += walker.pos.x < 5;
	test_log("%d of 60 passed", passed);
	CHECK_GT(passed, 40);
}

/* On the CPU only the flow field squeezes them, and going back to straight ends it */
TEST(gpu_no_squeeze_when_straight)
{
	t_scene cpu, gpu;
	float	thinner[2] = {0, 0};

	for (t_scene *scene : {&cpu, &gpu})
	{
		scene_make(scene, glm::vec2(0), 60);
		for (int i = 5; i <= 40; i++)			// a corner, with the player behind it
			land_set(&scene->land, 5, i, true), land_set(&scene->land, i, 5, true);
		scene->ecs->settings.chase = CHASE_LINE;
		ecs_spawn_walkers(scene->ecs, 300, glm::vec2(16), 9);
	}
	scene_start(&gpu);
	for (int tick = 0; tick < 200; tick++)
	{
		tick_at(cpu.ecs, glm::vec2(-5.5f));
		tick_at(gpu.ecs, glm::vec2(-5.5f));
		for (const t_walker &walker : cpu_walkers(cpu.ecs))
			thinner[0] = std::max(thinner[0], walker.squeeze);
		for (const t_walker &walker : gpu_walkers(gpu.crowd))
			thinner[1] = std::max(thinner[1], walker.squeeze);
	}
	REQUIRE(thinner[0] == 0);
	CHECK_EQ(thinner[1], 0);
}

/* All what is drawn: where they are now, and where they were in the tick before */
TEST(gpu_poses_follow_the_walkers)
{
	t_scene					scene;
	std::vector<t_walker>	before;
	int						wrong = 0, compared = 0;

	scene_make(&scene, glm::vec2(0), 60);
	scene.ecs->settings.bomb_fuse = 0;
	scene.ecs->settings.walker_brutes = 30;
	scene_start(&scene, {500, 8, {}});
	for (int tick = 0; tick < 60; tick++)
	{
		ecs_send_walkers(scene.ecs, 500 - gpu_crowd_alive(scene.crowd), glm::vec2(0), 25);
		if (tick % 5 == 4)
			ecs_send_bomb(scene.ecs, glm::vec2(tick % 7, tick % 11));
		tick_at(scene.ecs, glm::vec2(0));
		const std::vector<t_walker>	walkers = gpu_walkers(scene.crowd);
		const auto					now = gpu_crowd_read<t_gpu_pose>(scene.crowd, BUF_POSE, 500);
		const auto					last = gpu_crowd_read<t_gpu_pose>(scene.crowd, BUF_POSE_LAST, 500);
		std::vector<char>			used(500, 0);

		for (const t_walker &walker : walkers)
		{
			const auto same = std::find_if(before.begin(), before.end(), [&](const t_walker &one) { return one.birth == walker.birth; });

			used[walker.slot] = 1;
			wrong += now[walker.slot].pos != walker.pos;
			wrong += std::abs((now[walker.slot].looks >> 16 & 255) / 255.0f * 4 - walker.radius / WALKER_RADIUS) > 0.01f;
			if (same == before.end())
				continue;
			compared++;
			wrong += last[walker.slot].pos != same->pos || same->slot != walker.slot;
		}
		for (int i = 0; i < 500; i++)
			wrong += !used[i] && now[i].looks != 0;
		before = walkers;
	}
	CHECK_GT(compared, 10000);
	CHECK_EQ(wrong, 0);
}

static float	most_squeezed(const t_scene *scene)
{
	float most = 0;

	for (const t_walker &walker : gpu_walkers(scene->crowd))
		most = std::max(most, walker.squeeze);
	return most;
}

/* As the CPU: the squeeze starts again from 0 */
TEST(gpu_no_squeeze_after_a_new_chase)
{
	t_scene scene;

	scene_make(&scene, glm::vec2(0), 60);
	for (int y = -40; y <= 40; y++)			// a wall and a door of one block
		if (y != 0)
			land_set(&scene.land, 5, y, true);
	ecs_spawn_walkers(scene.ecs, 400, glm::vec2(16, 0), 9);
	scene_start(&scene);
	for (int tick = 0; tick < 400 && most_squeezed(&scene) < 0.15f; tick++)
		tick_at(scene.ecs, glm::vec2(-5.5f, 0.5f));
	REQUIRE(most_squeezed(&scene) >= 0.15f);
	ecs_send_chase(scene.ecs, CHASE_FLOW, scene.ecs->settings.flow_radius);
	tick_at(scene.ecs, glm::vec2(-5.5f, 0.5f));
	CHECK(most_squeezed(&scene) < 0.03f);	// one tick of it
}

/*** The same run twice ***/

typedef struct s_run
{
	std::vector<uint32_t>	bytes;		// all what the GPU knows of the walkers, at the end
	std::vector<t_death>	deaths;		// in the order they were given
}	t_run;

static t_run	run_war(int part_that_comes_back, int delay)
{
	t_scene				scene;
	t_scene_settings	settings;
	t_run				run;
	const int			count = 5000;
	int					seen = 0;

	settings.capacity = count;
	settings.crowd.delay = delay;
	scene_make(&scene, glm::vec2(0), 100);
	land_stones(&scene.land, 5, glm::vec2(0), 3);
	scene.ecs->settings.bomb_fuse = 0;
	scene.ecs->settings.walker_runners = scene.ecs->settings.walker_brutes = 20;
	scene_start(&scene, settings);
	ecs_send_walkers(scene.ecs, count, glm::vec2(0), 45);
	for (int tick = 0; tick < 100; tick++)
	{
		t_shot shot = make_shot(glm::vec2(0), glm::vec2(std::cos(tick), std::sin(tick)), 10);

		shot.bullets = 8;
		shot.spread = 0.3f;
		shot.speed = 60;
		shot.pierce = {2, 5, 75};
		ecs_send_shot(scene.ecs, &shot);
		if (tick % 4 == 0)
			ecs_send_bomb(scene.ecs, 20.0f * glm::vec2(std::cos(tick * 1.1f), std::sin(tick * 1.1f)));
		ecs_send_walkers(scene.ecs, (count - gpu_crowd_alive(scene.crowd)) * part_that_comes_back / 100, glm::vec2(0), 45);
		tick_at(scene.ecs, glm::vec2(0));
		const t_snapshot *snapshot = snapshot_of(scene.ecs);
		ECS_EACH_NEW(snapshot, death, ECS_MAX_DEATHS, seen, i)
			run.deaths.push_back(snapshot->deaths[i]);
		seen = snapshot->death_count;
	}
	const struct { int buffer, words; } buffers[] = {{BUF_POSITION, 2}, {BUF_VELOCITY, 2}, {BUF_ANIM, 4}, {BUF_POSE, 4}, {BUF_POSE_LAST, 4}};
	for (const auto &one : buffers)
	{
		const std::vector<uint32_t> words = gpu_crowd_read<uint32_t>(scene.crowd, one.buffer, count * one.words);
		run.bytes.insert(run.bytes.end(), words.begin(), words.end());
	}
	CHECK_GT(seen, 500);
	return run;
}

/* All the slots that are free are taken at once: their order does not matter */
TEST(gpu_the_same_war_twice)
{
	for (const int delay : {1, 3})
	{
		const t_run first = run_war(100, delay);
		for (int i = 0; i < 2; i++)
			CHECK(run_war(100, delay).bytes == first.bytes);
	}
}

/* Only half of the dead come back: which slots they take is the order in which the others died */
KNOWN_BUG(gpu_the_same_war_twice_when_half_come_back, "the order of the free slots is luck, so when some stay free two runs are different (die of finish.glsl)")
{
	const t_run first = run_war(50, 1);
	bool		same = true;
	for (int i = 0; i < 5 && same; i++)			// luck: until it is seen
		same = run_war(50, 1).bytes == first.bytes;
	CHECK(same);
}

TEST(gpu_the_same_deaths_twice)
{
	const t_run first = run_war(100, 1);
	bool		same = true;
	for (int i = 0; i < 5 && same; i++)
	{
		const t_run again = run_war(100, 1);
		REQUIRE(again.deaths.size() == first.deaths.size());
		same = !memcmp(again.deaths.data(), first.deaths.data(), first.deaths.size() * sizeof(t_death));
	}
	CHECK(same);
}

/* 100,000 walkers, everything at once */
TEST(gpu_big_war)
{
	t_scene				scene;
	t_scene_settings	settings;
	const int			count = 100000;
	const float			radius = 215;
	int					sent = count;

	settings.capacity = count;
	settings.window = 15;
	settings.crowd.delay = 3;
	scene_make(&scene, glm::vec2(0), 240);
	land_stones(&scene.land, 5, glm::vec2(0), 3);
	scene.ecs->settings.walker_runners = 25;
	scene.ecs->settings.walker_brutes = 5;
	scene.ecs->settings.walker_damage = 1;
	scene.ecs->settings.bomb_fuse = 0;
	scene_start(&scene, settings);
	ecs_send_walkers(scene.ecs, count, glm::vec2(0), radius);
	for (int tick = 0; tick < 200; tick++)
	{
		t_shot shot = make_shot(glm::vec2(0), glm::vec2(std::cos(tick * 0.37f), std::sin(tick * 0.37f)), 30);

		shot.bullets = 8;
		shot.spread = 0.2f;
		ecs_send_shot(scene.ecs, &shot);
		ecs_send_bomb(scene.ecs, radius * 0.5f * glm::vec2(std::cos(tick * 1.11f), std::sin(tick * 1.11f)));
		const int back = count - gpu_crowd_alive(scene.crowd);
		if (back > 0 && tick > 0)
		{
			ecs_send_walkers(scene.ecs, back, glm::vec2(0), radius);
			sent += back;
		}
		tick_at(scene.ecs, glm::vec2(0));
	}
	for (int tick = 0; tick < 3; tick++)
		tick_at(scene.ecs, glm::vec2(0));
	const std::vector<t_walker> walkers = gpu_walkers(scene.crowd);
	test_log("%d came, %d died, overlap %.3f", sent, scene.ecs->death_count, mean_overlap(walkers));
	CHECK_EQ((int)walkers.size(), sent - scene.ecs->death_count);
	CHECK_EQ(gpu_crowd_alive(scene.crowd), (int)walkers.size());
	CHECK_GT(scene.ecs->death_count, 1000);
	CHECK_EQ(count_wrong_places(walkers, &scene.land), 0);
}

/*** Giants ***/

/* They are found from two blocks away, on the GPU too */
TEST(gpu_giants_push_and_are_hit)
{
	t_scene	scene;
	t_shot	shot = {};

	scene_make(&scene, glm::vec2(0), 60);
	scene.ecs->settings.walker_giants = 100;
	scene.ecs->settings.walker_health = 100;
	scene.ecs->settings.walker_speed = glm::vec2(0);
	scene_start(&scene);
	ecs_send_walkers(scene.ecs, 1, glm::vec2(4.9f, 4.5f), 0);
	ecs_send_walkers(scene.ecs, 1, glm::vec2(6.1f, 4.5f), 0);
	for (int tick = 0; tick < 5; tick++)
		tick_at(scene.ecs, glm::vec2(-20));
	std::vector<t_walker> walkers = gpu_walkers(scene.crowd);
	REQUIRE(walkers.size() == 2);
	CHECK_GT(glm::distance(walkers[0].pos, walkers[1].pos), 1.79f);
	/* 0.8 block from the center of both */
	shot.pos = glm::vec2(0.5f, 3.7f);
	shot.dir = glm::vec2(1, 0);
	shot.bullets = 1;
	shot.speed = 200;
	shot.range = 40;
	shot.damage = 10;
	shot.pierce = {100, 100, 100};
	const float health = walkers[0].hp;
	ecs_send_shot(scene.ecs, &shot);
	tick_at(scene.ecs, glm::vec2(-20));
	for (const t_walker &walker : gpu_walkers(scene.crowd))
		CHECK_NEAR(walker.hp, health - 10, 0.01);
}

/*
From 2 blocks away a small walker only knows the giant by the list of the giants, whatever the side and the cell of the list.
The giant sees it anyway and steps back a little: the small one must do most of the way.
*/
TEST(gpu_giant_pushes_a_small_one_from_two_blocks)
{
	const glm::vec2			ways[4] = {glm::vec2(1, 0), glm::vec2(-1, 0), glm::vec2(0, 1), glm::vec2(0, -1)};
	t_scene					scene;
	std::vector<glm::vec2>	giants, smalls;

	for (int i = 0; i < 16; i++)
	{
		/* 9 blocks from each other: each cell of the list has 4 blocks, so they are all on another part of it */
		const glm::vec2 middle = glm::vec2(i % 4, i / 4) * 9.0f - 14.5f;

		giants.push_back(middle + ways[(i + i / 4) % 4] * 0.45f);
		smalls.push_back(middle + ways[(i + i / 4) % 4] * 1.55f);
	}
	scene_make(&scene, glm::vec2(0), 60);
	scene.ecs->settings.walker_speed = glm::vec2(0);
	scene.ecs->settings.walker_giants = 100;
	scene_start(&scene);
	for (const glm::vec2 &giant : giants)
		ecs_send_walkers(scene.ecs, 1, giant, 0);
	tick_at(scene.ecs, glm::vec2(-40));
	scene.ecs->settings.walker_giants = 0;
	for (const glm::vec2 &small : smalls)
		ecs_send_walkers(scene.ecs, 1, small, 0);
	for (int tick = 0; tick < 6; tick++)
		tick_at(scene.ecs, glm::vec2(-40));
	const std::vector<t_walker> walkers = gpu_walkers(scene.crowd);
	REQUIRE(walkers.size() == 32);
	for (const t_walker &walker : walkers)
	{
		float moved = 1000;

		for (const glm::vec2 &start : walker.radius > 0.8f ? giants : smalls)
			moved = std::min(moved, glm::distance(walker.pos, start));
		if (walker.radius > 0.8f)
			CHECK_LT(moved, 0.05f);
		else
			CHECK_GT(moved, 0.1f);
	}
}

/*** Every feature at once ***/

static std::vector<uint32_t>	run_everything()
{
	t_scene					scene;
	t_scene_settings		settings;
	std::vector<uint32_t>	bytes;
	const int				count = 20000;
	int						sent = count;

	settings.capacity = count;
	settings.crowd.delay = 2;
	scene_make(&scene, glm::vec2(0), 130);
	land_stones(&scene.land, 5, glm::vec2(0), 3);
	t_ecs_settings *ecs = &scene.ecs->settings;
	ecs->walker_runners = 25;
	ecs->walker_brutes = 5;
	ecs->walker_giants = 2;
	ecs->walker_health = 150;
	ecs->walker_damage = 1;
	ecs->burn_time = 4;
	ecs->burn_spread = 10;
	ecs->spitters = 50;
	ecs->spit_range = 40;
	ecs->puddle_time = 3;
	ecs->exploders = 20;
	ecs->flow_far = 256;
	ecs->bomb_fuse = 0;
	scene_start(&scene, settings);
	ecs_send_walkers(scene.ecs, count - 1000, glm::vec2(0), 95);
	ecs_send_walkers(scene.ecs, 1000, glm::vec2(0), 25);		// close enough to hit and spit from the start
	for (int tick = 0; tick < 200; tick++)
	{
		/* it comes back on its way, into the puddles */
		const float		turn = std::sin(tick * 0.06f);
		const glm::vec2	player = 6.0f * glm::vec2(std::sin(turn), std::cos(turn));
		t_shot			shot = make_shot(player, glm::vec2(std::cos(tick * 0.37f), std::sin(tick * 0.37f)), 30);

		shot.bullets = 8;
		shot.spread = 0.2f;
		ecs_send_shot(scene.ecs, &shot);
		if (tick % 5 == 0)
			ecs_send_bomb(scene.ecs, player + 12.0f * glm::vec2(std::cos(tick * 1.11f), std::sin(tick * 1.11f)));
		/* all the dead come back: with only a part of them the runs are different, see the known bug */
		const int back = tick > 0 ? count - gpu_crowd_alive(scene.crowd) : 0;
		ecs_send_walkers(scene.ecs, back, glm::vec2(0), 95);
		sent += back;
		tick_at(scene.ecs, player);
	}
	ecs->burn_damage = ecs->burst_damage = 0;		// the deaths are known 2 ticks later: nobody may die in the last ones
	for (int tick = 0; tick < 3; tick++)
		tick_at(scene.ecs, glm::vec2(0));
	const std::vector<t_walker> walkers = gpu_walkers(scene.crowd);
	test_log("%u died, %u blows, %u spits hit, %u ticks in a puddle", scene.ecs->death_count, scene.ecs->blows / BLOW_UNIT,
		scene.ecs->spit_hits, scene.ecs->puddle_hits);
	CHECK_EQ((int)walkers.size(), sent - (int)scene.ecs->death_count);
	CHECK_GT(scene.ecs->death_count, 200u);
	CHECK_GT(scene.ecs->blows, 0u);					// the player walks away from most of them
	CHECK_GT(scene.ecs->spit_hits, 20u);
	CHECK_GT(scene.ecs->puddle_hits, 20u);
	for (const t_walker &walker : walkers)
		CHECK(tiles_under_box(&scene.ecs->tiles, walker.pos, wall_radius(walker.radius)) == 0);
	for (const auto &one : {glm::ivec2(BUF_POSITION, 2), glm::ivec2(BUF_VELOCITY, 2), glm::ivec2(BUF_CHASE, 8)})
	{
		const std::vector<uint32_t> words = gpu_crowd_read<uint32_t>(scene.crowd, one.x, count * one.y);
		bytes.insert(bytes.end(), words.begin(), words.end());
	}
	bytes.push_back(scene.ecs->blows);
	bytes.push_back(scene.ecs->spit_hits);
	bytes.push_back(scene.ecs->puddle_hits);
	bytes.push_back(scene.ecs->burst_hits);
	return bytes;
}

TEST(gpu_everything_at_once)
{
	const std::vector<uint32_t> first = run_everything();

	CHECK(run_everything() == first);
}
