/* The giants: wider than a block, so the grid must look further, and the walls must let them pass */
#include "framework/test.hpp"

#include <classes/ECS/ECS.hpp>
#include <cmath>
#include <set>
#include <utility>
#include <vector>

typedef std::set<std::pair<int, int>>	t_pairs;

/* A wall on x = 10 with a hole of one block at y = 0 */
static bool	wall_with_a_hole(void *wall, int chunk_x, int chunk_y, t_tile_rows *solid)
{
	*solid = t_tile_rows();
	for (int y = 0; y < TILES_SIZE; y++)
		if (wall && chunk_x == 0 && chunk_y * TILES_SIZE + y != 0)
			solid->row[10] |= 1 << y;
	return true;
}

static t_ecs	*new_ecs(int giants, bool wall = false)
{
	const t_terrain	land = {wall ? (void *)&g_walker_kinds : NULL, [](void *) { return 1u; }, wall_with_a_hole,
		[](void *, int, int, const t_tile_rows *) {}};
	t_ecs			*ecs = ecs_create(land);

	ecs->settings.walker_giants = giants;
	ecs->settings.threads = 1;
	return ecs;
}

TEST(giants_none_by_default)
{
	t_ecs *ecs = new_ecs(t_ecs_settings().walker_giants);

	ecs_spawn_walkers(ecs, 1000, glm::vec2(0), 50);
	CHECK(ecs->crowd.reach == 1);
	ecs->settings.walker_giants = 100;
	ecs_spawn_walker(ecs, glm::vec2(0));
	CHECK(ecs->crowd.reach == 2);
	ecs_free(ecs);
}

/* Everybody who touches is found once, by looking at all of them. The grid wraps around in the middle of the crowd too */
TEST(giants_every_pair_once)
{
	for (const glm::vec2 center : {glm::vec2(0), glm::vec2(31.5f, 64), glm::vec2(-700.5f, 900)})
	{
		t_ecs	*ecs = new_ecs(20);
		t_pairs	found, touching;
		int		twice = 0;

		ecs->settings.walker_brutes = 20;
		ecs_spawn_walkers(ecs, 1500, center, 30);
		crowd_sort(ecs);
		crowd_find_pairs(ecs);
		const t_crowd *crowd = &ecs->crowd;
		for (int stripe = 0; stripe < crowd->side / CROWD_ROWS; stripe++)
			for (int i = 0; i < crowd->pair_count[stripe]; i++)
			{
				const t_pair pair = crowd->pairs[stripe][i];
				twice += !found.insert(std::minmax(crowd->body[pair.a].id, crowd->body[pair.b].id)).second;
			}
		for (int a = 0; a < ecs->end; a++)
			for (int b = a + 1; b < ecs->end; b++)
				if (glm::distance(ecs->position[a], ecs->position[b]) < ecs->collider[a].radius + ecs->collider[b].radius)
					touching.insert({a, b});
		int missed = 0;
		for (const auto &pair : touching)
			missed += !found.count(pair);
		CHECK(touching.size() > 500);
		CHECK(missed == 0);
		CHECK(twice == 0);
		ecs_free(ecs);
	}
}

TEST(giants_push_from_two_blocks)
{
	t_ecs *ecs = new_ecs(100);

	ecs->settings.walker_speed = glm::vec2(0);
	ecs_set_player(ecs, glm::vec2(100));
	const int a = ecs_spawn_walker(ecs, glm::vec2(4.9f, 4.5f)), b = ecs_spawn_walker(ecs, glm::vec2(6.1f, 4.5f));
	for (int i = 0; i < 3; i++)
		ecs_tick(ecs);
	CHECK(glm::distance(ecs->position[a], ecs->position[b]) > 1.79f);
	ecs_free(ecs);
}

TEST(giants_do_not_enter_the_player)
{
	t_ecs *ecs = new_ecs(100);

	ecs_set_player(ecs, glm::vec2(0.5f));
	ecs_spawn_walkers(ecs, 5, glm::vec2(0.5f), 8);
	for (int i = 0; i < 200; i++)
		ecs_tick(ecs);
	ECS_EACH(ecs, id, COMP_CHASE)
		CHECK(glm::distance(ecs->position[id], ecs->player) > PLAYER_RADIUS + 0.9f - 0.05f);
	ecs_free(ecs);
}

/* A bullet passes 0.8 block from its center: only a giant is there */
TEST(giants_are_hit_on_their_side)
{
	for (const int giants : {0, 100})
	{
		t_ecs	*ecs = new_ecs(giants);
		t_shot	shot = {};

		ecs->settings.walker_health = 100;
		ecs->settings.walker_speed = glm::vec2(0);
		ecs_set_player(ecs, glm::vec2(100));
		const int id = ecs_spawn_walker(ecs, glm::vec2(5.5f, 0.8f));
		const float health = ecs->health[id].hp;
		shot.dir = glm::vec2(1, 0);
		shot.bullets = 1;
		shot.speed = 200;
		shot.range = 40;
		shot.damage = 10;
		ecs_send_shot(ecs, &shot);
		for (int i = 0; i < 3; i++)
			ecs_tick(ecs);
		CHECK((ecs->health[id].hp < health) == (giants > 0));
		ecs_free(ecs);
	}
}

TEST(giants_pass_a_door_of_one_block)
{
	t_ecs *ecs = new_ecs(100, true);

	ecs_set_player(ecs, glm::vec2(2.5f, 0.5f));
	const int id = ecs_spawn_walker(ecs, glm::vec2(16.5f, 5.5f));
	for (int i = 0; i < 600; i++)
		ecs_tick(ecs);
	CHECK(ecs->position[id].x < 9);
	ecs_free(ecs);
}

/* A stripe writes on two rows of the next one: any number of threads must give the same places */
TEST(giants_the_same_with_threads)
{
	std::vector<glm::vec2> places[2];

	for (int threaded = 0; threaded < 2; threaded++)
	{
		t_ecs *ecs = new_ecs(10);

		ecs->settings.threads = threaded ? 8 : 1;
		ecs_spawn_walkers(ecs, 4000, glm::vec2(0), 45);
		for (int i = 0; i < 40; i++)
			ecs_tick(ecs);
		places[threaded].assign(ecs->position, ecs->position + ecs->end);
		ecs_free(ecs);
	}
	CHECK(places[0].size() == 4000);
	CHECK(places[0] == places[1]);
}
