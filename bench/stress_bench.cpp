/*
How many monsters can the ECS run at 100 ticks per second, with everything on ?
	make bench-stress
	./run_bench_stress 100000 1000000		only these numbers of walkers
	THREADS=1 ./run_bench_stress			with this number of threads

Each tick is a complete one (orders, systems, snapshot), in the middle of a war:
the player runs, a gun shoots, bombs dig the walls and chain, and who dies comes back.
The land grows with the number of walkers, so the crowd is always as dense: DENSITY walkers per block.

"places" is a hash of where everybody ended: it must not depend on the number of threads.
*/
#include <classes/ECS/ECS.hpp>
#include <classes/ECS/Systems.hpp>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <vector>

#define DENSITY		0.7f
#define STONES		5			// %
#define WARM_UP		10			// ticks that are not measured: they load the chunks
#define GOAL_US		10000.0		// 100 ticks per second

/*** The land: the game's 5% of stones, that the bombs can dig ***/

typedef struct s_land
{
	int							half;		// chunks from the middle to the side
	uint32_t					version;
	std::vector<t_tile_rows>	chunks;
}	t_land;

static uint32_t	hash(int x, int y)
{
	uint32_t h = (uint32_t)x * 374761393u + (uint32_t)y * 668265263u;

	h = (h ^ (h >> 13)) * 1274126177u;
	return h ^ (h >> 16);
}

static t_tile_rows	*find_chunk(void *ctx, int x, int y)
{
	t_land *land = (t_land *)ctx;

	if (x < -land->half || x >= land->half || y < -land->half || y >= land->half)
		return NULL;
	return &land->chunks[(x + land->half) * 2 * land->half + y + land->half];
}

static bool	load(void *ctx, int x, int y, t_tile_rows *solid)
{
	const t_tile_rows *chunk = find_chunk(ctx, x, y);

	if (chunk)
		*solid = *chunk;
	return chunk != NULL;
}

static void	dig(void *ctx, int x, int y, const t_tile_rows *tiles)
{
	t_tile_rows *chunk = find_chunk(ctx, x, y);

	for (int i = 0; chunk && i < TILES_SIZE; i++)
		chunk->row[i] &= ~tiles->row[i];
	((t_land *)ctx)->version++;
}

static void	make_land(t_land *land, float radius)
{
	land->half = (int)std::ceil(radius / TILES_SIZE) + 1;
	land->version = 1;
	land->chunks.assign(4 * land->half * land->half, t_tile_rows());
	for (int x = -land->half * TILES_SIZE; x < land->half * TILES_SIZE; x++)
		for (int y = -land->half * TILES_SIZE; y < land->half * TILES_SIZE; y++)
			if (hash(x, y) % 100 < STONES && std::max(std::abs(x), std::abs(y)) > 2)
				find_chunk(land, x >> 4, y >> 4)->row[x & 15] |= 1 << (y & 15);
}

/*** The war ***/

static double	now_us()
{
	return std::chrono::duration<double, std::micro>(std::chrono::steady_clock::now().time_since_epoch()).count();
}

static uint32_t	hash_places(const t_ecs *ecs)
{
	uint32_t hash = 2166136261u;

	ECS_EACH(ecs, id, COMP_POSITION)
	{
		uint32_t bits[2];
		memcpy(bits, &ecs->position[id], sizeof(bits));
		hash = (hash ^ bits[0]) * 16777619u;
		hash = (hash ^ bits[1]) * 16777619u;
	}
	return hash;
}

/* Is the crowd still well done ? Mean and max of how deep the walkers are in their neighbours, and who is in a wall */
static void	print_quality(t_ecs *ecs, float radius)
{
	const int						side = 2 * (int)radius + 64;
	std::vector<std::vector<int>>	grid(side * side);
	double							sum = 0;
	float							worst = 0;
	int								touching = 0, in_wall = 0;

	ECS_EACH(ecs, id, COMP_CHASE)
	{
		const glm::vec2	pos = ecs->position[id];
		const int		x = (int)std::floor(pos.x) + side / 2, y = (int)std::floor(pos.y) + side / 2;

		in_wall += (tiles_under_box(&ecs->tiles, pos, ecs->collider[id].radius - 0.01f) & TILE_SOLID) != 0;
		for (int i = std::max(0, x - 1); i <= std::min(side - 1, x + 1); i++)
			for (int j = std::max(0, y - 1); j <= std::min(side - 1, y + 1); j++)
				for (int other : grid[i * side + j])
				{
					const float depth = ecs->collider[id].radius + ecs->collider[other].radius
						- glm::distance(pos, ecs->position[other]);
					if (depth <= 0)
						continue;
					touching++;
					sum += depth;
					worst = std::max(worst, depth);
				}
		if (x >= 0 && y >= 0 && x < side && y < side)
			grid[x * side + y].push_back(id);
	}
	printf("         overlaps: %d pairs, mean %.4f, worst %.3f blocks. In a wall: %d\n",
		touching, sum / std::max(1, touching), worst, in_wall);
}

static void	give_orders(t_ecs *ecs, int tick, int count, float radius)
{
	const float	turn = tick * 0.37f;
	t_shot		shot = {};
	const int	dead = count - ecs_count(ecs, COMP_CHASE);

	ecs_set_player(ecs, 0.5f + 2.0f * glm::vec2(std::cos(tick * 0.2f), std::sin(tick * 0.2f)));
	shot.pos = ecs->player;
	shot.dir = glm::vec2(std::cos(turn), std::sin(turn));
	shot.bullets = 8;
	shot.spread = 0.2f;
	shot.speed = 60;
	shot.range = 40;
	shot.damage = 30;
	ecs_send_shot(ecs, &shot);
	if (tick % 5 == 0)			// somewhere in the crowd
		ecs_send_bomb(ecs, radius * 0.5f * glm::vec2(std::cos(turn * 3), std::sin(turn * 3)));
	if (dead > 0)
		ecs_send_walkers(ecs, dead, glm::vec2(0), radius);
}

static double	bench(int count, int ticks, int threads)
{
	const float			radius = std::max(20.0f, std::sqrt(count / DENSITY / (float)M_PI));
	t_land				land;
	std::vector<double>	times;
	std::vector<double>	systems(g_system_count + 1, 0);
	double				total = 0;

	make_land(&land, radius);
	t_ecs *ecs = ecs_create({&land, [](void *ctx) { return ((t_land *)ctx)->version; }, load, dig});
	ecs->settings.threads = threads;
	ecs_spawn_walkers(ecs, count, glm::vec2(0), radius);
	for (int tick = -WARM_UP; tick < ticks; tick++)
	{
		give_orders(ecs, tick + WARM_UP, count, radius);
		const double start = now_us();
		ecs_tick(ecs);
		if (tick < 0)
			continue;
		times.push_back(now_us() - start);
		total += times.back();
		for (int i = 0; i <= g_system_count; i++)
			systems[i] += ecs->system_us[i];
	}
	std::sort(times.begin(), times.end());
	const double mean = total / ticks, slow = times[(size_t)(ticks * 0.95)];
	printf("%8d walkers  mean %9.0f us  95%% %9.0f us  %7.0f ticks/s  %5.0f ns each  %s  places %08x  deaths %d\n        ",
		count, mean, slow, 1e6 / mean, mean * 1000 / count, slow <= GOAL_US ? "OK " : "NO ", hash_places(ecs), ecs->death_count);
	for (int i = 0; i <= g_system_count; i++)
		printf(" %s %.0f", i < g_system_count ? g_systems[i].name : "snapshot", systems[i] / ticks);
	printf("\n");
	print_quality(ecs, radius);
	fflush(stdout);
	ecs_free(ecs);
	return slow;
}

int	main(int argc, char **argv)
{
	std::vector<int>	counts = {4096, 16384, 65536, 262144, 1000000};
	const char			*threads = getenv("THREADS");

	if (argc > 1)
		counts.clear();
	for (int i = 1; i < argc; i++)
		counts.push_back(std::atoi(argv[i]));
	for (int count : counts)
		bench(std::min(count, ECS_MAX_ENTITIES - 4096), count > 100000 ? 40 : 100,
			threads ? std::atoi(threads) : 0);
	return 0;
}
