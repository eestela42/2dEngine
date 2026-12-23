/*
What can the GPU do for the crowd ? The scenario of bench/stress_bench.cpp, in compute shaders, without a window.
	make bench-gpu										the times, on the NVIDIA card
	make bench-gpu ARGS="--gpu AMD 65536"				on the other card, only this number of walkers
	make bench-gpu ARGS=check							compares it with the ECS of the CPU
	make bench-gpu ARGS="sweep --ticks 600 16384"		the same, then other ways to push. 600 ticks: the crowd is around the player
	make bench-gpu ARGS="driver --gpu AMD"				the problems of the driver, see Driver.hpp
Options: --ticks N, --passes N, --relax X, --average X, --resort, --parallel-bullets, --no-timers, --sync
What the numbers say: docs/gpu.md
*/
#include "Context.hpp"
#include "GpuCrowd.hpp"
#include "Driver.hpp"

#include <classes/ECS/Systems.hpp>
#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <memory>
#include <string>

#define DENSITY		0.7f
#define STONES		5			// %
#define WARM_UP		20			// ticks that are not measured: the driver compiles the shaders at their first use
#define DIAMETER	0.7f		// of a walker

static double	now_us()
{
	return std::chrono::duration<double, std::micro>(std::chrono::steady_clock::now().time_since_epoch()).count();
}

/*** The land: the same as in stress_bench.cpp ***/

typedef struct s_land
{
	int							half;		// chunks from the middle to the side
	uint32_t					version;
	std::vector<t_tile_rows>	chunks;
	std::vector<int>			dug;		// chunks that the GPU does not know yet
}	t_land;

static uint32_t	hash(int x, int y)
{
	uint32_t h = (uint32_t)x * 374761393u + (uint32_t)y * 668265263u;

	h = (h ^ (h >> 13)) * 1274126177u;
	return h ^ (h >> 16);
}

static int	chunk_index(const t_land *land, int x, int y)
{
	if (x < -land->half || x >= land->half || y < -land->half || y >= land->half)
		return -1;
	return (x + land->half) * 2 * land->half + y + land->half;
}

static bool	load(void *ctx, int x, int y, t_tile_rows *solid)
{
	const t_land	*land = (const t_land *)ctx;
	const int		index = chunk_index(land, x, y);

	if (index >= 0)
		*solid = land->chunks[index];
	return index >= 0;
}

static void	dig(void *ctx, int x, int y, const t_tile_rows *tiles)
{
	t_land		*land = (t_land *)ctx;
	const int	index = chunk_index(land, x, y);

	land->version++;
	if (index < 0)
		return;
	for (int i = 0; i < TILES_SIZE; i++)
		land->chunks[index].row[i] &= ~tiles->row[i];
	land->dug.push_back(index);
}

static uint32_t	version(void *ctx)
{
	return ((t_land *)ctx)->version;
}

static t_land	make_land(float radius)
{
	t_land land;

	land.half = (int)std::ceil(radius / TILES_SIZE) + 1;
	land.version = 1;
	land.chunks.assign(4 * land.half * land.half, t_tile_rows());
	for (int x = -land.half * TILES_SIZE; x < land.half * TILES_SIZE; x++)
		for (int y = -land.half * TILES_SIZE; y < land.half * TILES_SIZE; y++)
			if (hash(x, y) % 100 < STONES && std::max(std::abs(x), std::abs(y)) > 2)
				land.chunks[chunk_index(&land, x >> 4, y >> 4)].row[x & 15] |= 1 << (y & 15);
	return land;
}

/*** The war: the orders of stress_bench.cpp, for one or the other ***/

typedef struct s_war
{
	float	radius;
	bool	shots;				// guns and bombs
}	t_war;

static glm::vec2	player_at(int tick)
{
	return 0.5f + 2.0f * glm::vec2(std::cos(tick * 0.2f), std::sin(tick * 0.2f));
}

static t_shot	shot_at(int tick)
{
	t_shot shot = {};

	shot.pos = player_at(tick);
	shot.dir = glm::vec2(std::cos(tick * 0.37f), std::sin(tick * 0.37f));
	shot.bullets = 8;
	shot.spread = 0.2f;
	shot.speed = 60;
	shot.range = 40;
	shot.damage = 30;
	return shot;
}

static glm::vec2	bomb_at(int tick, float radius)
{
	return radius * 0.5f * glm::vec2(std::cos(tick * 1.11f), std::sin(tick * 1.11f));
}

static float	radius_for(int count)
{
	return std::max(20.0f, std::sqrt(count / DENSITY / (float)M_PI));
}

/*** The CPU side of the GPU crowd: what stays in the engine ***/

typedef struct s_bomb_place
{
	glm::vec2	pos;
	float		fuse;
}	t_bomb_place;

typedef struct s_world
{
	t_land						land;
	std::unique_ptr<t_tiles>	tiles;
	std::unique_ptr<t_flow>		flow;
	std::vector<t_bomb_place>	bombs;
	t_ecs_settings				settings;
	uint32_t					random;
	/* how long it took in the last tick */
	double						bomb_us, flow_us, send_us;
}	t_world;

static float	world_random(t_world *world, float min, float max)
{
	world->random ^= world->random << 13;
	world->random ^= world->random >> 17;
	world->random ^= world->random << 5;
	return min + (max - min) * (float)(world->random % 65536) / 65536.0f;
}

static void	explode(t_world *world, int index, t_gpu_crowd_orders *orders)
{
	const t_blast	blast = world->settings.bomb_blast;
	const glm::vec2	bomb = world->bombs[index].pos, middle = blast_middle(bomb);
	const float		reach = blast.length + 0.5f, across = blast_half_width(&blast);
	glm::vec2		way;

	tiles_dig_disc(world->tiles.get(), bomb, blast.radius);
	tiles_dig_box(world->tiles.get(), middle, glm::vec2(reach, across));
	tiles_dig_box(world->tiles.get(), middle, glm::vec2(across, reach));
	for (t_bomb_place &other : world->bombs)
		if (blast_power(&blast, bomb, other.pos, &way) > 0)
			other.fuse = std::min(other.fuse, 0.15f);
	orders->blasts.push_back({bomb, blast, world->settings.bomb_push});
}

/* The bombs are few and never move: they are on the CPU, that has the world to dig */
static void	run_bombs(t_world *world, t_gpu_crowd_orders *orders)
{
	for (size_t i = 0; i < world->bombs.size(); i++)
	{
		world->bombs[i].fuse -= ECS_DT;
		if (world->bombs[i].fuse > 0 || orders->blasts.size() == GPU_CROWD_MAX_BLASTS)
			continue;
		explode(world, i, orders);
		world->bombs[i].fuse = INFINITY;
	}
	world->bombs.erase(std::remove_if(world->bombs.begin(), world->bombs.end(),
		[](const t_bomb_place &bomb) { return bomb.fuse == INFINITY; }), world->bombs.end());
}

static void	add_bullets(t_world *world, const t_shot *shot, t_gpu_crowd_orders *orders)
{
	const t_pierce_odds odds = pierce_odds(&shot->pierce);

	for (int i = 0; i < shot->bullets; i++)
	{
		const float yaw = std::atan2(shot->dir.x, shot->dir.y) + world_random(world, -shot->spread, shot->spread);
		orders->bullets.push_back({shot->pos, shot->speed * glm::vec2(std::sin(yaw), std::cos(yaw)),
			shot->range, shot->damage, odds, 0, world->random, {}});
	}
}

static void	tick_gpu(t_world *world, t_gpu_crowd *crowd, const t_war *war, int tick)
{
	t_gpu_crowd_orders orders = {};

	orders.player = player_at(tick);
	orders.damage = world->settings.bomb_damage;
	orders.spawn_radius = war->radius;
	orders.spawn = crowd->events.death_count - crowd->spawned;

	/* a tick of the ECS digs after its flow field: the next one sees the holes */
	double start = now_us();
	const int builds = world->flow->builds;
	tiles_refresh(world->tiles.get());
	flow_update(world->flow.get(), world->tiles.get(), orders.player, world->settings.flow_radius);
	world->flow_us = now_us() - start;

	start = now_us();
	std::vector<int> dug;
	dug.swap(world->land.dug);		// the holes of the last tick
	if (war->shots)
	{
		const t_shot shot = shot_at(tick);
		add_bullets(world, &shot, &orders);
		if (tick % 5 == 0)
			world->bombs.push_back({bomb_at(tick, war->radius), world->settings.bomb_fuse});
		run_bombs(world, &orders);
	}
	world->bomb_us = now_us() - start;

	start = now_us();
	std::sort(dug.begin(), dug.end());
	dug.erase(std::unique(dug.begin(), dug.end()), dug.end());
	for (int index : dug)
		gpu_crowd_send_chunk(crowd, index, &world->land.chunks[index]);
	if (world->flow->builds != builds)
		gpu_crowd_send_flow(crowd, world->flow.get());
	world->send_us = now_us() - start;
	gpu_crowd_tick(crowd, &orders);
}

static void	tick_cpu(t_ecs *ecs, const t_war *war, int tick, int count)
{
	const t_shot	shot = shot_at(tick);
	const int		dead = count - ecs_count(ecs, COMP_CHASE);

	ecs_set_player(ecs, player_at(tick));
	if (war->shots)
	{
		ecs_send_shot(ecs, &shot);
		if (tick % 5 == 0)
			ecs_send_bomb(ecs, bomb_at(tick, war->radius));
	}
	if (dead > 0)
		ecs_send_walkers(ecs, dead, glm::vec2(0), war->radius);
	ecs_tick(ecs);
}

/* Both start from the same walkers: the ones of the ECS */
static t_ecs	*make_ecs(t_land *land, int count, float radius)
{
	t_ecs *ecs = ecs_create({land, version, load, dig});

	ecs_spawn_walkers(ecs, count, glm::vec2(0), radius);
	return ecs;
}

static void	make_world(t_world *world, const t_land &land)
{
	world->land = land;
	world->tiles.reset(new t_tiles());
	world->flow.reset(new t_flow());
	world->random = 2463534242u;
	tiles_init(world->tiles.get(), {&world->land, version, load, dig});
}

/*** Is it right ? ***/

typedef struct s_quality
{
	int		alive;
	int		nan;
	int		in_block;
	double	touching;		// pairs, for each walker
	double	deep;			// % of the walkers that are more than 0.1 block inside of another one
	double	mean;			// blocks, of the pairs that touch
	double	max;
	double	distance;		// to the player, mean of everybody
	double	closest;		// the 100 closest ones, mean
}	t_quality;

static t_quality	measure(const std::vector<glm::vec2> &places, t_land *land, glm::vec2 player)
{
	t_quality							quality = {};
	const int							side = 2 * land->half * TILES_SIZE;
	std::vector<std::vector<int>>		cells(side * side);
	std::unique_ptr<t_tiles>			tiles(new t_tiles());
	std::vector<float>					distances;
	std::vector<char>					deep(places.size());
	long								pairs = 0;

	tiles_init(tiles.get(), {land, version, load, dig});
	for (size_t i = 0; i < places.size(); i++)
	{
		const glm::vec2		pos = places[i];
		const glm::ivec2	cell = glm::ivec2(glm::floor(pos)) + side / 2;

		quality.alive++;
		if (!std::isfinite(pos.x) || !std::isfinite(pos.y))
		{
			quality.nan++;
			continue;
		}
		distances.push_back(glm::length(player - pos));
		quality.distance += distances.back();
		if (tiles_under_box(tiles.get(), pos, DIAMETER / 2))
			quality.in_block++;
		if (cell.x < 1 || cell.y < 1 || cell.x > side - 2 || cell.y > side - 2)
			continue;
		for (int x = cell.x - 1; x <= cell.x + 1; x++)
		for (int y = cell.y - 1; y <= cell.y + 1; y++)
			for (int other : cells[x * side + y])
			{
				const double inside = DIAMETER - glm::length(places[other] - pos);
				if (inside <= 0.001)			// float precision: they only touch
					continue;
				pairs++;
				quality.mean += inside;
				quality.max = std::max(quality.max, inside);
				if (inside > 0.1)
					deep[i] = deep[other] = 1;
			}
		cells[cell.x * side + cell.y].push_back(i);
	}
	const size_t close = std::min<size_t>(100, distances.size());
	std::partial_sort(distances.begin(), distances.begin() + close, distances.end());
	for (size_t i = 0; i < close; i++)
		quality.closest += distances[i] / close;
	quality.distance /= std::max<size_t>(1, distances.size());
	quality.mean /= std::max(1L, pairs);
	quality.touching = (double)pairs / places.size();
	quality.deep = 100.0 * std::count(deep.begin(), deep.end(), 1) / places.size();
	return quality;
}

static void	print_quality(const char *name, const t_quality &q)
{
	printf("  %-26s alive %7d  nan %d  in a block %d  pairs/walker %.3f  mean %.4f  max %.3f  deep %5.2f%%  to player %.2f, closest %.2f\n",
		name, q.alive, q.nan, q.in_block, q.touching, q.mean, q.max, q.deep, q.distance, q.closest);
	fflush(stdout);
}

typedef struct s_health_bytes
{
	int		hp;
	float	other[3];
}	t_health_bytes;

static std::vector<glm::vec2>	gpu_places(const t_gpu_crowd *crowd)
{
	const std::vector<glm::vec2>		all = gpu_crowd_read<glm::vec2>(crowd, BUF_POSITION, crowd->tick.count);
	const std::vector<t_health_bytes>	health = gpu_crowd_read<t_health_bytes>(crowd, BUF_HEALTH, crowd->tick.count);
	std::vector<glm::vec2>				alive;

	for (size_t i = 0; i < all.size(); i++)
		if (health[i].hp > 0)
			alive.push_back(all[i]);
	return alive;
}

static std::vector<glm::vec2>	cpu_places(const t_ecs *ecs)
{
	std::vector<glm::vec2> alive;

	ECS_EACH(ecs, id, COMP_CHASE)
		alive.push_back(ecs->position[id]);
	return alive;
}

static uint32_t	hash_places(const std::vector<glm::vec2> &places)
{
	uint32_t	hash = 2166136261u;

	for (const glm::vec2 &pos : places)
	{
		uint32_t bits[2];
		memcpy(bits, &pos, sizeof(bits));
		hash = (hash ^ bits[0]) * 16777619u;
		hash = (hash ^ bits[1]) * 16777619u;
	}
	return hash;
}

/*** Times ***/

typedef struct s_options
{
	t_gpu_crowd_settings	crowd;
	const char			*gpu = "NVIDIA";
	int					ticks = 200;
	bool				check = false;
	bool				sweep = false;		// check, and other ways to push
	bool				driver = false;
	bool				sync = false;		// waits for the GPU at each tick
	std::vector<int>	counts;
}	t_options;

/* What the others do with the card. Only for the NVIDIA one */
static std::string	gpu_load()
{
	char	line[256] = "?";
	FILE	*tool = popen("/usr/lib/wsl/lib/nvidia-smi --query-gpu=utilization.gpu,clocks.gr,power.draw,memory.used"
		" --format=csv,noheader 2>/dev/null", "r");

	if (tool && fgets(line, sizeof(line), tool))
		line[strcspn(line, "\n")] = 0;
	if (tool)
		pclose(tool);
	return line;
}

typedef struct s_times
{
	std::vector<double>	values;

	void	add(double value) { values.push_back(value); }
	double	mean() const
	{
		double sum = 0;
		for (double value : values)
			sum += value;
		return values.empty() ? 0 : sum / values.size();
	}
	double	slow(double part = 0.95)
	{
		std::sort(values.begin(), values.end());
		return values.empty() ? 0 : values[(size_t)((values.size() - 1) * part)];
	}
}	t_times;

/* How long to bring everything back, if the CPU wanted to see the walkers */
static void	time_reads(const t_gpu_crowd *crowd, int count)
{
	const char	*names[2] = {"positions", "poses"};
	const int	buffers[2] = {BUF_POSITION, BUF_POSE};
	const int	sizes[2] = {8, 16};

	printf("  reading it all back:");
	for (int i = 0; i < 2; i++)
	{
		t_times times;
		for (int n = 0; n < 5; n++)
		{
			glFinish();
			const double start = now_us();
			gpu_crowd_read<uint32_t>(crowd, buffers[i], count * sizes[i] / 4);
			times.add(now_us() - start);
		}
		printf(" %s (%.1f MB) %.0f us", names[i], count * sizes[i] / 1e6, times.slow(0.5));
	}
	printf("\n");
}

static void	bench(const t_options *options, int count)
{
	const t_war	war = {radius_for(count), true};
	t_land		land = make_land(war.radius);
	t_world		world;
	t_gpu_crowd		crowd;
	t_times		passes[PASS_COUNT], gpu, wall, bombs, flow, send, orders, wait;
	double		first_us = 0;

	make_world(&world, land);
	t_ecs *ecs = make_ecs(&land, count, war.radius);
	gpu_crowd_create(&crowd, ecs, count, world.land.chunks, world.land.half, options->crowd);
	ecs_free(ecs);
	glFinish();
	const std::string load_before = gpu_load();
	double begin = now_us();

	for (int tick = 0; tick < WARM_UP + options->ticks; tick++)
	{
		if (tick == WARM_UP)
		{
			glFinish();
			begin = now_us();
		}
		const double start = now_us();
		tick_gpu(&world, &crowd, &war, tick);
		const double given = now_us() - start;
		if (options->sync || tick == 0)
			glFinish();
		if (tick == 0)
			first_us = now_us() - start;
		if (tick < WARM_UP)
			continue;
		wall.add(now_us() - start);
		bombs.add(world.bomb_us);
		flow.add(world.flow_us);
		send.add(world.send_us);
		wait.add(crowd.back_wait_us);
		orders.add(given);
		if (tick < WARM_UP + GPU_CROWD_DELAY + 1)		// these timers are still the ones of the warm-up
			continue;
		double sum = 0;
		for (int i = 0; i < PASS_COUNT && options->crowd.timers; i++)
		{
			passes[i].add(crowd.pass_us[i]);
			sum += crowd.pass_us[i];
		}
		gpu.add(sum);
	}
	glFinish();
	const double real = (now_us() - begin) / options->ticks;

	printf("%8d walkers  %7.0f us per tick (%5.0f ticks/s)  one tick: mean %.0f 95%% %.0f  %s\n", count, real, 1e6 / real,
		wall.mean(), wall.slow(), options->sync ? "with glFinish" : "without waiting");
	printf("  gpu: mean %.0f 95%% %.0f max %.0f us ", gpu.mean(), gpu.slow(), gpu.slow(1));
	for (int i = 0; i < PASS_COUNT; i++)
		printf(" %s %.0f/%.0f", g_pass_names[i], passes[i].mean(), passes[i].slow());
	printf("\n  cpu: mean %.0f 95%% %.0f us  flow %.0f/%.0f  bombs %.0f/%.0f  sending chunks and flow %.0f/%.0f  waiting for the events %.0f/%.0f\n",
		orders.mean(), orders.slow(), flow.mean(), flow.slow(), bombs.mean(), bombs.slow(), send.mean(), send.slow(),
		wait.mean(), wait.slow());
	printf("  first tick %.1f ms  deaths %u  impacts %u  card before: %s, after: %s\n", first_us / 1000,
		crowd.events.death_count, crowd.events.impact_count, load_before.c_str(), gpu_load().c_str());
	time_reads(&crowd, count);
	const std::vector<glm::vec2> places = gpu_places(&crowd);
	print_quality("at the end", measure(places, &world.land, crowd.tick.player));
	printf("  places %08x\n", hash_places(places));
	fflush(stdout);
	gpu_crowd_free(&crowd);
}

/*** Comparison with the CPU ***/

static void	run_system(t_ecs *ecs, const char *name)
{
	for (int i = 0; i < g_system_count; i++)
		if (!strcmp(g_systems[i].name, name))
			g_systems[i].run(ecs);
}

/*
The rules that do not depend on the others (unstick, chase, move, rotate, animate): each walker must do the same thing.
Only a walker in a corner chooses at random.
*/
static void	check_rules(int count, int ticks)
{
	const t_war			war = {radius_for(count), false};
	t_land				land = make_land(war.radius);
	t_world				world;
	t_gpu_crowd				crowd;
	t_gpu_crowd_settings	settings;

	settings.push_passes = 0;
	make_world(&world, land);
	t_ecs *ecs = make_ecs(&land, count, war.radius);
	gpu_crowd_create(&crowd, ecs, count, world.land.chunks, world.land.half, settings);
	printf("The same rules, without the pushes: %d walkers\n", count);
	for (int tick = 0; tick < ticks; tick++)
	{
		ecs->player = player_at(tick);
		tiles_refresh(&ecs->tiles);
		for (const char *name : {"unstick", "flow", "chase", "move", "rotate", "animate"})
			run_system(ecs, name);
		tick_gpu(&world, &crowd, &war, tick);
		if (tick != 0 && tick != 9 && tick != ticks - 1)
			continue;
		const std::vector<glm::vec2>	places = gpu_crowd_read<glm::vec2>(&crowd, BUF_POSITION, count);
		const std::vector<glm::vec4>	anims = gpu_crowd_read<glm::vec4>(&crowd, BUF_ANIM, count);
		t_times							away;
		int								far = 0, turned = 0;
		for (int i = 0; i < count; i++)
		{
			away.add(glm::length(places[i] - ecs->position[i]));
			far += away.values.back() > 0.01;
			turned += std::abs(std::remainder(anims[i].x - ecs->rotation[i].yaw, 2 * (float)M_PI)) > 0.01
				|| std::abs(std::remainder(anims[i].z - ecs->render[i].phase, 2 * (float)M_PI)) > 0.01
				|| std::abs(anims[i].w - ecs->render[i].swing) > 0.01;
		}
		const double half_way = away.slow(0.5), nearly_all = away.slow(0.99);
		printf("  after %3d ticks: distance median %.6f, 99%% %.6f, more than 0.01 block: %d walkers (%.2f%%), other angles: %d\n",
			tick + 1, half_way, nearly_all, far, 100.0 * far / count, turned);
	}
	ecs_free(ecs);
	gpu_crowd_free(&crowd);
}

static void	run_gpu(int count, int ticks, const t_gpu_crowd_settings &settings, const char *name)
{
	const t_war	war = {radius_for(count), true};
	t_land		land = make_land(war.radius);
	t_world		world;
	t_gpu_crowd		crowd;

	make_world(&world, land);
	t_ecs *ecs = make_ecs(&land, count, war.radius);
	gpu_crowd_create(&crowd, ecs, count, world.land.chunks, world.land.half, settings);
	ecs_free(ecs);
	for (int tick = 0; tick < ticks; tick++)
		tick_gpu(&world, &crowd, &war, tick);
	const std::vector<glm::vec2> places = gpu_places(&crowd);
	print_quality(name, measure(places, &world.land, crowd.tick.player));
	printf("%30s deaths %u, places %08x\n", "", crowd.events.death_count, hash_places(places));
	gpu_crowd_free(&crowd);
}

/* The whole war on both, then the ways to push of the GPU */
static void	check_war(const t_options *options, int count)
{
	const int	ticks = options->ticks;
	const t_war	war = {radius_for(count), true};
	t_land		land = make_land(war.radius);
	t_ecs		*ecs = make_ecs(&land, count, war.radius);

	printf("The war, %d walkers, after %d ticks\n", count, ticks);
	print_quality("start", measure(cpu_places(ecs), &land, player_at(0)));
	for (int tick = 0; tick < ticks; tick++)
		tick_cpu(ecs, &war, tick, count);
	print_quality("CPU, 4 passes", measure(cpu_places(ecs), &land, ecs->player));
	printf("%30s deaths %d\n", "", ecs->death_count);
	ecs_free(ecs);

	/* the first way is done twice: the hash of the places must be the same */
	const struct { int passes; bool sort; float relax, average; } ways[] = {
		{8, false, 1, 0}, {8, false, 1, 0}, {4, false, 1, 0}, {4, true, 1, 0}, {4, false, 0.7f, 0}, {4, false, 0.5f, 0}, {4, false, 1.5f, 1},
		{4, false, 1.5f, 0.5f}, {2, false, 1, 0}, {8, false, 0.7f, 0}, {8, false, 1.5f, 0.5f},
		{16, false, 0.7f, 0}, {16, false, 1.5f, 0.5f}};
	int left = options->sweep ? 100 : 2;
	for (const auto &way : ways)
	{
		t_gpu_crowd_settings	settings = options->crowd;
		char				name[64];

		if (left-- == 0)
			break;
		if (options->sweep)
		{
			settings.push_passes = way.passes;
			settings.grid_each_pass = way.sort;
			settings.relax = way.relax;
			settings.average = way.average;
		}
		snprintf(name, sizeof(name), "GPU %d x%.1f mean %.1f%s", settings.push_passes, settings.relax, settings.average,
			settings.grid_each_pass ? " sort" : "");
		run_gpu(count, options->ticks, settings, name);
	}
}

/*** ***/

static t_options	read_options(int argc, char **argv)
{
	t_options options;

	for (int i = 1; i < argc; i++)
	{
		const std::string	name = argv[i];
		const char			*value = i + 1 < argc ? argv[i + 1] : "";

		if (name == "check" || name == "sweep")
		{
			options.check = true;
			options.sweep = name == "sweep";
		}
		else if (name == "driver")
			options.driver = true;
		else if (name == "--resort")
			options.crowd.grid_each_pass = true;
		else if (name == "--parallel-bullets")
			options.crowd.bullets_in_order = false;
		else if (name == "--no-timers")
			options.crowd.timers = false;
		else if (name == "--sync")
			options.sync = true;
		else if (name[0] != '-')
			options.counts.push_back(std::max(1, std::min(atoi(argv[i]), ECS_MAX_ENTITIES)));
		else
		{
			i++;
			if (name == "--gpu")
				options.gpu = value;
			else if (name == "--ticks")
				options.ticks = std::max(10, atoi(value));
			else if (name == "--passes")
				options.crowd.push_passes = atoi(value);
			else if (name == "--relax")
				options.crowd.relax = atof(value);
			else if (name == "--average")
				options.crowd.average = atof(value);
			else
			{
				fprintf(stderr, "%s ? See the top of bench/gpu/gpu_bench.cpp\n", name.c_str());
				exit(1);
			}
		}
	}
	if (options.counts.empty())
		options.counts = options.check ? std::vector<int>{16384} : std::vector<int>{65536, 262144, 1000000};
	return options;
}

int	main(int argc, char **argv)
{
	const t_options options = read_options(argc, argv);

	if (!context_open(options.gpu))
		return 1;
	printf("%s, OpenGL %s\n", context_gpu(), glGetString(GL_VERSION));
	if (!strstr(context_gpu(), options.gpu))
		printf("WARNING: %s was asked\n", options.gpu);
	if (options.driver)
		check_driver();
	for (int count : options.driver ? std::vector<int>() : options.counts)
	{
		if (!options.check)
		{
			bench(&options, count);
			continue;
		}
		check_rules(count, 100);
		check_war(&options, count);
	}
	if (glGetError() != GL_NO_ERROR)
		printf("WARNING: there was an OpenGL error\n");
	context_close();
	return 0;
}
