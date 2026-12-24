/*
What can the GPU do for the crowd ? The scenario of bench/stress_bench.cpp, in compute shaders, without a window.
	make bench-gpu										the times, on the NVIDIA card
	make bench-gpu ARGS="--gpu AMD 65536"				on the other card, only this number of walkers
	make bench-gpu ARGS=check							compares it with the ECS of the CPU
	make bench-gpu ARGS="sweep --ticks 600 16384"		the same, then other ways to push. 600 ticks: the crowd is around the player
	make bench-gpu ARGS="driver --gpu AMD"				the problems of the driver, see Driver.hpp
Options: --kinds (runners and brutes too), --giants (1%), --puddles (--spit, and they stay 5 s), --fire, --rivals (two camps that fight), --hunt (--rivals, and they look for each other), --poison (the bombs leave gas), --wary (--poison, and 70% go around it), --leap (30%), --healers (10%), --rise (2 s to climb out of the ground), --stagger (a hit stops them 0.4 s), --burst (20% explode when they die), --bodies (the dead stay 20 s), --bullets N (in each tick, 8), --far RADIUS, --all (all of these), --ticks N, --passes N, --relax X, --average X, --resort, --parallel-bullets, --no-timers, --sync
What the numbers say: docs/gpu.md
*/
#include "Context.hpp"
#include "Driver.hpp"

#include <classes/ECS/Systems.hpp>
#include <classes/Gpu/GpuCrowd.hpp>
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
#define DELAY		3			// ticks before the events are read: the CPU never waits, even at full speed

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
	int							window;		// chunks loaded around the player, 0: all of them
	glm::ivec2					center;		// chunk of the player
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

	if (index < 0 || (land->window && std::max(std::abs(x - land->center.x), std::abs(y - land->center.y)) > land->window))
		return false;
	*solid = land->chunks[index];
	return true;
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
}

static uint32_t	version(void *ctx)
{
	return ((t_land *)ctx)->version;
}

/* --spit: everybody spits, from further than in the game. One walker out of five is around the player, on a land without
   a stone: from far away there is always one that hides the player */
static bool	g_spit = false;
static int	g_puddles = 0;			// --puddles, seconds

static t_land	make_land(float radius)
{
	t_land land = {};

	land.half = (int)std::ceil(radius / TILES_SIZE) + 1;
	land.version = 1;
	land.chunks.assign(4 * land.half * land.half, t_tile_rows());
	for (int x = -land.half * TILES_SIZE; x < land.half * TILES_SIZE; x++)
		for (int y = -land.half * TILES_SIZE; y < land.half * TILES_SIZE; y++)
			if (hash(x, y) % 100 < (g_spit ? 0 : STONES) && std::max(std::abs(x), std::abs(y)) > 2)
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

static int	g_bullets = 8;			// --bullets, in each tick. More than 8: all around the player

static t_shot	shot_at(int tick)
{
	t_shot shot = {};

	shot.pos = player_at(tick);
	shot.dir = glm::vec2(std::cos(tick * 0.37f), std::sin(tick * 0.37f));
	shot.bullets = g_bullets;
	shot.spread = g_bullets > 8 ? (float)M_PI : 0.2f;
	shot.speed = 60;
	shot.range = 40;
	shot.damage = 30;
	return shot;
}

static float	g_poison = 0;			// --poison, hp per second

static glm::vec2	bomb_at(int tick, float radius)
{
	return radius * 0.5f * glm::vec2(std::cos(tick * 1.11f), std::sin(tick * 1.11f));
}

static float	radius_for(int count)
{
	return std::max(20.0f, std::sqrt(count / DENSITY / (float)M_PI));
}

/* The same orders for both: with a driver, ecs_tick is the GPU crowd. dead: how many must come back */
static void	tick_war(t_ecs *ecs, const t_war *war, int tick, int dead)
{
	const t_shot	shot = shot_at(tick);

	ecs_set_player(ecs, player_at(tick));
	if (war->shots)
	{
		ecs_send_shot(ecs, &shot);
		if (tick % 5 == 0)
			ecs_send_bomb(ecs, bomb_at(tick, war->radius));
		/* the gas is only known around the player */
		if (tick % 5 == 0 && g_poison > 0)
			ecs_send_bomb(ecs, player_at(tick) + bomb_at(tick, 120 + tick % 80));
	}
	if (dead > 0)
		ecs_send_walkers(ecs, dead, glm::vec2(0), war->radius);
	ecs_tick(ecs);
}

static bool	g_kinds = false;		// --kinds
static int	g_bodies = 0;			// --bodies, seconds
static int	g_rivals = 0;			// --rivals, % in the second camp
static int	g_healers = 0;			// --healers, %
static int	g_rise = 0;				// --rise, seconds
static float	g_stagger = 0;		// --stagger, seconds
static int	g_hunt = 0;				// --hunt, blocks
static int	g_wary = 0;				// --wary, %
static int	g_leap = 0;				// --leap, %
static int	g_burst = 0;			// --burst, % of exploders
static int	g_giants = 0;			// --giants, %
static bool	g_fire = false;			// --fire
static int	g_far = 0;				// --far: radius of the big flow field

/* --fire: one walker out of ten burns at the start, or the bombs would only reach a few of them */
static void	light_fires(t_gpu_crowd *crowd, int count)
{
	std::vector<uint32_t> chases = gpu_crowd_read<uint32_t>(crowd, BUF_CHASE, count * 8);

	for (int i = 0; i < count; i += 10)
		chases[i * 8 + 7] |= (uint32_t)(4 * ECS_TICK_RATE) << 8;
	glNamedBufferSubData(crowd->buffers[BUF_CHASE], 0, chases.size() * sizeof(uint32_t), chases.data());
}

static int	count_spits(const t_gpu_crowd *crowd)
{
	std::vector<float>	spits(GPU_CROWD_MAX_SPITS * 6 + 2);
	int					flying = 0;

	glGetNamedBufferSubData(crowd->spits, 0, spits.size() * sizeof(float), spits.data());
	for (size_t i = 7; i < spits.size(); i += 6)
		flying += spits[i] > 0;
	return flying;
}

static int	count_fires(const t_gpu_crowd *crowd, int count)
{
	const std::vector<uint32_t>	chases = gpu_crowd_read<uint32_t>(crowd, BUF_CHASE, count * 8);
	int							fires = 0;

	for (int i = 0; i < count; i++)
		fires += chases[i * 8 + 7] >> 8 > 0;
	return fires;
}

/* Both start from the same walkers: the ones of the ECS */
static t_ecs	*make_ecs(t_land *land, int count, float radius)
{
	t_ecs *ecs = ecs_create({land, version, load, dig});

	ecs->settings.walker_damage = 1;
	ecs->settings.flow_far = g_far;
	ecs->settings.burn_time = g_fire ? 4 : 0;
	if (g_spit)
		ecs->settings.spitters = 100, ecs->settings.spit_range = 60;
	ecs->settings.puddle_time = g_puddles;
	ecs->settings.burn_damage = 0.1f;			// they burn for a long time: more fires at once
	ecs->settings.walker_giants = g_giants;
	ecs->settings.exploders = g_burst;
	ecs->settings.hunt_range = g_hunt;
	ecs->settings.wary = g_wary;
	ecs->settings.leapers = g_leap;
	ecs->settings.poison_damage = g_poison, ecs->settings.poison_time = 20;
	ecs->settings.stagger_time = g_stagger;
	ecs->settings.rise_time = g_rise;
	ecs->settings.healers = g_healers;
	ecs->settings.rivals = g_rivals;
	ecs->settings.bodies_time = g_bodies;
	if (g_kinds)
		ecs->settings.walker_runners = 25, ecs->settings.walker_brutes = 5;
	const int close = g_spit || g_poison > 0 ? count / 5 : 0;		// or nobody is near the player before a long time
	ecs_spawn_walkers(ecs, close, glm::vec2(0), radius * 0.22f);
	ecs_spawn_walkers(ecs, count - close, glm::vec2(0), radius);
	return ecs;
}

/* The window has the whole land, wherever the player is */
static t_gpu_crowd	*make_crowd(t_ecs *ecs, const t_land *land, int count, t_gpu_crowd_settings settings)
{
	settings.delay = DELAY;
	settings.bodies = g_bodies > 0 ? count : 0;
	t_gpu_crowd *crowd = gpu_crowd_create(ecs, count, land->window ? land->window : land->half + 1, settings);

	if (!crowd)
	{
		fprintf(stderr, "this card cannot run the crowd\n");
		exit(1);
	}
	return crowd;
}

static double	system_time(const t_ecs *ecs, const char *name)
{
	for (int i = 0; i < g_system_count; i++)
		if (!strcmp(g_systems[i].name, name))
			return ecs->system_us[i];
	return 0;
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

typedef struct s_place
{
	glm::vec2	pos;
	float		radius;
}	t_place;

static t_quality	measure(const std::vector<t_place> &places, t_land *land, glm::vec2 player)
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
		const glm::vec2		pos = places[i].pos;
		const glm::ivec2	cell = glm::ivec2(glm::floor(pos)) + side / 2;

		quality.alive++;
		if (!std::isfinite(pos.x) || !std::isfinite(pos.y))
		{
			quality.nan++;
			continue;
		}
		distances.push_back(glm::length(player - pos));
		quality.distance += distances.back();
		if (tiles_under_box(tiles.get(), pos, wall_radius(places[i].radius)))
			quality.in_block++;
		const int reach = g_giants > 0 ? 2 : 1;
		if (cell.x < reach || cell.y < reach || cell.x >= side - reach || cell.y >= side - reach)
			continue;
		for (int x = cell.x - reach; x <= cell.x + reach; x++)
		for (int y = cell.y - reach; y <= cell.y + reach; y++)
			for (int other : cells[x * side + y])
			{
				const double inside = places[i].radius + places[other].radius - glm::length(places[other].pos - pos);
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

static std::vector<t_place>	gpu_places(const t_gpu_crowd *crowd)
{
	const std::vector<glm::vec2>		all = gpu_crowd_read<glm::vec2>(crowd, BUF_POSITION, crowd->tick.count);
	const std::vector<t_health_bytes>	health = gpu_crowd_read<t_health_bytes>(crowd, BUF_HEALTH, crowd->tick.count);
	const std::vector<float>			chases = gpu_crowd_read<float>(crowd, BUF_CHASE, crowd->tick.count * 8);
	std::vector<t_place>				alive;

	for (size_t i = 0; i < all.size(); i++)
		if (health[i].hp > 0)
			alive.push_back({all[i], chases[i * 8 + 6]});
	return alive;
}

static std::vector<t_place>	cpu_places(const t_ecs *ecs)
{
	std::vector<t_place> alive;

	ECS_EACH(ecs, id, COMP_CHASE)
		alive.push_back({ecs->position[id], ecs->collider[id].radius});
	return alive;
}

static uint32_t	hash_places(const std::vector<t_place> &places)
{
	uint32_t	hash = 2166136261u;

	for (const t_place &place : places)
	{
		uint32_t bits[2];
		memcpy(bits, &place.pos, sizeof(bits));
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
	t_times		passes[PASS_COUNT], gpu, wall, bombs, flow, send, orders, wait;
	double		first_us = 0;

	t_ecs		*ecs = make_ecs(&land, count, war.radius);
	t_gpu_crowd	*crowd = make_crowd(ecs, &land, count, options->crowd);
	glFinish();
	const std::string load_before = gpu_load();
	double begin = now_us();

	for (int tick = 0; tick < WARM_UP + options->ticks; tick++)
	{
		if (tick == WARM_UP)
		{
			if (g_fire)
				light_fires(crowd, count);
			glFinish();
			begin = now_us();
		}
		const double start = now_us();
		tick_war(ecs, &war, tick, count - gpu_crowd_alive(crowd));
		const double given = now_us() - start;
		if (options->sync || tick == 0)
			glFinish();
		if (tick == 0)
			first_us = now_us() - start;
		if (tick < WARM_UP)
			continue;
		wall.add(now_us() - start);
		bombs.add(system_time(ecs, "bomb"));
		flow.add(system_time(ecs, "flow"));
		send.add(crowd->send_us);
		wait.add(crowd->back_wait_us);
		orders.add(given);
		if (tick < WARM_UP + GPU_CROWD_MAX_DELAY + 1)		// these timers are still the ones of the warm-up
			continue;
		double sum = 0;
		for (int i = 0; i < PASS_COUNT && options->crowd.timers; i++)
		{
			passes[i].add(crowd->pass_us[i]);
			sum += crowd->pass_us[i];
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
	if (g_spit)
		printf("  %d spits in the air or on the ground at the end, %u hits, %u ticks in a puddle\n", count_spits(crowd),
			crowd->events.spit_hits, crowd->events.puddle_hits);
	if (g_fire)
		printf("  %d burn at the end\n", count_fires(crowd, count));
	printf("  first tick %.1f ms  deaths %u  impacts %u  card before: %s, after: %s\n", first_us / 1000,
		crowd->events.death_count, crowd->events.impact_count, load_before.c_str(), gpu_load().c_str());
	time_reads(crowd, count);
	const std::vector<t_place> places = gpu_places(crowd);
	print_quality("at the end", measure(places, &land, crowd->tick.player));
	printf("  places %08x\n", hash_places(places));
	fflush(stdout);
	gpu_crowd_free(crowd, ecs);
	ecs_free(ecs);
}

/*** Comparison with the CPU ***/

static void	run_system(t_ecs *ecs, const char *name)
{
	for (int i = 0; i < g_system_count; i++)
		if (!strcmp(g_systems[i].name, name))
			g_systems[i].run(ecs);
}

/* No field knows the way from there */
static bool	is_lost(const t_ecs *ecs, glm::vec2 pos)
{
	for (const t_flow *flow : {&ecs->flow, &ecs->far_flow.fields[ecs->far_flow.ready]})
		if (flow_cost(flow, pos) != FLOW_UNKNOWN && flow_cost(flow, pos) != FLOW_WALL)
			return false;
	return true;
}

/*
The rules that do not depend on the others (unstick, chase, move, rotate, animate): each walker must do the same thing.
Only a walker in a corner chooses at random.
window: 0, or the chunks loaded around a player that walks across the land. The walkers behind stay in chunks that are gone.
attacked: the player stands still. Else it is too fast to be hit.
*/
static void	check_rules(int count, int ticks, int window, bool attacked)
{
	const t_war				war = {radius_for(count), false};
	t_land					land = make_land(war.radius + (window ? ticks : 0));
	t_gpu_crowd_settings	settings;

	land.window = window;
	land.version++;
	settings.push_passes = 0;
	t_ecs		*ecs = make_ecs(&land, count, war.radius), *ecs_gpu = make_ecs(&land, count, war.radius);
	if (g_far)						// or nobody would be far enough to use it
		ecs->settings.flow_radius = ecs_gpu->settings.flow_radius = FLOW_MIN_RADIUS;
	for (t_ecs *one : {ecs, ecs_gpu})
	{
		one->settings.spitters = 60, one->settings.spit_range = 30, one->settings.puddle_time = g_puddles;
		/* each one follows the others: the last bit of a float is a block after 60 ticks. See gpu_hunt_as_the_cpu */
		one->settings.hunt_range = 0;
	}
	t_gpu_crowd	*crowd = make_crowd(ecs_gpu, &land, count, settings);
	printf("The same rules, without the pushes: %d walkers%s\n", count, window ? ", the player walks to other chunks" : "");
	std::vector<char> corner(count), random(count);		// random: it chose its way at random once
	/* the big field is not there in the first ticks: who is in a corner would choose at random */
	for (int i = 0; g_far && i <= FLOW_FAR_TICKS; i++)
		run_system(ecs, "flow"), run_system(ecs_gpu, "flow");
	for (int tick = 0; tick < ticks; tick++)
	{
		const glm::vec2		player = window ? (float)tick * glm::vec2(-0.9f, 0.6f) : player_at(attacked ? 0 : tick);
		const glm::ivec2	center = glm::ivec2(glm::floor(player)) >> 4;

		if (window && center != land.center)
			land.version++;
		land.center = center;
		ecs->tick++;
		ecs->player = player;
		tiles_refresh(&ecs->tiles);
		for (int i = 0; i < count; i++)
			corner[i] = ecs->collider[i].hit.x && ecs->collider[i].hit.y;
		for (const char *name : {"camps", "unstick", "flow"})
			run_system(ecs, name);
		for (int i = 0; i < count; i++)
			random[i] |= corner[i] && is_lost(ecs, ecs->position[i]);
		for (const char *name : {"chase", "move", "rotate", "attack", "spit", "animate"})
			run_system(ecs, name);
		ecs_set_player(ecs_gpu, player);
		ecs_tick(ecs_gpu);
		if (tick != 0 && tick != 9 && tick != ticks - 1)
			continue;
		const std::vector<glm::vec2>	places = gpu_crowd_read<glm::vec2>(crowd, BUF_POSITION, count);
		const std::vector<glm::vec4>	anims = gpu_crowd_read<glm::vec4>(crowd, BUF_ANIM, count);
		t_times							away;
		int								far = 0, far_random = 0, turned = 0;
		for (int i = 0; i < count; i++)
		{
			/* nobody is pushed here: who is exactly on the player turns around it, and the last bit of a float says where */
			if (glm::distance(ecs->position[i], player) < PLAYER_RADIUS && glm::distance(places[i], player) < PLAYER_RADIUS)
				continue;
			away.add(glm::length(places[i] - ecs->position[i]));
			far += away.values.back() > 0.01;
			far_random += away.values.back() > 0.01 && random[i];
			/* where nothing is loaded every way is blocked, as in a corner: it does not move, but looks around at random */
			if (tiles_under_box(&ecs->tiles, ecs->position[i], ecs->collider[i].radius) & TILE_UNLOADED)
				continue;
			/* nobody is pushed here, so they run through the player: exactly half a turn, by the left or by the right ?
			   Only the last bit of a float says it */
			if (glm::distance(ecs->position[i], player) < PLAYER_RADIUS)
				continue;
			turned += std::abs(std::remainder(anims[i].x - ecs->rotation[i].yaw, 2 * (float)M_PI)) > 0.01
				|| std::abs(std::remainder(anims[i].z - ecs->render[i].phase, 2 * (float)M_PI)) > 0.01
				|| std::abs(anims[i].w - ecs->render[i].swing) > 0.01;
		}
		const double half_way = away.slow(0.5), nearly_all = away.slow(0.99);
		printf("  after %3d ticks: distance median %.6f, 99%% %.6f, more than 0.01 block: %d walkers (%.2f%%), %d of them chose at random, other angles: %d\n",
			tick + 1, half_way, nearly_all, far, 100.0 * far / count, far_random, turned);
		const t_gpu_events				events = gpu_crowd_read<t_gpu_events>(crowd, BUF_EVENTS, 1)[0];
		int								spits = 0;
		ECS_EACH(ecs, id, COMP_SPIT)
			spits++;
		printf("                   blows to the player: CPU %.2f, GPU %.2f. Spits: in the air CPU %d, GPU %d, hits CPU %u, GPU %u, ticks in a puddle CPU %u, GPU %u\n",
			(double)ecs->blows / BLOW_UNIT, (double)events.blows / BLOW_UNIT, spits, count_spits(crowd), ecs->spit_hits,
			events.spit_hits, ecs->puddle_hits, events.puddle_hits);
	}
	gpu_crowd_free(crowd, ecs_gpu);
	ecs_free(ecs_gpu);
	ecs_free(ecs);
}

static void	run_gpu(int count, int ticks, const t_gpu_crowd_settings &settings, const char *name)
{
	const t_war	war = {radius_for(count), true};
	t_land		land = make_land(war.radius);
	t_ecs		*ecs = make_ecs(&land, count, war.radius);
	t_gpu_crowd	*crowd = make_crowd(ecs, &land, count, settings);

	for (int tick = 0; tick < ticks; tick++)
		tick_war(ecs, &war, tick, count - gpu_crowd_alive(crowd));
	const std::vector<t_place> places = gpu_places(crowd);
	print_quality(name, measure(places, &land, crowd->tick.player));
	printf("%30s deaths %u, places %08x\n", "", crowd->events.death_count, hash_places(places));
	gpu_crowd_free(crowd, ecs);
	ecs_free(ecs);
}

/*
A dense crowd that does not move, a bomb in the middle, and the fire goes from one to another. Who touches a fire always
catches it: the same walkers must burn in the same ticks. No pushes: they are not the same on both.
*/
static void	check_fire(int count)
{
	const float				radius = std::sqrt(count / 4.0f / (float)M_PI);
	const glm::vec2			player(radius + 5, 0);
	t_land					land = make_land(2 * radius + 10);
	t_gpu_crowd_settings	settings;
	t_ecs					*both[2];
	int						different = 0, most = 0, burnt = 0;

	settings.push_passes = 1;
	settings.relax = 0;
	for (t_ecs *&ecs : both)
	{
		ecs = ecs_create({&land, version, load, dig});
		ecs->settings.walker_speed = glm::vec2(0);
		ecs->settings.walker_health = 1000;
		ecs->settings.bomb_push = ecs->settings.bomb_fuse = 0;
		ecs->settings.burn_time = 1;
		ecs->settings.burn_spread = ECS_TICK_RATE;
		ecs_spawn_walkers(ecs, count, glm::vec2(0), radius);
		ecs_set_player(ecs, player);
		ecs->player = player;
	}
	t_ecs		*ecs = both[0];
	t_gpu_crowd	*crowd = make_crowd(both[1], &land, count, settings);
	for (int tick = 0; tick < 60; tick++)
	{
		/* not in the first tick: they share the land, and both must first take their walkers out of the blocks */
		for (t_ecs *one : both)
			if (tick == 1)
				ecs_spawn_bomb(one, glm::vec2(0.5f));
		tiles_refresh(&ecs->tiles);
		for (const char *name : {"unstick", "flow", "chase", "move"})
			run_system(ecs, name);
		crowd_sort(ecs);
		crowd_find_pairs(ecs);
		crowd_spread_fire(ecs);
		for (const char *name : {"bomb", "fire", "health"})
			run_system(ecs, name);
		ecs_tick(both[1]);
		const std::vector<uint32_t>	chases = gpu_crowd_read<uint32_t>(crowd, BUF_CHASE, count * 8);
		int							burning = 0;
		for (int i = 0; i < count; i++)
		{
			burning += ecs->health[i].burn > 0;
			different += ecs->health[i].burn != (int)(chases[i * 8 + 7] >> 8);
		}
		most = std::max(most, burning);
	}
	for (int i = 0; i < count; i++)
		burnt += ecs->health[i].hp < 999.99f;
	printf("The fire: %d walkers, %d were hurt, at most %d burn at once. Different: %d (walkers x 60 ticks)\n",
		count, burnt, most, different);
	gpu_crowd_free(crowd, both[1]);
	for (t_ecs *one : both)
		ecs_free(one);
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
		tick_war(ecs, &war, tick, count - ecs_count(ecs, COMP_CHASE));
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
		else if (name == "--all")
			g_kinds = g_spit = g_fire = true, g_giants = 1, g_burst = 20, g_rivals = 50, g_healers = 10, g_hunt = 6, g_poison = 50, g_wary = 70, g_leap = 30, g_rise = 2, g_stagger = 0.4f, g_bodies = 20, g_puddles = 5, g_far = FLOW_FAR_RADIUS;
		else if (name == "--bullets" && i + 1 < argc)
			g_bullets = std::max(0, atoi(argv[++i]));
		else if (name == "--bodies")
			g_bodies = 20;
		else if (name == "--rivals")
			g_rivals = 50;
		else if (name == "--healers")
			g_healers = 10;
		else if (name == "--rise")
			g_rise = 2;
		else if (name == "--stagger")
			g_stagger = 0.4f;
		else if (name == "--hunt")
			g_rivals = 50, g_hunt = 6;
		else if (name == "--poison")
			g_poison = 50;
		else if (name == "--wary")
			g_poison = 50, g_wary = 70;
		else if (name == "--leap")
			g_leap = 30;
		else if (name == "--burst")
			g_burst = 20;
		else if (name == "--giants")
			g_giants = 1;
		else if (name == "--kinds")
			g_kinds = true;
		else if (name == "--puddles")
			g_spit = true, g_puddles = 5;
		else if (name == "--spit")
			g_spit = true;
		else if (name == "--fire")
			g_fire = true;
		else if (name == "--sync")
			options.sync = true;
		else if (name[0] != '-')
			options.counts.push_back(std::max(1, std::min(atoi(argv[i]), ECS_MAX_ENTITIES)));
		else
		{
			i++;
			if (name == "--gpu")
				options.gpu = value;
			else if (name == "--far")
				g_far = atoi(value);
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
		check_rules(count, 100, 0, false);
		check_rules(count, 100, 5, false);
		check_fire(4000);
		check_rules(1000, 200, 0, true);
		check_war(&options, count);
	}
	if (glGetError() != GL_NO_ERROR)
		printf("WARNING: there was an OpenGL error\n");
	context_close();
	return 0;
}
