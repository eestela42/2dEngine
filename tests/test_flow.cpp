/*
The flow field: the arrows are right, and the walkers that follow them arrive.
*/
#include "framework/test.hpp"

#include <classes/ECS/ECS.hpp>
#include <cmath>
#include <memory>
#include <vector>

#define HALF	48				// blocks from the middle to the side, whole chunks

typedef struct s_land
{
	bool		solid[HALF * 2][HALF * 2] = {};
	uint32_t	version = 1;
}	t_land;

typedef std::unique_ptr<t_ecs, void (*)(t_ecs *)>	t_ecs_ptr;

static bool	in_land(int x, int y)
{
	return x >= -HALF && x < HALF && y >= -HALF && y < HALF;
}

static bool	is_wall(const t_land *land, int x, int y)
{
	return !in_land(x, y) || land->solid[x + HALF][y + HALF];
}

static void	set_wall(t_land *land, int x, int y, bool solid = true)
{
	if (!in_land(x, y))
		return;
	land->solid[x + HALF][y + HALF] = solid;
	land->version++;
}

static bool	load_land(void *ctx, int chunk_x, int chunk_y, t_tile_rows *solid)
{
	if (!in_land(chunk_x * TILES_SIZE, chunk_y * TILES_SIZE))
		return false;
	*solid = {};
	for (int x = 0; x < TILES_SIZE; x++)
		for (int y = 0; y < TILES_SIZE; y++)
			if (is_wall((t_land *)ctx, chunk_x * TILES_SIZE + x, chunk_y * TILES_SIZE + y))
				solid->row[x] |= 1 << y;
	return true;
}

static void	dig_land(void *ctx, int chunk_x, int chunk_y, const t_tile_rows *tiles)
{
	for (int x = 0; x < TILES_SIZE; x++)
		for (int y = 0; y < TILES_SIZE; y++)
			if (tiles->row[x] >> y & 1)
				set_wall((t_land *)ctx, chunk_x * TILES_SIZE + x, chunk_y * TILES_SIZE + y, false);
}

static t_terrain	terrain_of(t_land *land)
{
	return {land, [](void *ctx) { return ((t_land *)ctx)->version; }, load_land, dig_land};
}

static t_ecs_ptr	new_ecs(t_land *land, int chase, glm::vec2 player)
{
	t_ecs_ptr ecs(ecs_create(terrain_of(land)), ecs_free);

	ecs->settings.chase = chase;
	ecs_set_player(ecs.get(), player);
	return ecs;
}

static void	random_walls(t_land *land, t_ecs *random, float part)
{
	for (int x = -HALF; x < HALF; x++)
		for (int y = -HALF; y < HALF; y++)
			set_wall(land, x, y, ecs_random(random, 0, 1) < part);
}

static float	to_player(const t_ecs *ecs, int id)
{
	return glm::distance(ecs->position[id], ecs->player);
}

static bool	box_in_wall(const t_land *land, glm::vec2 pos, float radius)
{
	const float r = radius - 0.01f;

	for (float x : {-r, r})
		for (float y : {-r, r})
			if (is_wall(land, (int)std::floor(pos.x + x), (int)std::floor(pos.y + y)))
				return true;
	return false;
}

/* ---------------------------------------------------------------- the field */

/* The slowest and simplest way to compute the same thing: again and again on all the map, until nothing changes */
static std::vector<int>	slow_costs(const t_land *land, glm::ivec2 player)
{
	const int			side = HALF * 2;
	std::vector<int>	cost(side * side, FLOW_UNKNOWN);
	bool				changed = true;

	cost[(player.x + HALF) * side + player.y + HALF] = FLOW_START;
	while (changed)
	{
		changed = false;
		for (int x = -HALF; x < HALF; x++)
		for (int y = -HALF; y < HALF; y++)
		for (int i = -1; i <= 1; i++)
		for (int j = -1; j <= 1; j++)
		{
			if ((!i && !j) || is_wall(land, x, y) || !in_land(x + i, y + j))
				continue;
			const int	from = cost[(x + i + HALF) * side + y + j + HALF];
			const bool	corner = i && j;
			if (from == FLOW_UNKNOWN || (corner && (is_wall(land, x + i, y) || is_wall(land, x, y + j))))
				continue;
			int &here = cost[(x + HALF) * side + y + HALF];
			if (from + (corner ? 7 : 5) < here)
			{
				here = from + (corner ? 7 : 5);
				changed = true;
			}
		}
	}
	return cost;
}

TEST(flow_finds_the_shortest_ways)
{
	int far = 0, closed = 0;

	for (float part : {0.0f, 0.05f, 0.2f, 0.35f, 0.45f})
		for (const glm::ivec2 player : {glm::ivec2(0, 0), glm::ivec2(-17, 31), glm::ivec2(-HALF, HALF - 1)})
		{
			t_land		land;
			t_ecs_ptr	ecs = new_ecs(&land, CHASE_FLOW, glm::vec2(player) + 0.5f);

			random_walls(&land, ecs.get(), part);
			set_wall(&land, player.x, player.y, false);
			tiles_refresh(&ecs->tiles);
			flow_update(&ecs->flow, &ecs->tiles, glm::vec2(player) + 0.5f, 96);
			const std::vector<int> right = slow_costs(&land, player);
			for (int x = -HALF; x < HALF; x++)
				for (int y = -HALF; y < HALF; y++)
				{
					const int cost = flow_cost(&ecs->flow, glm::vec2(x + 0.5f, y + 0.5f));
					if (is_wall(&land, x, y))
						REQUIRE(cost == FLOW_WALL);
					else
						REQUIRE(cost == right[(x + HALF) * HALF * 2 + y + HALF]);
					closed += cost == FLOW_UNKNOWN;
					if (cost != FLOW_UNKNOWN)
						far = std::max(far, cost);
				}
		}
	test_log("the longest way is %d blocks, %d blocks are closed", far / FLOW_STEP, closed);
	CHECK_GT(closed, 0);
}

/* from every block and every place in it: each arrow leads closer, and never through a wall or a corner */
TEST(flow_arrows_lead_to_the_player)
{
	t_land			land;
	const glm::vec2	player(3.2f, -7.7f);
	t_ecs_ptr		ecs = new_ecs(&land, CHASE_FLOW, player);
	int				checked = 0;

	random_walls(&land, ecs.get(), 0.3f);
	set_wall(&land, 3, -8, false);
	tiles_refresh(&ecs->tiles);
	flow_update(&ecs->flow, &ecs->tiles, player, 96);
	for (int x = -HALF; x < HALF; x++)
		for (int y = -HALF; y < HALF; y++)
		{
			const glm::vec2	middle(x + 0.5f, y + 0.5f);
			const int		cost = flow_cost(&ecs->flow, middle);
			glm::vec2		dir;

			if (cost == FLOW_WALL || cost == FLOW_UNKNOWN)
			{
				REQUIRE(!flow_direction(&ecs->flow, middle, player, true, &dir));
				continue;
			}
			REQUIRE(flow_direction(&ecs->flow, middle, player, true, &dir));
			REQUIRE(std::isfinite(dir.x + dir.y));
			if (cost <= FLOW_START + FLOW_DIAGONAL)
				continue;
			const glm::ivec2 step((int)std::round(dir.x), (int)std::round(dir.y));
			REQUIRE(flow_cost(&ecs->flow, middle + glm::vec2(step)) < cost);
			REQUIRE(!is_wall(&land, x + step.x, y + step.y));
			REQUIRE(!is_wall(&land, x + step.x, y));
			REQUIRE(!is_wall(&land, x, y + step.y));
			checked++;
		}
	CHECK_GT(checked, 1000);
}

TEST(flow_is_made_again_only_when_needed)
{
	t_land		land;
	t_ecs_ptr	ecs = new_ecs(&land, CHASE_FLOW, glm::vec2(0.5f));
	t_flow		*flow = &ecs->flow;

	ecs_tick(ecs.get());
	CHECK_EQ(flow->builds, 0);					// nobody chases
	ecs_spawn_walker(ecs.get(), glm::vec2(20.5f));
	for (int i = 0; i < 5; i++)
		ecs_tick(ecs.get());
	CHECK_EQ(flow->builds, 1);
	ecs_set_player(ecs.get(), glm::vec2(0.9f, 0.1f));		// the same block
	ecs_tick(ecs.get());
	CHECK_EQ(flow->builds, 1);
	ecs_set_player(ecs.get(), glm::vec2(1.1f, 0.1f));
	ecs_tick(ecs.get());
	CHECK_EQ(flow->builds, 2);
	set_wall(&land, 5, 5);
	ecs_tick(ecs.get());
	CHECK_EQ(flow->builds, 3);
	CHECK_EQ(flow_cost(flow, glm::vec2(5.5f)), FLOW_WALL);
	ecs->settings.flow_radius = 32;
	ecs_tick(ecs.get());
	CHECK_EQ(flow->builds, 4);
	ecs->settings.chase = CHASE_LINE;
	set_wall(&land, 6, 5);
	ecs_tick(ecs.get());
	CHECK_EQ(flow->builds, 4);
}

/* ---------------------------------------------------------------- the walkers */

/* a cup open on the side of the walker: the way is to go back */
static float	after_a_trap(int chase, float seconds)
{
	t_land		land;
	t_ecs_ptr	ecs = new_ecs(&land, chase, glm::vec2(20.5f, 0.5f));

	for (int y = -8; y <= 8; y++)
		set_wall(&land, 8, y);
	for (int x = -4; x <= 8; x++)
	{
		set_wall(&land, x, 8);
		set_wall(&land, x, -8);
	}
	const int id = ecs_spawn_walker(ecs.get(), glm::vec2(0.5f));
	for (int i = 0; i < seconds * ECS_TICK_RATE; i++)
	{
		ecs_tick(ecs.get());
		REQUIRE(!box_in_wall(&land, ecs->position[id], 0.35f));
	}
	return to_player(ecs.get(), id);
}

TEST(flow_walkers_leave_a_trap)
{
	const float line = after_a_trap(CHASE_LINE, 25), flow = after_a_trap(CHASE_FLOW, 25);

	test_log("after 25 s, straight: %.1f blocks away, flow field: %.1f", line, flow);
	CHECK_GT(line, 10);
	CHECK_NEAR(flow, 0.65, 0.2);
}

/* every reachable walker arrives, never in a wall, in a land full of stones, with doors of one block */
static void	everybody_arrives(int seed)
{
	t_land				land;
	t_ecs_ptr			ecs = new_ecs(&land, CHASE_FLOW, glm::vec2(0.5f));
	std::vector<char>	arrived;

	ecs->random += seed * 7919;
	random_walls(&land, ecs.get(), 0.3f);
	for (int x = -1; x <= 1; x++)
		for (int y = -1; y <= 1; y++)
			set_wall(&land, x, y, false);
	ecs_tick(ecs.get());
	flow_update(&ecs->flow, &ecs->tiles, glm::vec2(0.5f), 128);
	while (ecs->end < 150)
	{
		const glm::vec2	pos(std::floor(ecs_random(ecs.get(), -45, 45)) + 0.5f, std::floor(ecs_random(ecs.get(), -45, 45)) + 0.5f);
		const int		cost = flow_cost(&ecs->flow, pos);
		if (cost != FLOW_WALL && cost != FLOW_UNKNOWN)
			ecs_spawn_walker(ecs.get(), pos);
	}
	arrived.assign(ecs->end, 0);
	for (int i = 0; i < 60 * ECS_TICK_RATE; i++)
	{
		ecs_tick(ecs.get());
		for (int id = 0; id < ecs->end; id++)
		{
			REQUIRE(!box_in_wall(&land, ecs->position[id], 0.35f));
			arrived[id] |= to_player(ecs.get(), id) < 12;
		}
	}
	const int count = (int)std::count(arrived.begin(), arrived.end(), 1);
	test_log("%d of %d arrived", count, ecs->end);
	CHECK_EQ(count, ecs->end);
}

TEST(flow_every_walker_arrives)
{
	for (int seed = 0; seed < 12; seed++)
		everybody_arrives(seed);
}

/* no wall: the same way as the straight line, not in 8 directions */
TEST(flow_is_straight_in_the_open)
{
	t_land			land;
	t_ecs_ptr		ecs = new_ecs(&land, CHASE_FLOW, glm::vec2(0.5f));
	const glm::vec2	start(40.5f, 15.5f), line = glm::normalize(start - glm::vec2(0.5f));
	const int		id = ecs_spawn_walker(ecs.get(), start);
	float			away = 0;

	for (int i = 0; i < 15 * ECS_TICK_RATE; i++)
	{
		ecs_tick(ecs.get());
		const glm::vec2 from = ecs->position[id] - glm::vec2(0.5f);
		away = std::max(away, std::abs(from.x * line.y - from.y * line.x));
	}
	test_log("at most %.3f blocks from the line", away);
	CHECK_LT(away, 0.05);
	CHECK_LT(to_player(ecs.get(), id), 1);
}

/* too far for the field, or in a closed room: they still go straight */
TEST(flow_goes_straight_when_there_is_no_way)
{
	t_land		land;
	t_ecs_ptr	ecs = new_ecs(&land, CHASE_FLOW, glm::vec2(-40.5f, 0.5f));

	ecs->settings.flow_radius = 16;
	const int far = ecs_spawn_walker(ecs.get(), glm::vec2(45.5f, 0.5f));
	for (int y = -20; y <= -10; y++)
		for (int x = -45; x <= -30; x++)
			set_wall(&land, x, y, x == -45 || x == -30 || y == -20 || y == -10);
	const int closed = ecs_spawn_walker(ecs.get(), glm::vec2(-35.5f, -15.5f));
	ecs_tick(ecs.get());
	CHECK_EQ(flow_cost(&ecs->flow, ecs->position[far]), FLOW_UNKNOWN);
	CHECK_EQ(flow_cost(&ecs->flow, ecs->position[closed]), FLOW_UNKNOWN);
	for (int i = 0; i < 10 * ECS_TICK_RATE; i++)
		ecs_tick(ecs.get());
	CHECK_LT(ecs->position[far].x, 25);
	CHECK(ecs->position[closed].y < -10 && ecs->position[closed].y > -19);
	/* then a bomb opens the room */
	for (int x = -38; x <= -36; x++)
		set_wall(&land, x, -10, false);
	for (int i = 0; i < 15 * ECS_TICK_RATE; i++)
		ecs_tick(ecs.get());
	CHECK_LT(to_player(ecs.get(), closed), 1.5);
}

/* the player in a wall (it was just built), at the end of the world, or outside: nothing breaks */
TEST(flow_strange_places_of_the_player)
{
	for (const glm::vec2 player : {glm::vec2(10.5f), glm::vec2(HALF - 0.01f), glm::vec2(-HALF), glm::vec2(5000, -5000)})
	{
		t_land		land;
		t_ecs_ptr	ecs = new_ecs(&land, CHASE_FLOW, player);

		set_wall(&land, 10, 10);
		ecs_spawn_walkers(ecs.get(), 50, glm::vec2(0.5f), 20);
		for (int i = 0; i < 100; i++)
			ecs_tick(ecs.get());
		for (int id = 0; id < ecs->end; id++)
			CHECK(std::isfinite(ecs->position[id].x + ecs->position[id].y) && in_land((int)std::floor(ecs->position[id].x), (int)std::floor(ecs->position[id].y)));
	}
}

/* ---------------------------------------------------------------- swapping */

TEST(flow_can_be_swapped_while_it_runs)
{
	Simulation sim(test_params("open_field.conf", "walkers.chase = 0\nentity = 20 0"));

	REQUIRE(sim.waitForChunks());
	sim.ecsTicks(5);
	CHECK_EQ(sim.ecs().flow.builds, 0);
	ecs_send_chase(&sim.ecs(), CHASE_FLOW, 64);
	sim.ecsTicks(5);
	CHECK_EQ(sim.ecs().settings.chase, (int)CHASE_FLOW);
	CHECK_EQ(sim.ecs().flow.radius, 64);
	const int builds = sim.ecs().flow.builds;
	CHECK_GT(builds, 0);
	ecs_send_chase(&sim.ecs(), CHASE_LINE, 64);
	sim.ecsTicks(5);
	sim.walk(Simulation::RIGHT, 30);
	CHECK_EQ(sim.ecs().flow.builds, builds);
}

/* ---------------------------------------------------------------- the big field */

/* A wall across the land, further than the small field, with a door at one end */
static int	walker_behind_a_wall(t_land *land, t_ecs *ecs)
{
	for (int y = -HALF; y < HALF - 3; y++)
		set_wall(land, 10, y);
	ecs->settings.flow_radius = 16;
	return ecs_spawn_walker(ecs, glm::vec2(20.5f, -30.5f));
}

TEST(far_flow_finds_the_door_of_a_far_wall)
{
	for (int far_radius : {0, 128})
	{
		t_land		land;
		t_ecs_ptr	ecs = new_ecs(&land, CHASE_FLOW, glm::vec2(-30.5f, -30.5f));
		const int	id = walker_behind_a_wall(&land, ecs.get());

		ecs->settings.flow_far = far_radius;
		for (int i = 0; i < 90 * ECS_TICK_RATE; i++)
			ecs_tick(ecs.get());
		test_log("far radius %d: %.1f blocks from the player", far_radius, to_player(ecs.get(), id));
		if (far_radius)
			CHECK_LT(to_player(ecs.get(), id), 1);
		else
			CHECK_GT(ecs->position[id].x, 10);		// what the big field is for
	}
}

/* The thread can be fast or slow: it is always the same tick that changes the field */
TEST(far_flow_is_used_at_a_known_tick)
{
	t_land		land;
	t_ecs_ptr	ecs = new_ecs(&land, CHASE_FLOW, glm::vec2(0.5f));

	walker_behind_a_wall(&land, ecs.get());
	ecs->settings.flow_far = 512;
	for (int tick = 0; tick <= 3 * FLOW_FAR_TICKS; tick++)
	{
		if (tick == FLOW_FAR_TICKS + 2)
			set_wall(&land, 5, 5);					// the world changes: another one is needed
		ecs_tick(ecs.get());
		CHECK_EQ(ecs->far_flow.builds, (tick >= FLOW_FAR_TICKS) + (tick >= 2 * FLOW_FAR_TICKS + 2));
	}
	/* a small move is not worth another one, a big one is */
	for (const int x : {FLOW_FAR_MOVE, 2 * FLOW_FAR_MOVE + 1})
	{
		const int before = ecs->far_flow.builds;

		ecs_set_player(ecs.get(), glm::vec2(x + 0.5f, 0.5f));
		for (int tick = 0; tick <= FLOW_FAR_TICKS; tick++)
			ecs_tick(ecs.get());
		CHECK_EQ(ecs->far_flow.builds - before, x > FLOW_FAR_MOVE);
	}
}

/* The same costs as the small one, which is compared with the slow way above */
TEST(far_flow_is_the_same_field)
{
	t_land					land;
	t_ecs_ptr				ecs = new_ecs(&land, CHASE_FLOW, glm::vec2(0.5f));
	std::unique_ptr<t_flow>	small(new t_flow());

	random_walls(&land, ecs.get(), 0.3f);
	set_wall(&land, 0, 0, false);
	tiles_refresh(&ecs->tiles);
	flow_update(small.get(), &ecs->tiles, glm::vec2(0.5f), 64);
	for (int tick = 0; tick <= FLOW_FAR_TICKS; tick++)
		far_flow_update(&ecs->far_flow, &ecs->tiles, glm::vec2(0.5f), 512);
	for (int x = -HALF; x < HALF; x++)
		for (int y = -HALF; y < HALF; y++)
			REQUIRE(flow_cost(small.get(), glm::vec2(x, y) + 0.5f)
				== flow_cost(&ecs->far_flow.fields[ecs->far_flow.ready], glm::vec2(x, y) + 0.5f));
}

/* switched off, or freed, while the thread works */
TEST(far_flow_can_stop_at_any_time)
{
	for (int ticks = 1; ticks < FLOW_FAR_TICKS + 3; ticks++)
	{
		t_land		land;
		t_ecs_ptr	ecs = new_ecs(&land, CHASE_FLOW, glm::vec2(0.5f));

		walker_behind_a_wall(&land, ecs.get());
		ecs->settings.flow_far = 512;
		for (int i = 0; i < ticks; i++)
			ecs_tick(ecs.get());
		if (ticks % 2)
			continue;								// freed at once
		ecs->settings.flow_far = 0;
		for (int i = 0; i <= FLOW_FAR_TICKS; i++)
			ecs_tick(ecs.get());
		CHECK_EQ(ecs->far_flow.fields[ecs->far_flow.ready].side, 0);
	}
}
