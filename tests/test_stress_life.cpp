/*
Who lives, who dies, and what the display sees of it, in the middle of a war.
Nobody is lost, nobody is there twice. See docs/stress-tests.md.
*/
#include "framework/stress.hpp"

#include <algorithm>
#include <array>
#include <atomic>
#include <cmath>
#include <cstring>
#include <set>
#include <thread>

/*** A war: everything at once, always the same ***/

typedef struct s_war
{
	t_land	land;
	t_ecs	*ecs;
	t_dice	random;
	float	radius;
	int		tick;
	int		spawned;		// walkers, bombs: bullets are apart
	int		bullets;
}	t_war;

static void	war_start(t_war *war, int walkers)
{
	war->radius = std::sqrt((float)walkers) * 0.7f;
	war->random.seed(77);
	war->tick = 0;
	war->bullets = 0;
	land_make(&war->land, glm::vec2(0), (int)war->radius + 24, false);
	land_stones(&war->land, 5, glm::vec2(0), 3);
	war->ecs = land_ecs(&war->land, glm::vec2(0.5f));
	war->ecs->settings.bomb_fuse = 0.3f;		// several are there at once, and the short wars see some explode
	ecs_spawn_walkers(war->ecs, walkers, glm::vec2(0), war->radius);
	war->spawned = walkers;
}

/* the orders of a tick, then the tick */
static void	war_tick(t_war *war, int newcomers)
{
	t_ecs			*ecs = war->ecs;
	const float		turn = war->tick * 0.37f;
	const glm::vec2	player = 0.5f + 2.0f * glm::vec2(std::cos(war->tick * 0.1f), std::sin(war->tick * 0.1f));
	const t_shot	shot = {player, glm::vec2(std::cos(turn), std::sin(turn)), 8, 0.3f, 90, 30, 30, glm::vec3(0), {1, 2, 75}};

	ecs_set_player(ecs, player);
	CHECK(ecs_send_shot(ecs, &shot));
	war->bullets += 8;
	if (war->tick % 7 == 0)
	{
		CHECK(ecs_send_bomb(ecs, glm::vec2(dice(&war->random, -1, 1), dice(&war->random, -1, 1)) * war->radius * 0.7f));
		war->spawned++;
	}
	if (newcomers > 0)
		CHECK(ecs_send_walkers(ecs, newcomers, glm::vec2(0), war->radius));
	war->spawned += std::max(0, newcomers);
	ecs_tick(ecs);
	war->tick++;
}

/* bit by bit: -0 is not 0 */
static uint64_t	hash_bytes(uint64_t hash, const void *data, size_t size)
{
	for (size_t i = 0; i < size; i++)
		hash = (hash ^ ((const unsigned char *)data)[i]) * 1099511628211u;
	return hash;
}

/* everything that can be seen of the living */
static uint64_t	hash_ecs(const t_ecs *ecs)
{
	uint64_t hash = 14695981039346656037u;

	ECS_EACH(ecs, id, COMP_POSITION)
	{
		hash = hash_bytes(hash, &id, sizeof(id));
		hash = hash_bytes(hash, &ecs->position[id], sizeof(glm::vec2));
		hash = hash_bytes(hash, &ecs->velocity[id].v, sizeof(glm::vec2));
		hash = hash_bytes(hash, &ecs->rotation[id].yaw, sizeof(float));
		hash = hash_bytes(hash, &ecs->render[id].phase, sizeof(float));
		hash = hash_bytes(hash, &ecs->health[id].hp, sizeof(float));
	}
	hash = hash_bytes(hash, &ecs->death_count, sizeof(int));
	hash = hash_bytes(hash, &ecs->impact_count, sizeof(int));
	return hash_bytes(hash, &ecs->explosion_count, sizeof(int));
}

static const t_snapshot	*read_snapshot(t_ecs *ecs)
{
	float blend;

	return ecs_read_snapshot(ecs, &blend);
}

/*
The same war twice. The first one is also watched: nobody in a wall, and the hash is taken on the way
to say when they stopped to be the same.
*/
static void	check_same_twice(int walkers, int ticks)
{
	std::vector<uint64_t>	hashes[2];
	int						misplaced = 0, deaths = 0;

	for (std::vector<uint64_t> &hash : hashes)
	{
		t_war war;

		war_start(&war, walkers);
		for (int tick = 0; tick < ticks; tick++)
		{
			war_tick(&war, walkers - ecs_count(war.ecs, COMP_CHASE));
			hash.push_back(hash_ecs(war.ecs));
			if (&hash == hashes)
				misplaced += count_misplaced(war.ecs, &war.land);
		}
		deaths = war.ecs->death_count;
		ecs_free(war.ecs);
	}
	const size_t same = std::mismatch(hashes[0].begin(), hashes[0].end(), hashes[1].begin()).first - hashes[0].begin();
	test_log("%d deaths, the same during %zu ticks of %d", deaths, same, ticks);
	CHECK_EQ(same, (size_t)ticks);
	CHECK_EQ(misplaced, 0);
	CHECK_GT(deaths, ticks);
}

/*
Every id is given once, whatever happened before: the empty places are filled until there is no more.
It ends the test, the ECS is full after it.
*/
static void	check_free_slots(t_ecs *ecs)
{
	std::set<int>	ids;

	for (int id = 0; id < ecs->end; id++)
		if (ecs->mask[id])
			ids.insert(id);
	const int alive = (int)ids.size();
	while (true)
	{
		const int id = ecs_spawn(ecs, COMP_POSITION, glm::vec2(0));

		if (id < 0)
			break;
		if (!ids.insert(id).second)
		{
			CHECK_EQ(id, -1);		// it was given twice
			break;
		}
	}
	test_log("%d alive, then %zu ids", alive, ids.size());
	CHECK_EQ((int)ids.size(), ECS_MAX_ENTITIES);
	CHECK_EQ(ecs_count(ecs, COMP_POSITION), ECS_MAX_ENTITIES);
}

/* what the display draws is what lives */
static void	check_models(t_ecs *ecs)
{
	const t_snapshot	*snapshot = read_snapshot(ecs);
	int					models[MODEL_COUNT] = {};

	for (int i = 0; i < snapshot->count; i++)
	{
		REQUIRE(snapshot->model[i] >= 0 && snapshot->model[i] < MODEL_COUNT);
		models[snapshot->model[i]]++;
	}
	CHECK_EQ(models[MODEL_WALKER], ecs_count(ecs, COMP_CHASE));
	CHECK_EQ(models[MODEL_BOMB], ecs_count(ecs, COMP_BOMB));
	CHECK_EQ(models[MODEL_BULLET], ecs_count(ecs, COMP_BULLET));
	CHECK_EQ(snapshot->death_count, ecs->death_count);
	CHECK_EQ(snapshot->explosion_count, ecs->explosion_count);
	CHECK_EQ(snapshot->impact_count, ecs->impact_count);
}

/*
prev and curr of an entity, together. An index of the snapshot is not an id, and the order is free:
the pairs are compared sorted.
*/
typedef std::array<float, 12>	t_moves;

static t_moves	make_moves(const t_pose *prev, const t_pose *curr)
{
	return {prev->pos.x, prev->pos.y, prev->yaw, prev->phase, prev->swing, prev->flash,
		curr->pos.x, curr->pos.y, curr->yaw, curr->phase, curr->swing, curr->flash};
}

static t_pose	walker_pose(const t_ecs *ecs, int id)
{
	t_pose pose = t_pose();

	pose.pos = ecs->position[id];
	pose.yaw = ecs->rotation[id].yaw;
	pose.phase = ecs->render[id].phase;
	pose.swing = ecs->render[id].swing;
	pose.flash = ecs->health[id].hurt_time > 0 ? 1 : 0;
	return pose;
}

/* prev is what curr was one tick before, for each walker, while the others die */
static void	check_snapshot_moves(int walkers, int ticks)
{
	t_war				war;
	std::vector<t_pose>	last(ECS_MAX_ENTITIES);
	std::vector<char>	known(ECS_MAX_ENTITIES);
	int					compared = 0, wrong = 0;

	war_start(&war, walkers);
	run_ticks(war.ecs, 1);			// who was in a stone jumped out: this one is not a move
	for (int tick = 0; tick < ticks; tick++)
	{
		std::vector<t_moves> expected, seen;

		ECS_EACH(war.ecs, id, COMP_CHASE)
		{
			last[id] = walker_pose(war.ecs, id);
			known[id] = 1;
		}
		war_tick(&war, 0);
		ECS_EACH(war.ecs, id, COMP_CHASE)
		{
			const t_pose now = walker_pose(war.ecs, id);
			REQUIRE(known[id]);
			expected.push_back(make_moves(&last[id], &now));
		}
		const t_snapshot *snapshot = read_snapshot(war.ecs);
		for (int i = 0; i < snapshot->count; i++)
			if (snapshot->model[i] == MODEL_WALKER)
				seen.push_back(make_moves(&snapshot->prev[i], &snapshot->curr[i]));
		std::sort(expected.begin(), expected.end());
		std::sort(seen.begin(), seen.end());
		wrong += expected != seen;
		compared += (int)seen.size();
	}
	test_log("%d moves compared, %d deaths", compared, war.ecs->death_count);
	CHECK_EQ(wrong, 0);
	CHECK_GT(war.ecs->death_count, 10);
	ecs_free(war.ecs);
}

/* one thread ticks as fast as it can, this one reads: what it reads is whole, and does not change while it looks at it */
static void	check_snapshot_reader(int walkers, int ticks)
{
	t_war				war;
	std::atomic<bool>	over(false);
	int					reads = 0, fresh = 0, wrong = 0, explosions = 0;
	auto				last_time = std::chrono::steady_clock::time_point();

	war_start(&war, walkers);
	run_ticks(war.ecs, 1);
	war.ecs->settings.bomb_fuse = 0;
	war.ecs->settings.walker_health = 1e9f;
	ECS_EACH(war.ecs, id, COMP_CHASE)
		war.ecs->health[id].hp = 1e9f;
	std::thread thread([&]
	{
		for (int tick = 0; tick < ticks; tick++)
			ecs_tick(war.ecs);
		over = true;
	});
	for (bool last = false; !last; reads++)
	{
		last = over;
		if (reads % 50 == 0)
			ecs_send_bomb(war.ecs, glm::vec2(5.5f));
		ecs_set_player(war.ecs, glm::vec2(reads % 10, 0));
		float				blend;
		const t_snapshot	*snapshot = ecs_read_snapshot(war.ecs, &blend);
		const uint64_t		hash = hash_bytes(1, snapshot->curr, sizeof(t_pose) * snapshot->count);
		int					alive = 0;

		for (int i = 0; i < snapshot->count; i++)
		{
			alive += snapshot->model[i] == MODEL_WALKER;
			/* a thrown walker does less than 2 blocks in a tick: more is somebody else */
			wrong += !(glm::length(snapshot->curr[i].pos - snapshot->prev[i].pos) < 3);
		}
		wrong += alive != walkers || !(blend >= 0 && blend <= 1);
		wrong += snapshot->time < last_time || snapshot->explosion_count < explosions;
		std::this_thread::yield();
		wrong += hash != hash_bytes(1, snapshot->curr, sizeof(t_pose) * snapshot->count);
		fresh += snapshot->time != last_time;
		last_time = snapshot->time;
		explosions = snapshot->explosion_count;
	}
	thread.join();
	test_log("%d reads, %d new snapshots, %d explosions", reads, fresh, explosions);
	CHECK_EQ(wrong, 0);
	CHECK_GT(fresh, 1);
	CHECK_EQ(read_snapshot(war.ecs)->explosion_count, war.ecs->explosion_count);
	ecs_free(war.ecs);
}


/*** Counts ***/

/* who came - who died = who is there, at each tick, and every event is seen once by who reads the snapshots */
TEST(stress_war_counts_everybody)
{
	t_war	war;
	int		bad = 0, seen_deaths = 0, seen_explosions = 0, seen_impacts = 0, walls = 0, removed = 0;
	int		deaths = 0, explosions = 0, impacts = 0;

	war_start(&war, 600);
	for (int tick = 0; tick < 1500; tick++)
	{
		/* some are taken away without dying: they are in no event */
		if (tick % 3 == 0)
			ECS_EACH(war.ecs, id, COMP_CHASE)
				if (id % 97 == tick % 97)
				{
					ecs_kill(war.ecs, id);
					ecs_kill(war.ecs, id);
					removed++;
				}
		war_tick(&war, tick % 4 ? 5 + tick % 3 : 0);
		const t_snapshot	*snapshot = read_snapshot(war.ecs);
		const int			alive = ecs_count(war.ecs, COMP_CHASE) + ecs_count(war.ecs, COMP_BOMB);

		bad += alive != war.spawned - removed - war.ecs->death_count - war.ecs->explosion_count;
		bad += snapshot->count != alive + ecs_count(war.ecs, COMP_BULLET);
		ECS_EACH_NEW(snapshot, death, ECS_MAX_DEATHS, seen_deaths, i)
		{
			const t_death *death = &snapshot->deaths[i];
			deaths++;
			bad += !(glm::length(death->pos) < 200) || !(glm::length(glm::vec2(death->velocity.x, death->velocity.z)) < 9.01f) || death->scale != 1;
		}
		ECS_EACH_NEW(snapshot, explosion, ECS_MAX_EXPLOSIONS, seen_explosions, i)
			explosions += snapshot->explosions[i].blast.radius > 0;
		ECS_EACH_NEW(snapshot, impact, ECS_MAX_IMPACTS, seen_impacts, i)
		{
			impacts++;
			walls += snapshot->impacts[i].wall;
		}
		seen_deaths = snapshot->death_count;
		seen_explosions = snapshot->explosion_count;
		seen_impacts = snapshot->impact_count;
		if (tick % 100 == 0)
			check_models(war.ecs);
	}
	test_log("%d came, %d removed, %d died, %d explosions, %d impacts with %d on walls",
		war.spawned, removed, deaths, explosions, impacts, walls);
	CHECK_EQ(bad, 0);
	CHECK_EQ(deaths, war.ecs->death_count);
	CHECK_EQ(explosions, war.ecs->explosion_count);
	CHECK_EQ(impacts, war.ecs->impact_count);
	CHECK_GT(deaths, 1000);
	CHECK_GT(explosions, 200);
	CHECK_GT(walls, 100);
	check_free_slots(war.ecs);
	ecs_free(war.ecs);
}

/* 4000 rounds: the places of the dead are used again, so the ids stay small */
TEST(stress_slots_are_used_again)
{
	t_land			land;
	t_dice			random(2);
	std::set<int>	alive;
	int				given_twice = 0, highest = 0;

	land_make(&land, glm::vec2(0), 32, true);
	t_ecs *ecs = land_ecs(&land, FAR_AWAY);
	for (int round = 0; round < 4000; round++)
	{
		for (int i = 0; i < 20; i++)
		{
			const int id = ecs_spawn(ecs, COMP_POSITION | COMP_RENDER, glm::vec2(i));
			given_twice += !alive.insert(id).second;
			highest = std::max(highest, id);
		}
		/* never more than 100 */
		for (auto it = alive.begin(); it != alive.end(); )
			if (alive.size() > 80 || random() % 4 == 0)
			{
				ecs_kill(ecs, *it);
				it = alive.erase(it);
			}
			else
				it++;
		ecs_tick(ecs);
		if (ecs_count(ecs, COMP_POSITION) != (int)alive.size())
			given_twice++;
	}
	test_log("80000 entities, the highest id is %d", highest);
	CHECK_EQ(given_twice, 0);
	CHECK_LT(highest, 100);
	check_free_slots(ecs);
	/* full: the orders do nothing bad, then everything can start again */
	const t_shot shot = {glm::vec2(0), glm::vec2(1, 0), 50, 0, 10, 10, 1, glm::vec3(0), {0, 0, 100}};
	ecs_send_walkers(ecs, 100, glm::vec2(0), 10);
	ecs_send_bomb(ecs, glm::vec2(0));
	ecs_send_shot(ecs, &shot);
	ecs_tick(ecs);
	CHECK_EQ(ecs_count(ecs, COMP_POSITION), ECS_MAX_ENTITIES);
	CHECK_EQ(ecs_count(ecs, COMP_CHASE), 0);
	ecs_send_clear(ecs);
	ecs_tick(ecs);
	CHECK_EQ(ecs_count(ecs, 0), ecs->end);				// mask 0: every empty slot
	CHECK_EQ(read_snapshot(ecs)->count, 0);
	CHECK_EQ(ecs->death_count, 0);
	check_free_slots(ecs);
	ecs_free(ecs);
}

/* a used slot keeps nothing of who was there */
TEST(stress_a_new_entity_is_new)
{
	t_land land;

	land_make(&land, glm::vec2(0), 32, true);
	t_ecs *ecs = land_ecs(&land, FAR_AWAY);
	for (int i = 0; i < 100; i++)
		ecs_spawn_walker(ecs, glm::vec2(i % 10, i / 10) * 0.5f);
	const int bomb = ecs_spawn_bomb(ecs, glm::vec2(2));
	ecs->bomb[bomb].fuse = 0.5f;
	run_ticks(ecs, 20);
	CHECK_GT(ecs->death_count, 50);
	ecs_send_clear(ecs);
	ecs_tick(ecs);
	for (int i = 0; i < 101; i++)
	{
		const glm::vec2	pos(i * 2, -20.5f);
		const int		id = ecs_spawn(ecs, COMP_POSITION | COMP_VELOCITY | COMP_COLLIDER | COMP_PUSH | COMP_HEALTH | COMP_RENDER, pos);

		CHECK_LT(id, 101);
		CHECK(ecs->velocity[id].v == glm::vec2(0) && ecs->health[id].hurt_time == 0 && ecs->render[id].phase == 0);
		CHECK(ecs->collider[id].squeeze == 0 && ecs->render[id].swing == 0 && ecs->rotation[id].yaw == 0);
		ecs->health[id].hp = 1;
	}
	ecs_tick(ecs);
	const t_snapshot *snapshot = read_snapshot(ecs);
	CHECK_EQ(snapshot->count, 101);
	for (int i = 0; i < snapshot->count; i++)
		CHECK(snapshot->prev[i].pos == snapshot->curr[i].pos && snapshot->curr[i].pos.y == -20.5f && snapshot->curr[i].flash == 0);
	ecs_free(ecs);
}

/* 64 orders in a tick, not one more, and none is lost, even from several threads */
TEST(stress_orders_are_all_done)
{
	t_land				land;
	std::atomic<int>	refused(0), over(0);

	land_make(&land, glm::vec2(0), 32, true);
	t_ecs *ecs = land_ecs(&land, FAR_AWAY);
	for (int i = 0; i < ECS_MAX_COMMANDS; i++)
		CHECK(ecs_send_walkers(ecs, 1 + i % 3, glm::vec2(0), 10));
	CHECK(!ecs_send_walkers(ecs, 1000, glm::vec2(0), 10));
	CHECK(!ecs_send_bomb(ecs, glm::vec2(0)));
	CHECK(!ecs_send_clear(ecs));
	ecs_tick(ecs);
	CHECK_EQ(ecs_count(ecs, COMP_CHASE), 127);
	CHECK_EQ(ecs_count(ecs, COMP_BOMB), 0);
	ecs_tick(ecs);
	CHECK_EQ(ecs_count(ecs, COMP_CHASE), 127);		// done once

	std::vector<std::thread> threads;
	for (int i = 0; i < 3; i++)
		threads.emplace_back([&]
		{
			for (int n = 0; n < 300; n++)
				while (!ecs_send_walkers(ecs, 1, glm::vec2(0), 30))
				{
					refused++;
					std::this_thread::yield();
				}
			over++;
		});
	while (over < 3)
		ecs_tick(ecs);
	for (std::thread &thread : threads)
		thread.join();
	ecs_tick(ecs);
	test_log("%d orders were refused before they were done", refused.load());
	CHECK_EQ(ecs_count(ecs, COMP_CHASE), 127 + 900);
	ecs_free(ecs);
}

/*** What the display sees ***/

TEST(stress_snapshots_follow_everybody)
{
	check_snapshot_moves(1000, 60);
}

TEST(stress_snapshots_read_during_the_ticks)
{
	check_snapshot_reader(800, 200);
}

/* the legs follow the speed: full in the open, and only as fast as it can really go in a box */
TEST(stress_animation_follows_the_speed)
{
	t_land land;

	land_make(&land, glm::vec2(0), 100, false);
	t_ecs		*ecs = land_ecs(&land, glm::vec2(90.5f, 0.5f));
	const float	turn = 2 * (float)M_PI;
	std::vector<int> runners;
	for (int i = 0; i < 20; i++)
	{
		runners.push_back(ecs_spawn_walker(ecs, glm::vec2(-60.5f, 2.0f * i - 20)));
		ecs->chase[runners[i]].speed = 0.5f + i * 0.25f;
	}
	/* in a box of its own size */
	const int closed = ecs_spawn_walker(ecs, glm::vec2(-70.5f, 0.5f));
	for (int x = -1; x <= 1; x++)
		for (int y = -1; y <= 1; y++)
			if (x || y)
				land_set(&land, -71 + x, y, true);
	const int still = spawn_standing(ecs, glm::vec2(-80.5f, 10.5f));
	run_ticks(ecs, 60);
	for (int tick = 0; tick < 30; tick++)
	{
		std::vector<float>	phases;
		std::vector<glm::vec2>	places;

		for (const int id : runners)
		{
			phases.push_back(ecs->render[id].phase);
			places.push_back(ecs->position[id]);
		}
		const float phase_closed = ecs->render[closed].phase, phase_still = ecs->render[still].phase;
		ecs_tick(ecs);
		for (size_t i = 0; i < runners.size(); i++)
		{
			const int	id = runners[i];
			const float	speed = glm::length(ecs->position[id] - places[i]) / ECS_DT;
			const float	step = std::remainder(ecs->render[id].phase - phases[i], turn);

			CHECK_NEAR(speed, ecs->chase[id].speed, 0.02);
			CHECK_NEAR(step, std::min(speed, 5.0f) * 4.2f * ECS_DT, 0.01);
			CHECK_NEAR(ecs->render[id].swing, std::min(1.0f, speed / 2.5f), 0.02);
		}
		CHECK_NEAR(std::remainder(ecs->render[closed].phase - phase_closed, turn),
			std::min(glm::length(ecs->velocity[closed].v), 5.0f) * 4.2f * ECS_DT, 0.01);
		CHECK_EQ(ecs->render[still].phase, phase_still);
	}
	CHECK_EQ(ecs->render[still].swing, 0);
	CHECK_LT(ecs->render[closed].swing, 0.9);			// it looks for a way out
	test_log("closed: swing %.3f", ecs->render[closed].swing);
	ecs_free(ecs);
}

/* a turn is 0.4 radian per tick at most, by the short side, and ends where it looks */
TEST(stress_walkers_turn_to_the_player)
{
	t_land land;

	land_make(&land, glm::vec2(0), 64, false);
	t_ecs *ecs = land_ecs(&land, glm::vec2(0.5f));
	for (int i = 0; i < 300; i++)
	{
		const float angle = i * 0.0209f;
		ecs->chase[ecs_spawn_walker(ecs, 0.5f + (30.0f + 5 * (i % 6)) * glm::vec2(std::cos(angle), std::sin(angle)))].speed = 0.01f;
	}
	for (int tick = 0; tick < 12; tick++)
	{
		const std::vector<t_rotation> before(ecs->rotation, ecs->rotation + ecs->end);

		ecs_tick(ecs);
		for (int id = 0; id < ecs->end; id++)
		{
			const float	asked = std::remainder(ecs->rotation[id].target - before[id].yaw, 2 * (float)M_PI);
			const float	done = std::remainder(ecs->rotation[id].yaw - before[id].yaw, 2 * (float)M_PI);

			CHECK_LT(std::fabs(done), 0.401);
			CHECK_NEAR(done, glm::clamp(asked, -0.4f, 0.4f), 0.001);
		}
	}
	for (int id = 0; id < ecs->end; id++)
	{
		const glm::vec2 look(std::sin(ecs->rotation[id].yaw), std::cos(ecs->rotation[id].yaw));
		CHECK_GT(glm::dot(look, glm::normalize(ecs->player - ecs->position[id])), 0.999);
	}
	ecs_free(ecs);
}

/* red when it is hit, and not for long. The others never */
TEST(stress_only_who_is_hurt_flashes)
{
	t_land	land;
	int		red[2] = {}, others = 0;

	land_make(&land, glm::vec2(0), 100, false);
	t_ecs *ecs = land_ecs(&land, FAR_AWAY);
	ecs->settings.walker_health = 1e9f;
	for (int i = 0; i < 400; i++)
		spawn_standing(ecs, glm::vec2(i % 20 - 10, i / 20 - 10) * 1.5f);
	const int		shot_one = spawn_standing(ecs, glm::vec2(60.5f, 0.5f));
	const int		bombed = spawn_standing(ecs, glm::vec2(0.5f, 60.5f));
	const t_shot	shot = {glm::vec2(55.5f, 0.5f), glm::vec2(1, 0), 1, 0, 200, 20, 1, glm::vec3(0), {0, 0, 100}};
	ecs_spawn_bullets(ecs, &shot);
	ecs->bomb[ecs_spawn_bomb(ecs, glm::vec2(1.5f, 60.5f))].fuse = 0;
	for (int tick = 0; tick < 12; tick++)
	{
		ecs_tick(ecs);
		const t_snapshot *snapshot = read_snapshot(ecs);
		for (int i = 0; i < snapshot->count; i++)
		{
			if (snapshot->model[i] != MODEL_WALKER || snapshot->curr[i].flash == 0)
				continue;
			if (snapshot->curr[i].pos == ecs->position[shot_one])
				red[0]++;
			else if (snapshot->curr[i].pos == ecs->position[bombed])
				red[1]++;
			else
				others++;
		}
	}
	test_log("red for %d ticks by a bullet, %d by a bomb", red[0], red[1]);
	CHECK_NEAR(red[0], 3, 1);		// 0.15 second
	CHECK_NEAR(red[1], 6, 1);		// 0.3 second
	CHECK_EQ(others, 0);
	ecs_free(ecs);
}

/* the bombs blink and swell, the bullets are at their height and leave from the gun */
TEST(stress_bombs_and_bullets_are_drawn)
{
	t_land	land;
	float	least = 1, most = 0;

	land_make(&land, glm::vec2(0), 100, false);
	t_ecs			*ecs = land_ecs(&land, FAR_AWAY);
	const t_shot	shot = {glm::vec2(-20.5f, 0.5f), glm::vec2(0, 1), 30, 0.2f, 20, 60, 1, glm::vec3(0.3f, 1.2f, -0.4f), {0, 0, 100}};
	ecs_spawn_bomb(ecs, glm::vec2(20.5f, 0.5f));
	ecs_spawn_bullets(ecs, &shot);
	for (int tick = 0; tick < 38; tick++)
	{
		ecs_tick(ecs);
		const t_snapshot *snapshot = read_snapshot(ecs);
		CHECK_EQ(snapshot->count, 31);
		for (int i = 0; i < snapshot->count; i++)
		{
			const t_pose *prev = &snapshot->prev[i], *curr = &snapshot->curr[i];

			if (snapshot->model[i] == MODEL_BOMB)
			{
				least = std::min(least, curr->flash);
				most = std::max(most, curr->flash);
				CHECK(curr->scale >= 1 && curr->scale <= 1.0601f);
				CHECK_EQ(curr->pos, glm::vec2(20.5f, 0.5f));
				continue;
			}
			CHECK_EQ(curr->height, BULLET_HEIGHT);
			if (tick == 0)
			{
				CHECK_EQ(prev->height, 1.2f);
				CHECK_NEAR(glm::length(prev->pos - glm::vec2(-20.2f, 0.1f)), 0, 0.001);
			}
			else
			{
				CHECK_EQ(prev->height, BULLET_HEIGHT);
				CHECK_NEAR(glm::length(curr->pos - prev->pos), 1, 0.001);
				CHECK_NEAR(std::remainder(std::atan2(curr->pos.x - prev->pos.x, curr->pos.y - prev->pos.y) - curr->yaw, 2 * (float)M_PI), 0, 0.001);
			}
		}
	}
	CHECK_LT(least, 0.2);
	CHECK_GT(most, 0.6);
	ecs_free(ecs);
}

/*** Always the same ***/

TEST(stress_same_war_twice)
{
	check_same_twice(1500, 120);
}


TEST(stress_many_same_war_twice)
{
	check_same_twice(20000, 20);
}

TEST(stress_many_snapshots)
{
	check_snapshot_moves(20000, 8);
	check_snapshot_reader(20000, 10);
}

/* everybody dies in one tick, comes back in the next one, 5 times */
TEST(stress_many_die_at_once)
{
	const int	count = 24000;
	t_land		land;

	land_make(&land, glm::vec2(0), 120, false);
	t_ecs *ecs = land_ecs(&land, glm::vec2(0.5f));
	for (int round = 1; round <= 5; round++)
	{
		ecs_send_walkers(ecs, count, glm::vec2(0), 110);
		ecs_tick(ecs);
		CHECK_EQ(ecs_count(ecs, COMP_CHASE), count);
		CHECK_EQ(read_snapshot(ecs)->count, count);
		const int bomb = ecs_spawn_bomb(ecs, glm::vec2(0.5f));
		ecs->bomb[bomb].fuse = 0;
		ecs->bomb[bomb].blast.radius = 300;
		ecs_tick(ecs);
		CHECK_EQ(ecs_count(ecs, COMP_POSITION), 0);
		CHECK_EQ(read_snapshot(ecs)->count, 0);
		CHECK_EQ(ecs->death_count, count * round);
	}
	CHECK_LE(ecs->end, count + 1);
	check_free_slots(ecs);
	ecs_free(ecs);
}

