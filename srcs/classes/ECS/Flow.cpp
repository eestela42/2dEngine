#include <classes/ECS/Flow.hpp>

#include <algorithm>
#include <cmath>

/* The 8 arrows. The opposite of i is i ^ 1. The 4 first ones are straight. */
static const glm::ivec2	g_ways[8] = {{1, 0}, {-1, 0}, {0, 1}, {0, -1}, {1, 1}, {-1, -1}, {1, -1}, {-1, 1}};

static int	place_of(glm::ivec2 tile)
{
	return tile.x * FLOW_SIDE + tile.y;
}

/*** Making it ***/

/* Copies the walls. Around them, one line of walls: the rest never leaves the area. */
static void	read_walls(t_flow *flow, t_tiles *tiles)
{
	const int chunks = (flow->side - 2) / TILES_SIZE;

	for (int x = 0; x < flow->side; x++)
	{
		std::fill_n(&flow->cost[x * FLOW_SIDE], flow->side, FLOW_WALL);
		std::fill_n(&flow->arrow[x * FLOW_SIDE], flow->side, FLOW_NO_ARROW);
	}
	for (int i = 0; i < chunks; i++)
	for (int j = 0; j < chunks; j++)
	{
		const glm::ivec2	first(1 + i * TILES_SIZE, 1 + j * TILES_SIZE);
		const glm::ivec2	world = flow->corner + first;
		const t_tile_rows	*solid = tiles_of_chunk(tiles, world.x >> 4, world.y >> 4);

		if (!solid)			// not loaded: nobody can walk there
			continue;
		for (int x = 0; x < TILES_SIZE; x++)
		for (int y = 0; y < TILES_SIZE; y++)
			if (!(solid->row[x] >> y & 1))
				flow->cost[place_of(first + glm::ivec2(x, y))] = FLOW_UNKNOWN;
	}
}

/*
From the player, always the closest block first. A step costs 5 or 7, so what waits is never more than 7 further:
8 lists, one for each cost, replace the sorted queue of the usual Dijkstra.
*/
static void	spread(t_flow *flow, glm::ivec2 start)
{
	const int	lists = FLOW_DIAGONAL + 1;
	int			*cost = flow->cost;
	int			left = 1;

	for (std::vector<int> &list : flow->waiting)
		list.clear();
	cost[place_of(start)] = FLOW_START;
	flow->waiting[FLOW_START % lists].push_back(place_of(start));
	for (int now = FLOW_START; left > 0; now++)
	{
		std::vector<int> &list = flow->waiting[now % lists];

		for (const int place : list)
		{
			if (cost[place] != now)		// a shorter way was found after it was put here
				continue;
			for (int i = 0; i < 8; i++)
			{
				const int next = place + place_of(g_ways[i]);
				const int total = now + (i < 4 ? FLOW_STEP : FLOW_DIAGONAL);

				if (cost[next] <= total)			// a wall is 0
					continue;
				if (i >= 4 && (cost[place + place_of({g_ways[i].x, 0})] == FLOW_WALL
						|| cost[place + place_of({0, g_ways[i].y})] == FLOW_WALL))
					continue;						// the corner of a block
				cost[next] = total;
				flow->arrow[next] = i ^ 1;
				flow->waiting[total % lists].push_back(next);
				left++;
			}
		}
		left -= (int)list.size();
		list.clear();
	}
}

void	flow_update(t_flow *flow, t_tiles *tiles, glm::vec2 player, int radius)
{
	const glm::ivec2	tile(floor_int(player.x), floor_int(player.y));
	const int			chunks = (glm::clamp(radius, 1, FLOW_MAX_RADIUS) + TILES_SIZE - 1) / TILES_SIZE;

	if (flow->stamp == tiles->stamp && flow->player == tile && flow->radius == radius)
		return;
	flow->stamp = tiles->stamp;
	flow->player = tile;
	flow->radius = radius;
	flow->side = (2 * chunks + 1) * TILES_SIZE + 2;
	flow->corner = ((tile >> 4) - chunks) * TILES_SIZE - 1;
	flow->builds++;
	read_walls(flow, tiles);
	spread(flow, tile - flow->corner);
}

/*** Reading it ***/

/* The place of a block of the world, false when it is outside */
static bool	find_place(const t_flow *flow, glm::vec2 pos, int *place)
{
	const glm::ivec2 tile = glm::ivec2(floor_int(pos.x), floor_int(pos.y)) - flow->corner;

	if (tile.x < 1 || tile.y < 1 || tile.x > flow->side - 2 || tile.y > flow->side - 2)
		return false;
	*place = place_of(tile);
	return true;
}

int	flow_cost(const t_flow *flow, glm::vec2 pos)
{
	int place;

	return find_place(flow, pos, &place) ? flow->cost[place] : FLOW_UNKNOWN;
}

/* One block further on this line, is it closer to the player, and can we go there ? */
static bool	line_is_a_way(const t_flow *flow, int place, glm::vec2 pos, glm::vec2 line)
{
	/* one block on the longest axis, or it could be still the same block */
	const glm::vec2		ahead = pos + line / glm::max(fabsf(line.x), fabsf(line.y));
	const glm::ivec2	step = glm::ivec2(floor_int(ahead.x), floor_int(ahead.y))
		- glm::ivec2(floor_int(pos.x), floor_int(pos.y));
	const int			*here = &flow->cost[place];
	const int			next = here[place_of(step)];

	return next != FLOW_WALL && next < *here
		&& here[place_of({step.x, 0})] != FLOW_WALL && here[place_of({0, step.y})] != FLOW_WALL;
}

bool	flow_direction(const t_flow *flow, glm::vec2 pos, glm::vec2 player, bool strict, glm::vec2 *dir)
{
	const float	distance = glm::length(player - pos);
	glm::vec2	target = player;
	int			place;

	if (!find_place(flow, pos, &place) || flow->cost[place] == FLOW_UNKNOWN || flow->cost[place] == FLOW_WALL)
		return false;
	*dir = distance > 0.001f ? (player - pos) / distance : glm::vec2(0);
	if (flow->cost[place] <= FLOW_START + FLOW_DIAGONAL || (!strict && line_is_a_way(flow, place, pos, *dir)))
		return true;
	target = glm::floor(pos) + 0.5f + glm::vec2(g_ways[flow->arrow[place]]);
	*dir = glm::normalize(target - pos);
	return true;
}
