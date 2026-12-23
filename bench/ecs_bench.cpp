/*
How long an ECS tick takes in the real world: chunks, chunk thread, player.
	make bench
"places" is a hash of where every walker ended: the same number before and after
a change of the ECS means that the walkers did exactly the same thing.
*/
#include <classes/Game/Simulation.hpp>

#include <algorithm>
#include <chrono>
#include <cstdio>
#include <cstring>
#include <iostream>
#include <sstream>

#define TICKS 200

static double	now_us()
{
	return std::chrono::duration<double, std::micro>(
		std::chrono::steady_clock::now().time_since_epoch()).count();
}

static uint32_t	hash_places(Simulation &sim)
{
	uint32_t hash = 2166136261u;

	for (const glm::vec2 &pos : sim.entityPositions())
	{
		uint32_t bits[2];
		memcpy(bits, &pos, sizeof(bits));
		hash = (hash ^ bits[0]) * 16777619u;
		hash = (hash ^ bits[1]) * 16777619u;
	}
	return hash;
}

static void	bench(const char *name, int count, float radius, int stone_percent,
				int chase, bool changing = false)
{
	Params				params;
	std::vector<double>	times;
	double				total = 0;

	params.world.seed = 42;
	params.world.stone_percent = stone_percent;
	params.ecs.chase = chase;
	params.entities_count = count;
	params.entities_radius = radius;
	Simulation sim(params);
	if (!sim.waitForChunks(60))
	{
		printf("%-10s the chunks are not ready\n", name);
		return;
	}
	for (int i = 0; i < TICKS; i++)
	{
		if (changing)		// as if a chunk was made or dug during every tick
			AChunk::worldVersion++;
		const double start = now_us();
		sim.ecsTicks(1);
		times.push_back(now_us() - start);
		total += times.back();
	}
	std::sort(times.begin(), times.end());
	printf("%-10s %-8s %5d walkers  mean %9.1f us  median %9.1f us  worst %9.1f us  places %08x\n",
		name, chase == CHASE_LINE ? "straight" : "flow", count, total / TICKS, times[TICKS / 2], times.back(), hash_places(sim));
}

int	main()
{
	std::ostringstream	quiet;
	std::streambuf		*out = std::cout.rdbuf(quiet.rdbuf());	// the engine talks a lot

	for (int chase : {CHASE_LINE, CHASE_FLOW})
	{
		bench("few", 100, 60, 5, chase);
		bench("spread", 1000, 200, 5, chase);
		bench("full", 4096, 250, 5, chase);
		bench("crowd", 4096, 60, 5, chase);
		bench("stones", 4096, 200, 20, chase);
		bench("changing", 4096, 250, 5, chase, true);
	}
	std::cout.rdbuf(out);
	return 0;
}
