/*
The crowd on several threads: always the same result, and the bullets find who they must in it.
Enough walkers for every system to be shared between the threads.
*/
#include "framework/test.hpp"

#include <classes/ECS/ECS.hpp>
#include <atomic>
#include <cmath>
#include <vector>

#define WALKERS		20000
#define LAND_CHUNKS	8			// from the middle to the side: 256 x 256 blocks

/* 1 stone out of 16 blocks, and nothing is dug: the land has no state */
static bool	land_load(void *, int chunk_x, int chunk_y, t_tile_rows *solid)
{
	if (chunk_x < -LAND_CHUNKS || chunk_x >= LAND_CHUNKS || chunk_y < -LAND_CHUNKS || chunk_y >= LAND_CHUNKS)
		return false;
	for (int x = 0; x < TILES_SIZE; x++)
		solid->row[x] = 1 << ((x * 7 + chunk_x * 3 + chunk_y * 5) & 15);
	return true;
}

static t_ecs	*new_crowd(int threads)
{
	t_ecs *ecs = ecs_create({NULL, [](void *) { return 1u; }, land_load, [](void *, int, int, const t_tile_rows *) {}});

	ecs->settings.threads = threads;
	ecs->settings.bomb_fuse = 0.2f;
	ecs_spawn_walkers(ecs, WALKERS, glm::vec2(0), 100);
	return ecs;
}

static void	fight(t_ecs *ecs, int ticks)
{
	for (int tick = 0; tick < ticks; tick++)
	{
		t_shot shot = {};
		shot.pos = glm::vec2(50, 0);		// in the middle of them
		shot.dir = glm::vec2(std::cos(tick * 0.7f), std::sin(tick * 0.7f));
		shot.bullets = 8;
		shot.spread = 0.2f;
		shot.speed = 60;
		shot.range = 40;
		shot.damage = 30;
		ecs_set_player(ecs, glm::vec2(50 + tick * 0.2f, 0));
		ecs_send_shot(ecs, &shot);
		if (tick % 4 == 0)
			ecs_send_bomb(ecs, glm::vec2(60, tick));
		ecs_tick(ecs);
	}
}

TEST(crowd_same_result_with_any_number_of_threads)
{
	t_ecs *alone = new_crowd(1);
	fight(alone, 12);
	for (int threads : {2, 7, 16})
	{
		t_ecs	*ecs = new_crowd(threads);
		int		different = 0;

		fight(ecs, 12);
		CHECK_EQ(ecs->end, alone->end);
		CHECK_EQ(ecs->death_count, alone->death_count);
		CHECK_EQ(ecs->impact_count, alone->impact_count);
		for (int id = 0; id < alone->end; id++)
			different += ecs->mask[id] != alone->mask[id] || ecs->position[id] != alone->position[id]
				|| ecs->velocity[id].v != alone->velocity[id].v || ecs->rotation[id].yaw != alone->rotation[id].yaw;
		CHECK_EQ(different, 0);
		ecs_free(ecs);
	}
	CHECK_GT(alone->death_count, 0);
	ecs_free(alone);
}

/* Compared with looking at everybody, one by one */
TEST(crowd_first_on_line_is_the_closest)
{
	t_ecs	*ecs = new_crowd(0);
	int		found = 0;

	fight(ecs, 5);
	for (int n = 0; n < 200; n++)
	{
		const float		angle = n * 1.7f, reach = 0.35f + 0.1f;
		const glm::vec2	from(std::sin(n * 3.1f) * 70, std::cos(n * 2.3f) * 70), dir(std::cos(angle), std::sin(angle));
		float			best = 15, distance = 15;
		int				expected = -1;

		ECS_EACH(ecs, id, COMP_POSITION | COMP_COLLIDER)
		{
			const glm::vec2	way = ecs->position[id] - from;
			const float		along = glm::dot(way, dir), side = way.x * dir.y - way.y * dir.x;

			if (std::fabs(side) >= reach || along < -reach || (along < 0 && glm::length(way) >= reach))
				continue;
			const float entry = std::max(0.0f, along - std::sqrt(reach * reach - side * side));
			if (entry < best)
			{
				best = entry;
				expected = id;
			}
		}
		const int id = crowd_first_on_line(&ecs->crowd, from, dir, 0.1f, 0, -1, &distance,
			[](const void *ctx, int id) { return ecs_has((const t_ecs *)ctx, id, COMP_POSITION); }, ecs);
		CHECK_EQ(id, expected);
		if (id >= 0)
			CHECK_NEAR(distance, best, 0.0001);
		found += id >= 0;
	}
	CHECK_GT(found, 100);
	ecs_free(ecs);
}

TEST(workers_do_each_task_once)
{
	t_workers *workers = new t_workers();

	workers->wanted = 8;
	for (int job = 0; job < 3000; job++)
	{
		const int			count = 1 + job * 37 % 5000;
		std::vector<int>	times(count, 0);
		std::atomic<int>	sum(0);

		workers_for(workers, count, 1 + job % 300, [&](int begin, int end) {
			for (int i = begin; i < end; i++)
				times[i]++;
			sum += end - begin;
		});
		int wrong = sum != count;
		for (int time : times)
			wrong += time != 1;
		REQUIRE(wrong == 0);
	}
	workers_stop(workers);
	delete workers;
}
