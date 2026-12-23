/*
Which way to chase the player is the best: straight (CHASE_LINE) or the flow field (CHASE_FLOW) ?
	make bench-chase
	./run_bench_chase 10		only who arrives, with 10 times the time they need
The results and what they mean: docs/pathfinding.md

The ECS alone, on lands made for this, with up to 65536 walkers (ECS_MAX_ENTITIES is bigger in this program only).
1. how long the field takes to make           2. how long a tick takes, system by system
3. the worst cases                            4. who arrives, and when
*/
#include <classes/ECS/ECS.hpp>
#include <classes/ECS/Systems.hpp>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <string>
#include <thread>
#include <vector>

#define LAND_HALF	272			// blocks from the middle to the side: what the game loads

/*** The lands ***/

enum e_land { OPEN, STONES_5, STONES_20, STONES_35, ROOMS, CUPS, MAZE, LAND_COUNT };

static const char	*g_lands[LAND_COUNT] = {"open", "stones 5%", "stones 20%", "stones 35%", "rooms", "cups", "maze"};

typedef struct s_land
{
	int			type;
	uint32_t	version;
}	t_land;

static uint32_t	hash(int x, int y)
{
	uint32_t h = (uint32_t)x * 374761393u + (uint32_t)y * 668265263u;

	h = (h ^ (h >> 13)) * 1274126177u;
	return h ^ (h >> 16);
}

static int	mod(int a, int b)
{
	return ((a % b) + b) % b;
}

static bool	is_wall(int type, int x, int y)
{
	if (std::max(std::abs(x), std::abs(y)) <= 2)			// the player stands there
		return false;
	switch (type)
	{
		case STONES_5:	return hash(x, y) % 100 < 5;		// the game
		case STONES_20:	return hash(x, y) % 100 < 20;
		case STONES_35:	return hash(x, y) % 100 < 35;
		case ROOMS:		// 16x16, a door of 2 blocks in each wall
		{
			const int i = mod(x, 16), j = mod(y, 16), room_x = (x - i) / 16, room_y = (y - j) / 16;
			if (i == 0 && j == 0)
				return true;
			if (i == 0)
				return (j - 1) / 2 != (int)(hash(room_x, room_y) % 7);
			return j == 0 && (i - 1) / 2 != (int)(hash(room_x + 1000, room_y) % 7);
		}
		case CUPS:		// 24x24, each with a U that opens away from the player
		{
			const int i = mod(x, 24) - 12, j = mod(y, 24) - 12, middle_x = x - i, middle_y = y - j;
			if (std::max(std::abs(middle_x), std::abs(middle_y)) < 20 || std::max(std::abs(i), std::abs(j)) != 7)
				return false;
			if (std::abs(middle_x) > std::abs(middle_y))
				return i != (middle_x > 0 ? 7 : -7);
			return j != (middle_y > 0 ? 7 : -7);
		}
		case MAZE:		// corridors of 3 blocks, one wall out of 2 is open on one side, and some more
		{
			const int i = mod(x, 4), j = mod(y, 4), cell_x = (x - i) / 4, cell_y = (y - j) / 4;
			const uint32_t h = hash(cell_x, cell_y);
			if (i == 0 && j == 0)
				return true;
			if (i == 0)
				return !(h & 1) && h / 2 % 100 >= 15;
			return j == 0 && (h & 1) && h / 2 % 100 >= 15;
		}
	}
	return false;
}

static bool	load(void *ctx, int chunk_x, int chunk_y, t_tile_rows *solid)
{
	const int x0 = chunk_x * TILES_SIZE, y0 = chunk_y * TILES_SIZE;

	if (x0 < -LAND_HALF || x0 >= LAND_HALF || y0 < -LAND_HALF || y0 >= LAND_HALF)
		return false;
	*solid = {};
	for (int x = 0; x < TILES_SIZE; x++)
		for (int y = 0; y < TILES_SIZE; y++)
			solid->row[x] |= is_wall(((t_land *)ctx)->type, x0 + x, y0 + y) << y;
	return true;
}

static t_ecs	*new_ecs(t_land *land, int chase, int radius)
{
	t_ecs *ecs = ecs_create({land, [](void *ctx) { return ((t_land *)ctx)->version; }, load,
		[](void *, int, int, const t_tile_rows *) {}});

	ecs->settings.chase = chase;
	ecs->settings.flow_radius = radius;
	ecs->player = glm::vec2(0.5f);
	return ecs;
}

/* On free blocks at this distance of the player, from where there is a way. field: made with the biggest radius */
static void	spawn(t_ecs *ecs, const t_flow *field, int count, float near, float far)
{
	for (int tries = 0; ecs->end < count && tries < count * 50; tries++)
	{
		const float		angle = ecs_random(ecs, 0, 2 * (float)M_PI);
		const float		distance = std::sqrt(ecs_random(ecs, near * near, far * far));
		const glm::vec2	pos = glm::floor(distance * glm::vec2(std::cos(angle), std::sin(angle))) + 0.5f;
		const int		cost = flow_cost(field, pos);

		if (cost != FLOW_WALL && cost != FLOW_UNKNOWN)
			ecs_spawn_walker(ecs, pos);
	}
}

static t_flow	*full_field(t_ecs *ecs)
{
	t_flow *flow = new t_flow();

	flow_update(flow, &ecs->tiles, ecs->player, FLOW_MAX_RADIUS);
	return flow;
}

/*** Time ***/

static double	now_us()
{
	return std::chrono::duration<double, std::micro>(std::chrono::steady_clock::now().time_since_epoch()).count();
}

static double	median(std::vector<double> times)
{
	std::sort(times.begin(), times.end());
	return times[times.size() / 2];
}

static void	bench_field()
{
	printf("\n### 1. Making the field (us, median of 15)\n\n| land | radius 32 | 64 | 128 | 256 |\n|---|---|---|---|---|\n");
	for (int type = 0; type < LAND_COUNT; type++)
	{
		t_land	land = {type, 1};
		t_ecs	*ecs = new_ecs(&land, CHASE_FLOW, 0);

		printf("| %s ", g_lands[type]);
		for (int radius : {32, 64, 128, 256})
		{
			std::vector<double> times;
			for (int i = 0; i < 16; i++)
			{
				ecs->flow.stamp = 0;		// again
				const double start = now_us();
				flow_update(&ecs->flow, &ecs->tiles, ecs->player, radius);
				if (i > 0)					// the first one also loads the chunks
					times.push_back(now_us() - start);
			}
			printf("| %.0f ", median(times));
		}
		printf("|\n");
		ecs_free(ecs);
	}
}

typedef struct s_tick_time
{
	double	field;
	double	chase;
	double	push;
	double	others;
	double	total;
	double	worst;
	int		count;
}	t_tick_time;

enum e_player { STANDS, RUNS, DIGS };	// digs: the land changes at each tick, the worst case

/* the systems, without the snapshot: it is the same for both */
static t_tick_time	time_ticks(int type, int chase, int radius, int count, float far, int player)
{
	t_land						land = {type, 1};
	t_ecs						*ecs = new_ecs(&land, chase, radius);
	t_flow						*field = full_field(ecs);
	std::vector<double>			times[5];
	t_tick_time					result;
	const int					ticks = count > 20000 ? 20 : 60;

	spawn(ecs, field, count, std::min(4.0f, far / 2), far);
	for (int tick = -10; tick < ticks; tick++)
	{
		double sums[5] = {};

		if (player == RUNS)			// 8 blocks per second, in a circle
			ecs->player = 0.5f + 2.0f * glm::vec2(std::cos(tick * 0.2f), std::sin(tick * 0.2f));
		land.version += player == DIGS;
		const double begin = now_us();
		tiles_refresh(&ecs->tiles);
		sums[3] += now_us() - begin;
		for (int i = 0; i < g_system_count; i++)
		{
			const std::string	name = g_systems[i].name;
			const double		start = now_us();
			g_systems[i].run(ecs);
			sums[name == "flow" ? 0 : name == "chase" ? 1 : name == "push" ? 2 : 3] += now_us() - start;
		}
		if (tick < 0)				// the first ones load the chunks
			continue;
		for (int i = 0; i < 4; i++)
			sums[4] += sums[i];
		for (int i = 0; i < 5; i++)
			times[i].push_back(sums[i]);
	}
	/* the field is not made at each tick: the mean says more than the median */
	auto mean = [](const std::vector<double> &list) { double sum = 0; for (double t : list) sum += t; return sum / list.size(); };
	result = {mean(times[0]), mean(times[1]), mean(times[2]), mean(times[3]), mean(times[4]),
		*std::max_element(times[4].begin(), times[4].end()), ecs->end};
	delete field;
	ecs_free(ecs);
	return result;
}

static void	bench_ticks()
{
	printf("\n### 2. One tick (us, mean of 60, or 20 for the last count), the player runs, radius 128\n\n"
		"| land | walkers | spread on | | field | chase | push | others | **total** | of the 50 ms |\n|---|---|---|---|---|---|---|---|---|---|\n");
	for (int type : {OPEN, STONES_5, ROOMS})
		for (int count : {10, 100, 1000, 4096, 16384, 65536})
			for (int chase : {CHASE_LINE, CHASE_FLOW})
			{
				const t_tick_time t = time_ticks(type, chase, 128, count, 250, RUNS);
				printf("| %s | %d | 250 | %s | %.0f | %.0f | %.0f | %.0f | **%.0f** | %.1f%% |\n", g_lands[type], t.count,
					chase == CHASE_LINE ? "straight" : "flow", t.field, t.chase, t.push, t.others, t.total, t.total / 500);
			}
	printf("\nThe same number, packed or spread (stones 5%%):\n\n| walkers | spread on | | field | chase | push | others | **total** |\n|---|---|---|---|---|---|---|---|\n");
	for (float far : {30.0f, 60.0f, 120.0f, 250.0f})
		for (int chase : {CHASE_LINE, CHASE_FLOW})
		{
			const t_tick_time t = time_ticks(STONES_5, chase, 128, 4096, far, RUNS);
			printf("| %d | %.0f | %s | %.0f | %.0f | %.0f | %.0f | **%.0f** |\n", t.count, far,
				chase == CHASE_LINE ? "straight" : "flow", t.field, t.chase, t.push, t.others, t.total);
		}
}

static void	bench_worst()
{
	const char *names[] = {"stands", "runs", "digs at each tick"};

	printf("\n### 3. What the player does (us, stones 5%%, 1000 walkers on 250 blocks)\n\n"
		"| player | | field, mean | total, mean | total, worst tick |\n|---|---|---|---|---|\n");
	for (int player : {STANDS, RUNS, DIGS})
		for (int radius : {0, 64, 128, 256})
		{
			const t_tick_time t = time_ticks(STONES_5, radius ? CHASE_FLOW : CHASE_LINE, radius, 1000, 250, player);
			printf("| %s | %s | %.0f | %.0f | %.0f |\n", names[player],
				radius ? ("flow " + std::to_string(radius)).c_str() : "straight", t.field, t.total, t.worst);
		}
}

/*** Who arrives ***/

typedef struct s_race
{
	int		type;
	int		chase;
	int		radius;
	int		count;
	float	near;
	float	far;
	/* results */
	int		started;
	int		arrived;
	double	slowness;		// time / time of the shortest way at its own speed, mean of who arrived
}	t_race;

/* how long they have, compared with what they need. More: who is slow arrives, who is stuck does not */
static float	g_patience = 3;

static void	run_race(t_race *race)
{
	t_land				land = {race->type, 1};
	t_ecs				*ecs = new_ecs(&land, race->chase, race->radius);
	t_flow				*field = full_field(ecs);
	const float			crowd = 4 + 0.6f * std::sqrt((float)race->count);		// they do not all fit on the player
	std::vector<char>	arrived(race->count, 0);
	std::vector<float>	best(race->count);
	int					longest = 0;

	ecs_set_player(ecs, ecs->player);
	spawn(ecs, field, race->count, race->near, race->far);
	race->started = ecs->end;
	for (int id = 0; id < ecs->end; id++)
	{
		const int cost = flow_cost(field, ecs->position[id]);
		longest = std::max(longest, cost);
		best[id] = std::max(0.5f, (cost / (float)FLOW_STEP - crowd) / ecs->chase[id].speed);
	}
	/* for the slowest one, on the longest way */
	const int ticks = (int)((longest / (float)FLOW_STEP / ecs->settings.walker_speed.x * g_patience + 10) * ECS_TICK_RATE);
	for (int tick = 1; tick <= ticks && race->arrived < race->started; tick++)
	{
		ecs_tick(ecs);
		for (int id = 0; id < ecs->end; id++)
			if (!arrived[id] && glm::distance(ecs->position[id], ecs->player) < crowd)
			{
				arrived[id] = 1;
				race->arrived++;
				race->slowness += tick * ECS_DT / best[id];
			}
	}
	race->slowness /= std::max(1, race->arrived);
	delete field;
	ecs_free(ecs);
}

static void	run_races(std::vector<t_race> *races)
{
	std::vector<std::thread>	threads;
	std::atomic<int>			next(0);

	for (int i = 0; i < 8; i++)
		threads.emplace_back([&]() {
			for (int n = next++; n < (int)races->size(); n = next++)
				run_race(&(*races)[n]);
		});
	for (std::thread &thread : threads)
		thread.join();
}

static void	bench_races()
{
	std::vector<t_race>	races;

	for (int type = 0; type < LAND_COUNT; type++)
		for (const glm::vec2 from : {glm::vec2(25, 35), glm::vec2(90, 110), glm::vec2(220, 250)})
			for (int radius : {0, 128, 256})
				races.push_back({type, radius ? CHASE_FLOW : CHASE_LINE, radius, 300, from.x, from.y, 0, 0, 0});
	run_races(&races);
	printf("\n### 4. Who arrives (300 walkers, %.0f times the time they need)\n\n"
		"In brackets: their time, compared with the shortest way (1.0 is perfect).\n\n"
		"| land | from | straight | flow 128 | flow 256 |\n|---|---|---|---|---|\n", g_patience);
	for (size_t i = 0; i < races.size(); i += 3)
	{
		printf("| %s | %.0f-%.0f ", g_lands[races[i].type], races[i].near, races[i].far);
		for (int j = 0; j < 3; j++)
			printf("| %.0f%% (%.1f) ", 100.0 * races[i + j].arrived / races[i + j].started, races[i + j].slowness);
		printf("|\n");
	}

	races.clear();
	for (int type : {STONES_5, STONES_20, ROOMS})
		for (int count : {100, 1000, 4096})
			for (int radius : {0, 128})
				races.push_back({type, radius ? CHASE_FLOW : CHASE_LINE, radius, count, 60, 110, 0, 0, 0});
	run_races(&races);
	printf("\nMore or less walkers, from 60-110 blocks:\n\n| land | walkers | straight | flow 128 |\n|---|---|---|---|\n");
	for (size_t i = 0; i < races.size(); i += 2)
		printf("| %s | %d | %.0f%% (%.1f) | %.0f%% (%.1f) |\n", g_lands[races[i].type], races[i].started,
			100.0 * races[i].arrived / races[i].started, races[i].slowness,
			100.0 * races[i + 1].arrived / races[i + 1].started, races[i + 1].slowness);
}

int	main(int argc, char **argv)
{
	const double start = now_us();

	if (argc > 1)			// only who arrives, with this patience
	{
		g_patience = std::max(1.0, std::atof(argv[1]));
		bench_races();
		return 0;
	}
	printf("field: %.0f KB\n", sizeof(t_flow) / 1024.0);
	bench_field();
	bench_ticks();
	bench_worst();
	bench_races();
	printf("\ndone in %.0f s\n", (now_us() - start) / 1e6);
	return 0;
}
