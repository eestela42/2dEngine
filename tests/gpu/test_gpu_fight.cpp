/* Bullets, bombs and attacks, and what the CPU knows of them: deaths, impacts, blows */
#include "gpu.hpp"

#include <algorithm>
#include <map>
#include <set>
#include <tuple>

#define FAR_PLAYER	glm::vec2(60.5f, 60.5f)

/*
The same scene on both sides. The walkers do not walk, and are too far from each other to touch:
so the walker of the slot i is the walker i of the ECS until the end, and everything must be the same.
*/
typedef struct s_twins
{
	t_scene	cpu;
	t_scene	gpu;
}	t_twins;

static void	twins_make(t_twins *twins, int side, float gap, float health, int delay = 1, int runners = 25, int brutes = 25)
{
	for (t_scene *scene : {&twins->cpu, &twins->gpu})
	{
		scene_make(scene, glm::vec2(0), 100);
		scene->ecs->settings.walker_speed = glm::vec2(0);
		scene->ecs->settings.walker_health = health;
		scene->ecs->settings.walker_runners = runners;
		scene->ecs->settings.walker_brutes = brutes;
		scene->ecs->settings.bomb_fuse = 0;
		for (int i = 0; i < side * side; i++)
			ecs_spawn_walker(scene->ecs, (glm::vec2(i / side, i % side) - (side - 1) * 0.5f) * gap);
	}
	t_scene_settings settings;
	settings.capacity = side * side;
	settings.crowd.delay = delay;
	scene_start(&twins->gpu, settings);
}

static void	twins_tick(t_twins *twins, glm::vec2 player = FAR_PLAYER)
{
	tick_at(twins->cpu.ecs, player);
	tick_at(twins->gpu.ecs, player);
}

/* by birth: the ids of the ECS and the slots start in the same order, and nobody comes later */
static int	twins_differences(const t_twins *twins, float health_error)
{
	std::map<uint32_t, t_walker>	cpu;
	int								wrong = 0;

	for (const t_walker &walker : cpu_walkers(twins->cpu.ecs))
		cpu[walker.birth - 1] = walker;
	const std::vector<t_walker> gpu = gpu_walkers(twins->gpu.crowd);
	wrong += std::abs((int)gpu.size() - (int)cpu.size());
	for (const t_walker &walker : gpu)
	{
		const auto twin = cpu.find(walker.birth);

		wrong += twin == cpu.end() || std::abs(twin->second.hp - walker.hp) > health_error
			|| glm::distance(twin->second.pos, walker.pos) > 0.01f || glm::distance(twin->second.v, walker.v) > 0.01f;
	}
	return wrong;
}

/*** Bullets ***/

/* pierce 100%: no luck, so every bullet hits the same walkers on both sides */
TEST(gpu_bullets_hit_the_same_as_the_cpu)
{
	t_twins	twins;
	t_dice	dices(3);
	int		wrong = 0;

	twins_make(&twins, 30, 2.1f, 100);
	for (t_scene *scene : {&twins.cpu, &twins.gpu})
		land_stones(&scene->land, 0.5f, glm::vec2(0), 3);
	for (int tick = 0; tick < 60; tick++)
	{
		for (int i = 0; i < 6; i++)
		{
			t_shot shot = make_shot(glm::vec2(dice(&dices, -3, 3), dice(&dices, -3, 3)),
				glm::vec2(dice(&dices, -1, 1), dice(&dices, -1, 1)), 25);
			const float through = (int)dice(&dices, 0, 45);
			shot.pierce = {through, through, 100};
			shot.speed = i % 2 ? 60 : 800;					// in one tick, or in many
			ecs_send_shot(twins.cpu.ecs, &shot);
			ecs_send_shot(twins.gpu.ecs, &shot);
		}
		twins_tick(&twins);
		wrong += twins_differences(&twins, 0.01f);
	}
	for (int tick = 0; tick < 25; tick++)
		twins_tick(&twins);
	wrong += twins_differences(&twins, 0.01f);
	test_log("%d impacts, %d deaths", twins.cpu.ecs->impact_count, twins.cpu.ecs->death_count);
	CHECK_GT(twins.cpu.ecs->impact_count, 1000);
	CHECK_GT(twins.cpu.ecs->death_count, 50);
	CHECK_EQ(wrong, 0);
	CHECK_EQ(twins.gpu.ecs->impact_count, twins.cpu.ecs->impact_count);
	CHECK_EQ(twins.gpu.ecs->death_count, twins.cpu.ecs->death_count);
	CHECK_EQ(gpu_bullets(twins.gpu.crowd), 0);
}

/* The odds of a bullet that can stop: the same part of them goes through each walker */
TEST(gpu_bullets_pierce_odds)
{
	const int	bullets = 4000, line = 20;
	float		part[2][line];
	t_twins		twins;

	for (t_scene *scene : {&twins.cpu, &twins.gpu})
	{
		scene_make(scene, glm::vec2(0), 60);
		scene->ecs->settings.walker_speed = glm::vec2(0);
		scene->ecs->settings.walker_health = 1000;
		for (int i = 0; i < line; i++)
			ecs_spawn_walker(scene->ecs, glm::vec2(2 + i * 1.5f, 0.5f));
	}
	scene_start(&twins.gpu);
	/* light: a hit pushes the walkers, they must stay in line. And exact in 1/1024 */
	const float damage = 1.0f / 128;
	t_shot shot = make_shot(glm::vec2(0.5f), glm::vec2(1, 0), damage);
	shot.pierce = {4, 6, 75};
	shot.bullets = 200;
	for (int sent = 0; sent < bullets; sent += shot.bullets)
	{
		ecs_send_shot(twins.cpu.ecs, &shot);
		ecs_send_shot(twins.gpu.ecs, &shot);
		twins_tick(&twins);
	}
	const std::vector<t_walker> walkers[2] = {cpu_walkers(twins.cpu.ecs), gpu_walkers(twins.gpu.crowd)};
	for (int side = 0; side < 2; side++)
	{
		REQUIRE((int)walkers[side].size() == line);
		for (int i = 0; i < line; i++)
			part[side][i] = (1000 - walkers[side][i].hp) / damage / bullets;
	}
	for (int i = 0; i < line; i++)
	{
		test_log("walker %2d is hit by %.3f of the bullets on the CPU, %.3f on the GPU", i + 1, part[0][i], part[1][i]);
		CHECK_NEAR(part[1][i], part[0][i], 0.04);		// more than 3 times the deviation
	}
}

/* All the bullets go through the same walker, one damage each: what it lost says how many there were */
static int	walkers_hit_by(int bullets)
{
	t_scene	scene;
	int		hit = 0;

	scene_make(&scene, glm::vec2(0), 100);
	scene.ecs->settings.walker_speed = glm::vec2(0);
	scene.ecs->settings.walker_health = 10000;
	ecs_spawn_walker(scene.ecs, glm::vec2(5.5f, 0.5f));
	scene_start(&scene);
	t_shot shot = make_shot(glm::vec2(0.5f), glm::vec2(1, 0), 1);
	shot.bullets = 100;
	for (; bullets > 0; bullets -= shot.bullets)
	{
		shot.bullets = std::min(bullets, 100);
		ecs_send_shot(scene.ecs, &shot);
	}
	for (int tick = 0; tick < 3; tick++)
	{
		tick_at(scene.ecs, FAR_PLAYER);
		CHECK_LE(gpu_bullets(scene.crowd), GPU_CROWD_MAX_BULLETS);
	}
	for (const t_walker &walker : gpu_walkers(scene.crowd))
		hit = (int)std::round(10000 - walker.hp);
	return hit;
}

TEST(gpu_bullets_by_thousands)
{
	CHECK_EQ(walkers_hit_by(1), 1);
	CHECK_EQ(walkers_hit_by(1500), 1500);
	CHECK_EQ(walkers_hit_by(6000), 6000);
}

/* The places of the bullets are used in turn, again and again: none is lost at the end of them, and none hits twice */
TEST(gpu_bullets_around_the_places)
{
	t_scene	scene;
	t_shot	shot = make_shot(glm::vec2(0.5f), glm::vec2(1, 0), 0.01f);		// more would push it out of the range
	int		sent = 0;

	scene_make(&scene, glm::vec2(0), 100);
	scene.ecs->settings.walker_speed = glm::vec2(0);
	scene.ecs->settings.walker_health = 1000;
	ecs_spawn_walker(scene.ecs, glm::vec2(5.5f, 0.5f));
	scene_start(&scene);
	shot.bullets = 1700;
	for (int tick = 0; tick < 24; tick++)
	{
		ecs_send_shot(scene.ecs, &shot);
		sent += shot.bullets;
		tick_at(scene.ecs, FAR_PLAYER);
	}
	CHECK_GT(sent, 2 * GPU_CROWD_MAX_BULLETS);
	CHECK_NEAR(gpu_walkers(scene.crowd)[0].hp, 1000 - sent * 10.0 / 1024, 0.1);
	for (int tick = 0; tick < 8; tick++)
		tick_at(scene.ecs, FAR_PLAYER);
	CHECK_EQ(scene.crowd->tick.bullet_slots, 0);
	CHECK_EQ(gpu_bullets(scene.crowd), 0);
}

/*
A bullet that nothing stops, through a crowd: who is on its way after the pushes is hit, and nobody else.
Returns how many are wrong, from the places at the end of the tick: a bullet flies after the pushes and moves nobody.
*/
static int	wrong_hits(t_scene *scene, glm::vec2 from, glm::vec2 dir, int *hits)
{
	std::map<uint32_t, float>	before;
	t_shot						shot = make_shot(from, dir, 0.125f);
	int							wrong = 0;

	for (const t_walker &walker : gpu_walkers(scene->crowd))
		before[walker.birth] = walker.hp;
	shot.pierce = {10000, 10000, 100};
	ecs_send_shot(scene->ecs, &shot);
	tick_at(scene->ecs, FAR_PLAYER);
	const float	yaw = atan2f(shot.dir.x, shot.dir.y);
	dir = glm::vec2(sinf(yaw), cosf(yaw));
	for (const t_walker &walker : gpu_walkers(scene->crowd))
	{
		const glm::vec2	way = walker.pos - from;
		const float		along = glm::dot(way, dir), side = std::abs(way.x * dir.y - way.y * dir.x), touch = walker.radius + 0.1f;
		const float		hp = before.count(walker.birth) ? before[walker.birth] : scene->ecs->settings.walker_health;
		const bool		hit = walker.hp < hp;

		*hits += hit;
		/* only the ones that are clearly on its way, or clearly not */
		if (side < touch - 0.01f && along > touch && along < shot.range - touch)
			wrong += !hit;
		else if (side > touch + 0.01f)
			wrong += hit;
	}
	return wrong;
}

TEST(gpu_bullets_in_a_crowd)
{
	t_scene	scene;
	t_dice	dices(4);
	int		wrong = 0, hits = 0;

	scene_make(&scene, glm::vec2(0), 60);
	scene.ecs->settings.walker_health = 1000;
	ecs_spawn_walkers(scene.ecs, 3000, glm::vec2(0), 35);
	scene_start(&scene, {3000, 8, {}});
	for (int tick = 0; tick < 100; tick++)
	{
		const float angle = dice(&dices, 0, 6.28f);
		wrong += wrong_hits(&scene, glm::vec2(dice(&dices, -20, 20), dice(&dices, -20, 20)), glm::vec2(std::cos(angle), std::sin(angle)), &hits);
	}
	test_log("%d hits", hits);
	CHECK_GT(hits, 1500);
	CHECK_EQ(wrong, 0);
}

/* 200 walkers at the same place: in one tick the pushes take them blocks away from their cell of the grid */
TEST(gpu_bullets_after_a_big_push)
{
	t_scene	scene;
	int		wrong = 0, hits = 0;

	scene_make(&scene, glm::vec2(0), 60);
	scene.ecs->settings.walker_health = 1000;
	scene_start(&scene);
	for (int i = 0; i < 5; i++)
	{
		ecs_send_walkers(scene.ecs, 200, glm::vec2(0.5f), 0);
		wrong += wrong_hits(&scene, glm::vec2(-15.5f, 2.6f), glm::vec2(1, 0.001f), &hits);
		ecs_send_clear(scene.ecs);
		tick_at(scene.ecs, FAR_PLAYER);
		tick_at(scene.ecs, FAR_PLAYER);
	}
	test_log("%d hits, %d wrong", hits, wrong);
	CHECK_EQ(wrong, 0);
}

/* What is hidden behind a stone, and exactly in the 4 directions: one of the two numbers of the direction is 0 */
static void	check_shot_at_a_stone(glm::vec2 dir, glm::ivec2 side)
{
	t_twins twins;

	for (t_scene *scene : {&twins.cpu, &twins.gpu})
	{
		scene_make(scene, glm::vec2(0), 60);
		/* 10 blocks away the stone that stops it, and nearer two stones on each side of the way that do not */
		land_set(&scene->land, (int)dir.x * 10, (int)dir.y * 10, true);
		land_set(&scene->land, (int)dir.x * 5 + side.x, (int)dir.y * 5 + side.y, true);
		land_set(&scene->land, (int)dir.x * 6 - side.x, (int)dir.y * 6 - side.y, true);
	}
	scene_start(&twins.gpu);
	const t_shot shot = make_shot(glm::vec2(0.5f), dir, 1);
	ecs_send_shot(twins.cpu.ecs, &shot);
	ecs_send_shot(twins.gpu.ecs, &shot);
	for (int tick = 0; tick < 3; tick++)
		twins_tick(&twins);
	const t_snapshot *cpu = snapshot_of(twins.cpu.ecs), *gpu = snapshot_of(twins.gpu.ecs);
	REQUIRE(cpu->impact_count == 1);
	CHECK_NEAR(glm::distance(cpu->impacts[0].pos, glm::vec2(0.5f)), 9.5, 0.51);
	CHECK_EQ(gpu->impact_count, 1);
	CHECK_NEAR(glm::distance(cpu->impacts[0].pos, gpu->impacts[0].pos), 0, 0.01);
}

TEST(gpu_bullets_straight)
{
	check_shot_at_a_stone(glm::vec2(1, 0), glm::ivec2(0, 1));
	check_shot_at_a_stone(glm::vec2(-1, 0), glm::ivec2(0, 1));
	check_shot_at_a_stone(glm::vec2(0, -1), glm::ivec2(1, 0));
}

TEST(gpu_bullets_straight_to_y)
{
	check_shot_at_a_stone(glm::vec2(0, 1), glm::ivec2(1, 0));
}

/* hp and damage are integers of 1/1024 on the GPU, their parameters have no limit */
static int	alive_after_a_shot(t_scene *scene, float health, float damage)
{
	scene->ecs->settings.walker_health = health;
	ecs_send_walkers(scene->ecs, 1, glm::vec2(5.5f, 0.5f), 0);
	tick_at(scene->ecs, FAR_PLAYER);
	const t_shot shot = make_shot(glm::vec2(0.5f), glm::vec2(1, 0), damage);
	if (damage > 0)
		ecs_send_shot(scene->ecs, &shot);
	tick_at(scene->ecs, FAR_PLAYER);
	const int alive = scene->crowd ? gpu_count(scene->crowd) : ecs_count(scene->ecs, COMP_CHASE);
	ecs_send_clear(scene->ecs);
	tick_at(scene->ecs, FAR_PLAYER);
	return alive;
}

static void	health_scenes(t_twins *twins)
{
	for (t_scene *scene : {&twins->cpu, &twins->gpu})
	{
		scene_make(scene, glm::vec2(0), 60);
		scene->ecs->settings.walker_speed = glm::vec2(0);
	}
	scene_start(&twins->gpu);
}

TEST(gpu_health_and_damage)
{
	t_twins twins;

	health_scenes(&twins);
	for (const glm::vec2 one : {glm::vec2(100, 99), glm::vec2(100, 100), glm::vec2(100, 101), glm::vec2(0.5f, 0.25f), glm::vec2(1e6f, 9e5f)})
		CHECK_EQ(alive_after_a_shot(&twins.gpu, one.x, one.y), alive_after_a_shot(&twins.cpu, one.x, one.y));
}

TEST(gpu_health_of_millions)
{
	t_twins twins;

	health_scenes(&twins);
	REQUIRE(alive_after_a_shot(&twins.cpu, 3e6f, 0) == 1);
	CHECK_EQ(alive_after_a_shot(&twins.gpu, 3e6f, 0), 1);
}

/* NVIDIA stops at the biggest int. GLSL does not promise it */
TEST(gpu_damage_of_millions)
{
	t_twins twins;

	health_scenes(&twins);
	for (const float damage : {3e6f, 5e6f, 1e9f})
	{
		REQUIRE(alive_after_a_shot(&twins.cpu, 100, damage) == 0);
		CHECK_EQ(alive_after_a_shot(&twins.gpu, 100, damage), 0);
	}
}

TEST(gpu_two_bombs_of_millions)
{
	t_twins twins;

	twins_make(&twins, 5, 1.5f, 1000);
	for (t_scene *scene : {&twins.cpu, &twins.gpu})
	{
		scene->ecs->settings.bomb_damage = 1e8f;
		ecs_send_bomb(scene->ecs, glm::vec2(0));
		ecs_send_bomb(scene->ecs, glm::vec2(0.2f));
	}
	twins_tick(&twins);
	CHECK_EQ(gpu_count(twins.gpu.crowd), ecs_count(twins.cpu.ecs, COMP_CHASE));
}

TEST(gpu_health_of_nearly_nothing)
{
	t_twins twins;

	health_scenes(&twins);
	twins.cpu.ecs->settings.walker_runners = twins.gpu.ecs->settings.walker_runners = 100;
	REQUIRE(alive_after_a_shot(&twins.cpu, 0.001f, 0) == 1);
	CHECK_EQ(alive_after_a_shot(&twins.gpu, 0.001f, 0), 1);
}

/*** Bombs ***/

TEST(gpu_bombs_hurt_the_same_as_the_cpu)
{
	t_twins	twins;
	t_dice	dices(11);
	int		wrong = 0;

	twins_make(&twins, 40, 1.4f, 150);
	for (t_scene *scene : {&twins.cpu, &twins.gpu})
	{
		scene->ecs->settings.bomb_push = 0;			// nobody touches anybody
		scene->ecs->settings.bomb_blast = {3.5f, 8, 3};
	}
	for (int tick = 0; tick < 40; tick++)
	{
		if (tick == 20)
			for (t_scene *scene : {&twins.cpu, &twins.gpu})
				scene->ecs->settings.bomb_blast = {6, 0, 1};
		for (int i = 0; i < tick % 9; i++)			// 0 to 8: all done in the same tick
		{
			const glm::vec2 pos(dice(&dices, -28, 28), dice(&dices, -28, 28));
			ecs_send_bomb(twins.cpu.ecs, pos);
			ecs_send_bomb(twins.gpu.ecs, pos);
		}
		twins_tick(&twins);
		wrong += twins_differences(&twins, 0.02f);
	}
	twins_tick(&twins);
	CHECK_EQ(wrong, 0);
	CHECK_GT(twins.cpu.ecs->death_count, 500);
	CHECK_GT(ecs_count(twins.cpu.ecs, COMP_CHASE), 100);
	CHECK_EQ(twins.gpu.ecs->death_count, twins.cpu.ecs->death_count);
}

/* the last ones hurt later, but all of them do */
TEST(gpu_bombs_more_than_a_tick_takes)
{
	t_twins twins;

	twins_make(&twins, 30, 1.4f, 5000);
	for (t_scene *scene : {&twins.cpu, &twins.gpu})
	{
		scene->ecs->settings.bomb_push = 0;
		for (int i = 0; i < 50; i++)
			ecs_send_bomb(scene->ecs, glm::vec2(i % 10 - 5, i / 10 - 2) * 3.0f + 0.5f);
	}
	for (int tick = 0; tick < 7; tick++)		// 50 bombs, 8 in a tick
	{
		CHECK_GT(twins_differences(&twins, 0.02f) + (tick == 0), 0);
		twins_tick(&twins);
	}
	CHECK_EQ(twins_differences(&twins, 0.06f), 0);
	CHECK_EQ(snapshot_of(twins.gpu.ecs)->explosion_count, 50);
}

/* Thrown in the same direction, with the same speed. One tick: then they would walk back or touch the others */
TEST(gpu_bombs_throw_the_same_as_the_cpu)
{
	t_twins twins;

	twins_make(&twins, 30, 1.4f, 5000);
	for (t_scene *scene : {&twins.cpu, &twins.gpu})
		for (int i = 0; i < 4; i++)
			ecs_send_bomb(scene->ecs, glm::vec2(i % 2, i / 2) * 20.0f - 9.7f);
	twins_tick(&twins);
	CHECK_EQ(twins_differences(&twins, 0.02f), 0);
	int thrown = 0;
	for (const t_walker &walker : gpu_walkers(twins.gpu.crowd))
		thrown += glm::length(walker.v) > 3;
	CHECK_GT(thrown, 50);
}

/*** Events ***/

typedef std::tuple<float, float, float>	t_place;		// x, y, scale

/* Each death comes back once, delay ticks later, with the place and the size of who died */
static void	check_deaths(int delay)
{
	t_twins							twins;
	t_dice							dices(5);
	std::vector<std::vector<t_place>>	dead;		// of each tick, from the buffers
	std::map<uint32_t, t_walker>	alive;
	int								seen = 0, wrong = 0;

	twins_make(&twins, 40, 1.5f, 1, delay);
	t_scene *scene = &twins.gpu;
	scene->ecs->settings.bomb_damage = 1e5f;
	for (const t_walker &walker : gpu_walkers(scene->crowd))
		alive[walker.birth] = walker;
	for (int tick = 0; tick < 40; tick++)
	{
		for (int i = 0; i < 4 && tick < 35; i++)
		{
			t_shot shot = make_shot(glm::vec2(dice(&dices, -29, 29), dice(&dices, -29, 29)), glm::vec2(1, dice(&dices, -1, 1)), 10);
			shot.pierce = {3, 3, 100};
			ecs_send_shot(scene->ecs, &shot);
		}
		if (tick % 4 == 1 && tick < 35)
			ecs_send_bomb(scene->ecs, glm::vec2(dice(&dices, -29, 29), dice(&dices, -29, 29)));
		tick_at(scene->ecs, FAR_PLAYER);

		std::map<uint32_t, t_walker> now;
		for (const t_walker &walker : gpu_walkers(scene->crowd))
			now[walker.birth] = walker;
		std::vector<t_place> gone;
		for (const auto &one : alive)
			if (!now.count(one.first))
				gone.push_back({one.second.pos.x, one.second.pos.y, one.second.radius / WALKER_RADIUS});
		alive = now;
		dead.push_back(gone);

		const t_snapshot		*snapshot = snapshot_of(scene->ecs);
		std::vector<t_place>	given;
		ECS_EACH_NEW(snapshot, death, ECS_MAX_DEATHS, seen, i)
			given.push_back({snapshot->deaths[i].pos.x, snapshot->deaths[i].pos.y, snapshot->deaths[i].scale});
		seen = snapshot->death_count;
		std::vector<t_place> expected = tick >= delay ? dead[tick - delay] : std::vector<t_place>();
		std::sort(given.begin(), given.end());
		std::sort(expected.begin(), expected.end());
		wrong += given != expected;
	}
	test_log("delay %d: %d deaths", delay, seen);
	CHECK_EQ(wrong, 0);
	CHECK_GT(seen, 300);
	CHECK_EQ(seen, 1600 - (int)alive.size());
}

TEST(gpu_deaths_given_once_delay_1)
{
	check_deaths(1);
}

TEST(gpu_deaths_given_once_delay_2)
{
	check_deaths(2);
}

TEST(gpu_deaths_given_once_delay_3)
{
	check_deaths(3);
}

/* 1600 at once, and only 512 have a place in the list */
static void	kill_everybody(t_twins *twins, int delay)
{
	twins_make(twins, 40, 1.5f, 1, delay);
	for (t_scene *scene : {&twins->cpu, &twins->gpu})
	{
		scene->ecs->settings.bomb_blast = {60, 0, 1};
		scene->ecs->settings.bomb_damage = 1e4f;
		ecs_send_bomb(scene->ecs, glm::vec2(0));
	}
	for (int tick = 0; tick <= delay; tick++)
		twins_tick(twins);
	REQUIRE(twins->cpu.ecs->death_count == 1600);
	CHECK_EQ(gpu_count(twins->gpu.crowd), 0);
	CHECK_EQ(gpu_crowd_alive(twins->gpu.crowd), 0);
}

TEST(gpu_deaths_more_than_the_list_count)
{
	t_twins twins;

	kill_everybody(&twins, 1);
	CHECK_EQ(snapshot_of(twins.gpu.ecs)->death_count, snapshot_of(twins.cpu.ecs)->death_count);
}

/* the 512 that are given must be real ones: this place, and the size of who was there */
TEST(gpu_deaths_more_than_the_list)
{
	for (int round = 0; round < 3; round++)
	{
		t_twins				twins;
		std::set<t_place>	places, given;
		int					invented = 0;

		twins_make(&twins, 40, 1.5f, 1);
		for (const t_walker &walker : gpu_walkers(twins.gpu.crowd))
			places.insert({walker.pos.x, walker.pos.y, walker.radius / WALKER_RADIUS});
		twins.gpu.ecs->settings.bomb_blast = {60, 0, 1};
		twins.gpu.ecs->settings.bomb_damage = 1e4f;
		ecs_send_bomb(twins.gpu.ecs, glm::vec2(0));
		tick_at(twins.gpu.ecs, FAR_PLAYER);
		tick_at(twins.gpu.ecs, FAR_PLAYER);
		const t_snapshot *snapshot = snapshot_of(twins.gpu.ecs);
		for (const t_death &death : snapshot->deaths)
		{
			const t_place place(death.pos.x, death.pos.y, death.scale);
			given.insert(place);
			invented += !places.count(place);
		}
		CHECK_EQ(invented, 0);
		CHECK_EQ(given.size(), (size_t)ECS_MAX_DEATHS);
	}
}

TEST(gpu_impacts_more_than_the_list)
{
	t_twins twins;

	twins_make(&twins, 2, 1.5f, 1);
	for (t_scene *scene : {&twins.cpu, &twins.gpu})
	{
		t_shot shot = make_shot(glm::vec2(20.5f), glm::vec2(1, 0.2f), 1);
		shot.bullets = 300;
		land_set(&scene->land, 25, 21, true);
		ecs_send_shot(scene->ecs, &shot);
	}
	for (int tick = 0; tick < 3; tick++)
		twins_tick(&twins);
	REQUIRE(twins.cpu.ecs->impact_count == 300);
	CHECK_EQ(snapshot_of(twins.gpu.ecs)->impact_count, 300);
}

/*** Attacks ***/

/* The player goes from one to the other: some begin an attack and find nobody. The same blows, delay ticks later */
static void	check_blows(int delay)
{
	t_twins					twins;
	std::vector<uint32_t>	blows(1, 0);
	int						wrong = 0;

	twins_make(&twins, 20, 1.45f, 1, delay);
	twins.cpu.ecs->settings.walker_damage = twins.gpu.ecs->settings.walker_damage = 5;
	for (int tick = 1; tick <= 300; tick++)
	{
		/* in the middle of 4 walkers, too far to be touched */
		const glm::vec2 player = glm::vec2((tick / 17) % 5, (tick / 31) % 3) * 1.45f;
		twins_tick(&twins, player);
		blows.push_back(twins.cpu.ecs->blows);
		wrong += snapshot_of(twins.gpu.ecs)->blows != blows[std::max(0, tick - delay)];
	}
	test_log("delay %d: %.2f blows", delay, blows.back() / (double)BLOW_UNIT);
	CHECK_GT(blows.back(), 20u * BLOW_UNIT);
	CHECK_EQ(wrong, 0);
	CHECK_EQ(twins_differences(&twins, 0.01f), 0);
}

TEST(gpu_blows_the_same_as_the_cpu)
{
	check_blows(1);
	check_blows(2);
	check_blows(3);
}

TEST(gpu_no_blow_without_damage)
{
	t_twins twins;

	twins_make(&twins, 20, 1.45f, 1);
	for (int tick = 0; tick < 50; tick++)
		twins_tick(&twins, glm::vec2(0));
	CHECK_EQ(twins.gpu.ecs->blows, 0u);
	for (const t_gpu_pose &pose : gpu_crowd_read<t_gpu_pose>(twins.gpu.crowd, BUF_POSE, 400))
		CHECK((pose.looks >> 24) == 85);			// the arms
}

/*** Puddles ***/

static int	flat_poses(const t_gpu_crowd *crowd)
{
	const int	first = crowd->tick.first_spit;
	const auto	poses = gpu_crowd_read<t_gpu_pose>(crowd, BUF_POSE, first + GPU_CROWD_MAX_SPITS);
	int			count = 0;

	for (int i = first; i < (int)poses.size(); i++)
		count += (poses[i].looks & 255) == 255;			// the swing of a puddle is 1
	return count;
}

/* The player walks, so most of the spits miss: the same puddles, that hurt in the same ticks */
TEST(gpu_puddles_as_the_cpu)
{
	t_twins		twins;
	uint32_t	before = 0;
	int			most = 0, wrong = 0;

	twins_make(&twins, 20, 1.5f, 100);
	for (t_scene *scene : {&twins.cpu, &twins.gpu})
	{
		scene->ecs->settings.spitters = 100;
		scene->ecs->settings.spit_every = 2;
		scene->ecs->settings.puddle_time = 3;
	}
	for (int tick = 0; tick < 200; tick++)
	{
		int puddles = 0;

		/* it comes back on its way, into the puddles */
		const float turn = std::sin(tick * 0.06f);
		twins_tick(&twins, 5.0f * glm::vec2(std::cos(turn), std::sin(turn)));
		ECS_EACH(twins.cpu.ecs, id, COMP_SPIT)
			puddles += twins.cpu.ecs->bullet[id].range < 0;
		wrong += puddles != flat_poses(twins.gpu.crowd);
		wrong += twins.gpu.ecs->puddle_hits != before;		// it is one tick late
		before = twins.cpu.ecs->puddle_hits;
		most = std::max(most, puddles);
	}
	test_log("%d puddles at most, %u ticks in one", most, before);
	CHECK_GT(most, 200);
	CHECK_GT(before, 20u);
	CHECK_EQ(wrong, 0);
}

/* More walkers on the way than what a bullet finds at once: it must go through all of them, once */
TEST(gpu_bullets_through_a_long_line)
{
	t_scene	scene;
	t_shot	shot = make_shot(glm::vec2(0.5f), glm::vec2(1, 0), 1);

	scene_make(&scene, glm::vec2(0), 60);
	scene.ecs->settings.walker_health = 100;
	scene.ecs->settings.walker_speed = glm::vec2(0);
	scene_start(&scene);
	for (int i = 0; i < 40; i++)
		ecs_send_walkers(scene.ecs, 1, glm::vec2(2.5f + i * 0.9f, 0.5f), 0);
	for (int tick = 0; tick < 4; tick++)			// 16 orders in a tick
		tick_at(scene.ecs, FAR_PLAYER);
	shot.pierce = {10000, 10000, 100};
	ecs_send_shot(scene.ecs, &shot);
	tick_at(scene.ecs, FAR_PLAYER);
	tick_at(scene.ecs, FAR_PLAYER);
	int hit = 0;
	for (const t_walker &walker : gpu_walkers(scene.crowd))
		hit += std::abs(walker.hp - 99) < 0.01f;
	CHECK_EQ(hit, 40);
}

/*** Walkers that explode ***/

/* A chain through 3,600 walkers. Whoever is close enough dies, so nobody moves and both sides stay the same */
TEST(gpu_bursts_chain_as_the_cpu)
{
	for (int exploders : {100, 60})
	{
		t_twins	twins;
		int		wrong = 0, before = 0;

		twins_make(&twins, 60, 1.5f, 0.2f);
		for (t_scene *scene : {&twins.cpu, &twins.gpu})
		{
			scene->ecs->settings.exploders = exploders;
			ecs_send_bomb(scene->ecs, glm::vec2(0.5f));
		}
		for (int tick = 0; tick < 70; tick++)
		{
			twins_tick(&twins, glm::vec2(5.5f, 3.5f));
			wrong += twins.gpu.ecs->death_count != before;		// it is one tick late
			before = twins.cpu.ecs->death_count;
			if (tick % 10 == 9)
				wrong += twins_differences(&twins, 0.01f);
		}
		test_log("%d%%: %d died", exploders, before);
		CHECK_EQ(wrong, 0);
		CHECK_GT(before, exploders == 100 ? 3500 : 300);
		CHECK_GT(twins.cpu.ecs->burst_hits, 0u);
		CHECK_NEAR(twins.gpu.ecs->burst_hits, twins.cpu.ecs->burst_hits, 5);
	}
}

/* What a burst does to the ones that live, one tick later */
TEST(gpu_bursts_hurt_and_push_as_the_cpu)
{
	t_twins	twins;
	t_shot	shot = make_shot(glm::vec2(-14.5f, 0.5f), glm::vec2(1, 0), 100000);

	twins_make(&twins, 30, 1.0f, 1000);
	shot.pierce = {100, 100, 100};
	for (t_scene *scene : {&twins.cpu, &twins.gpu})
		scene->ecs->settings.exploders = 40;
	twins_tick(&twins);
	for (t_scene *scene : {&twins.cpu, &twins.gpu})
		ecs_send_shot(scene->ecs, &shot);
	twins_tick(&twins);
	const int before = ecs_count(twins.cpu.ecs, COMP_CHASE);
	CHECK_LT(before, 890);
	twins_tick(&twins);
	int hurt = 0;
	ECS_EACH(twins.cpu.ecs, id, COMP_CHASE)
		hurt += twins.cpu.ecs->health[id].hurt_time > 0;
	CHECK_GT(hurt, 40);
	CHECK_EQ(twins_differences(&twins, 0.05f), 0);
}

TEST(gpu_bursts_forgotten_at_a_clear)
{
	t_scene	scene;
	t_shot	shot = make_shot(glm::vec2(0.5f), glm::vec2(1, 0), 1000);

	scene_make(&scene, glm::vec2(0), 60);
	scene.ecs->settings.walker_health = 1;
	scene.ecs->settings.walker_speed = glm::vec2(0);
	scene.ecs->settings.exploders = 100;
	scene_start(&scene);
	ecs_send_walkers(scene.ecs, 1, glm::vec2(5.5f, 0.5f), 0);
	tick_at(scene.ecs, FAR_PLAYER);
	ecs_send_shot(scene.ecs, &shot);
	tick_at(scene.ecs, FAR_PLAYER);
	CHECK_EQ(gpu_count(scene.crowd), 0);
	ecs_send_clear(scene.ecs);
	ecs_send_walkers(scene.ecs, 1, glm::vec2(5.0f, 0.5f), 0);
	for (int tick = 0; tick < 3; tick++)
		tick_at(scene.ecs, FAR_PLAYER);
	CHECK_EQ(gpu_count(scene.crowd), 1);
}

/*** Two camps ***/

static int	fight_of(t_twins *twins, int rivals, int *died)
{
	int wrong = 0;

	*died = 0;
	for (t_scene *scene : {&twins->cpu, &twins->gpu})
	{
		scene->ecs->settings.rivals = rivals;
		scene->ecs->settings.rival_damage = 10;
	}
	for (int tick = 0; tick < 60; tick++)
	{
		twins_tick(twins);
		wrong += twins->gpu.ecs->death_count != *died;		// it is one tick late
		*died = twins->cpu.ecs->death_count;
		if (tick % 10 == 9)
			wrong += twins_differences(twins, 0.05f);
	}
	return wrong;
}

/*
3,600 walkers of one size that stand in reach of each other. The bodies do not touch, so nobody moves: the pushes are not the
same on both sides, see docs/gpu.md
*/
TEST(gpu_rivals_fight_as_the_cpu)
{
	const struct { int rivals, brutes; float gap, health; int healers; }	crowds[] = {{50, 0, 0.72f, 20, 0}, {10, 0, 0.72f, 20, 0}, {50, 100, 0.92f, 4, 0},
		{50, 0, 0.72f, 20, 20}, {50, 100, 0.92f, 4, 40}};

	for (const auto &crowd : crowds)
	{
		t_twins	twins;
		int		died;

		twins_make(&twins, 60, crowd.gap, crowd.health, 1, 0, crowd.brutes);
		for (t_scene *scene : {&twins.cpu, &twins.gpu})
			scene->ecs->settings.healers = crowd.healers;
		CHECK_EQ(fight_of(&twins, crowd.rivals, &died), 0);
		test_log("%d%% of rivals, %d%% of brutes, %d%% of healers: %d died", crowd.rivals, crowd.brutes, crowd.healers, died);
		CHECK_GT(died, 100);
	}
}

/* A brute next to a walker, many times: it hurts more than it is hurt */
TEST(gpu_rivals_of_two_sizes_as_the_cpu)
{
	t_twins	twins;
	int		died;

	for (t_scene *scene : {&twins.cpu, &twins.gpu})
	{
		scene_make(scene, glm::vec2(0), 100);
		scene->ecs->settings.walker_speed = glm::vec2(0);
		scene->ecs->settings.walker_health = 20;
		for (int i = 0; i < 400; i++)
		{
			scene->ecs->settings.walker_brutes = i % 2 * 100;
			ecs_spawn_walker(scene->ecs, glm::vec2(i / 40 * 3 - 15 + i % 2 * 0.82f, i % 40 / 2 * 3 - 30));
		}
	}
	scene_start(&twins.gpu);
	CHECK_EQ(fight_of(&twins, 50, &died), 0);
	test_log("%d walkers died", died);
	CHECK_GT(died, 50);
}

/* The camp goes to the display in the last bit of the phase, the healers in the one of the yaw */
TEST(gpu_rivals_are_seen)
{
	t_twins	twins;
	int		second = 0;

	twins_make(&twins, 10, 2, 100);
	twins.gpu.ecs->settings.rivals = 50;
	twins.gpu.ecs->settings.healers = 30;
	twins_tick(&twins);
	twins_tick(&twins);
	const auto poses = gpu_crowd_read<t_gpu_pose>(twins.gpu.crowd, BUF_POSE, 100);
	for (int id = 0; id < 100; id++)
	{
		const int camp = poses[id].angles >> 16 & 1;

		CHECK_EQ(camp | (int)(poses[id].angles & 1) << 1, clothes_of(&twins.gpu.ecs->settings, id));
		second += camp;
	}
	CHECK_EQ(second, 50);
}

/*** A hit stops them ***/

/* They walk to the player under the bullets and the bombs. Nobody touches another one: both sides stay the same */
TEST(gpu_stagger_as_the_cpu)
{
	t_twins	twins;
	int		wrong = 0;

	for (t_scene *scene : {&twins.cpu, &twins.gpu})
	{
		scene_make(scene, glm::vec2(0), 100);
		scene->ecs->settings.stagger_time = 0.4f;
		scene->ecs->settings.walker_damage = 1;
		scene->ecs->settings.walker_health = 10000;
		scene->ecs->settings.bomb_fuse = 0;
		scene->ecs->settings.walker_speed = glm::vec2(2);
		for (int i = 0; i < 40; i++)			// a line to the player
			ecs_spawn_walker(scene->ecs, glm::vec2(2.5f + i, 0.5f));
	}
	scene_start(&twins.gpu);
	t_shot shot = make_shot(glm::vec2(0.5f), glm::vec2(1, 0), 1);
	shot.pierce = {10000, 10000, 100};
	for (int tick = 0; tick < 40; tick++)
	{
		for (t_scene *scene : {&twins.cpu, &twins.gpu})
			if (tick % 13 == 0)
				ecs_send_shot(scene->ecs, &shot);
		twins_tick(&twins, glm::vec2(0.5f));
		wrong += twins_differences(&twins, 0.02f);
	}
	CHECK_EQ(wrong, 0);
	/* the light of the poses too */
	const auto			poses = gpu_crowd_read<t_gpu_pose>(twins.gpu.crowd, BUF_POSE, 40);
	const t_snapshot	*snapshot = snapshot_of(twins.cpu.ecs);
	int					lit = 0;
	for (int i = 0; i < 40; i++)
	{
		CHECK_NEAR(poses[i].looks >> 8 & 255, snapshot->curr[i].flash * 255, 1.01);
		lit += snapshot->curr[i].flash > 0;
	}
	CHECK_GT(lit, 20);
}

/*** The rivals look for each other ***/

/*
900 walkers of both camps, too far to touch until the end. Around 0, so on both sides of it.
Some of them start in a stone: both sides must count them before they get out of it
*/
TEST(gpu_hunt_as_the_cpu)
{
	t_twins	twins, peace;

	for (t_scene *scene : {&twins.cpu, &twins.gpu, &peace.cpu})
	{
		scene_make(scene, glm::vec2(0), 100);
		scene->ecs->settings.walker_speed = glm::vec2(2);
		scene->ecs->settings.rivals = 50;
		scene->ecs->settings.hunt_range = scene == &peace.cpu ? 0 : 6;
		for (int i = 0; i < 900; i++)
			ecs_spawn_walker(scene->ecs, (glm::vec2(i / 30, i % 30) - 14.5f) * 2.7f);
	}
	for (t_scene *scene : {&twins.cpu, &twins.gpu, &peace.cpu})
		land_stones(&scene->land, 0.1f, glm::vec2(0), 3);
	scene_start(&twins.gpu);
	for (int tick = 0; tick < 9; tick++)
	{
		twins_tick(&twins);
		tick_at(peace.cpu.ecs, FAR_PLAYER);
		CHECK_EQ(twins_differences(&twins, 0.01f), 0);
	}
	int others = 0;
	for (int id = 0; id < 900; id++)
		others += glm::distance(peace.cpu.ecs->position[id], twins.cpu.ecs->position[id]) > 0.3f;
	CHECK_GT(others, 600);			// they really go somewhere else
}

/*** The gas of the bombs ***/

/* 900 walkers too far from each other to touch, in the gas of a few bombs, between stones, while the window follows the player */
static void	check_poison(int wary)
{
	t_twins	twins;

	for (t_scene *scene : {&twins.cpu, &twins.gpu})
	{
		scene_make(scene, glm::vec2(0), 100);
		land_stones(&scene->land, 5, glm::vec2(0), 3);
		t_ecs_settings *settings = &scene->ecs->settings;
		settings->walker_speed = glm::vec2(1);
		settings->walker_health = 5;
		settings->bomb_fuse = settings->bomb_damage = settings->bomb_push = 0;
		settings->bomb_blast = {3, 0, 1};
		settings->poison_damage = 20;
		settings->wary = wary;
		for (int i = 0; i < 900; i++)
			ecs_spawn_walker(scene->ecs, (glm::vec2(i / 30, i % 30) - 14.5f) * 1.6f);
	}
	scene_start(&twins.gpu);
	for (int tick = 0; tick < 30; tick++)
	{
		if (tick % 8 == 0)
			for (t_scene *scene : {&twins.cpu, &twins.gpu})
				ecs_send_bomb(scene->ecs, glm::vec2(tick - 12, 12 - tick));
		twins_tick(&twins, FAR_PLAYER - glm::vec2(tick * 3, 0));
		CHECK_EQ(twins_differences(&twins, 0.01f), 0);
	}
	const int alive = ecs_count(twins.cpu.ecs, COMP_CHASE);
	CHECK_EQ(gpu_count(twins.gpu.crowd), alive);
	CHECK_GT(850, alive);				// it kills
	CHECK_GT(alive, 100);
}

TEST(gpu_poison_as_the_cpu)
{
	check_poison(0);
}

/* They feel the gas of the last tick, in a window that has moved since */
TEST(gpu_poison_wary_as_the_cpu)
{
	check_poison(60);
}
