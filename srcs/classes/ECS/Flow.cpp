#include <classes/ECS/Flow.hpp>

#include <algorithm>
#include <cmath>

/* The 8 arrows. The opposite of i is i ^ 1. The 4 first ones are straight. */
static const glm::ivec2	g_ways[8] = {{1, 0}, {-1, 0}, {0, 1}, {0, -1}, {1, 1}, {-1, -1}, {1, -1}, {-1, 1}};

static int	place_of(const t_flow *flow, glm::ivec2 tile)
{
	return tile.x * flow->side + tile.y;
}

static int	cost_of(uint32_t cell)
{
	return cell >> 4;
}

#define CELL(cost, arrow)	((uint32_t)(cost) << 4 | (arrow))

/*** Making it ***/

static bool	is_up_to_date(const t_flow *flow, const t_tiles *tiles, glm::ivec2 tile, int radius, int move)
{
	const glm::ivec2 away = glm::abs(tile - flow->player);

	return flow->stamp == tiles->stamp && flow->radius == radius && glm::max(away.x, away.y) <= move;
}

/* All that it needs from the world: after this, another thread can do the rest */
static void	read_walls(t_flow *flow, t_tiles *tiles, glm::ivec2 tile, int radius)
{
	const int			chunks = (radius + TILES_SIZE - 1) / TILES_SIZE;
	const glm::ivec2	first = (tile >> 4) - chunks;
	t_tile_rows			closed;

	std::fill_n(closed.row, TILES_SIZE, 0xffff);
	flow->stamp = tiles->stamp;
	flow->player = tile;
	flow->radius = radius;
	flow->side = FLOW_SIDE(chunks * TILES_SIZE);
	flow->corner = first * TILES_SIZE - 1;
	flow->walls.clear();
	for (int x = 0; x <= 2 * chunks; x++)
	for (int y = 0; y <= 2 * chunks; y++)
	{
		const t_tile_rows *solid = tiles_of_chunk(tiles, first.x + x, first.y + y);

		flow->walls.push_back(solid ? *solid : closed);		// not loaded: nobody can walk there
	}
}

/* Around the chunks, one line of walls: the rest never leaves the area. */
static void	place_walls(t_flow *flow)
{
	const int			chunks = (flow->side - 2) / TILES_SIZE;
	const t_tile_rows	*solid = flow->walls.data();

	flow->cells.assign(flow->side * flow->side, CELL(FLOW_WALL, FLOW_NO_ARROW));
	for (int i = 0; i < chunks; i++)
	for (int j = 0; j < chunks; j++, solid++)
		for (int x = 0; x < TILES_SIZE; x++)
		{
			uint32_t *cells = &flow->cells[place_of(flow, {1 + i * TILES_SIZE + x, 1 + j * TILES_SIZE})];

			for (int y = 0; y < TILES_SIZE; y++)
				if (!(solid->row[x] >> y & 1))
					cells[y] = CELL(FLOW_UNKNOWN, FLOW_NO_ARROW);
		}
}

/*
From the player, always the closest block first. A step costs 5 or 7, so what waits is never more than 7 further:
8 lists, one for each cost, replace the sorted queue of the usual Dijkstra.
*/
static void	spread(t_flow *flow, glm::ivec2 start)
{
	const int	lists = FLOW_DIAGONAL + 1;
	uint32_t	*cells = flow->cells.data();
	int			way[8];
	int			left = 1;

	for (int i = 0; i < 8; i++)
		way[i] = place_of(flow, g_ways[i]);

	for (std::vector<int> &list : flow->waiting)
		list.clear();
	cells[place_of(flow, start)] = CELL(FLOW_START, FLOW_NO_ARROW);
	flow->waiting[FLOW_START % lists].push_back(place_of(flow, start));
	for (int now = FLOW_START; left > 0; now++)
	{
		std::vector<int> &list = flow->waiting[now % lists];

		for (const int place : list)
		{
			if (cost_of(cells[place]) != now)		// a shorter way was found after it was put here
				continue;
			for (int i = 0; i < 8; i++)
			{
				const int next = place + way[i];
				const int total = now + (i < 4 ? FLOW_STEP : FLOW_DIAGONAL);

				if (cost_of(cells[next]) <= total)			// a wall is 0
					continue;
				if (i >= 4 && (cost_of(cells[place + g_ways[i].x * flow->side]) == FLOW_WALL
						|| cost_of(cells[place + g_ways[i].y]) == FLOW_WALL))
					continue;						// the corner of a block
				cells[next] = CELL(total, i ^ 1);
				flow->waiting[total % lists].push_back(next);
				left++;
			}
		}
		left -= (int)list.size();
		list.clear();
	}
}

static void	make(t_flow *flow)
{
	place_walls(flow);
	spread(flow, flow->player - flow->corner);
	flow->builds++;
}

void	flow_update(t_flow *flow, t_tiles *tiles, glm::vec2 player, int radius)
{
	const glm::ivec2 tile(floor_int(player.x), floor_int(player.y));

	radius = glm::clamp(radius, 1, FLOW_MAX_RADIUS);
	if (is_up_to_date(flow, tiles, tile, radius, 0))
		return;
	read_walls(flow, tiles, tile, radius);
	make(flow);
}

void	far_flow_update(t_far_flow *far, t_tiles *tiles, glm::vec2 player, int radius)
{
	const glm::ivec2 tile(floor_int(player.x), floor_int(player.y));

	radius = glm::min(radius, FLOW_FAR_RADIUS);
	if (far->work.valid())
	{
		if (++far->ticks < FLOW_FAR_TICKS)
			return;
		far->work.get();
		far->ready ^= 1;
		far->builds++;
	}
	t_flow *now = &far->fields[far->ready], *next = &far->fields[far->ready ^ 1];
	if (radius <= 0)
	{
		now->side = 0;
		now->stamp = 0;
		return;
	}
	if (is_up_to_date(now, tiles, tile, radius, FLOW_FAR_MOVE))
		return;
	read_walls(next, tiles, tile, radius);
	far->ticks = 0;
	far->work = std::async(std::launch::async, make, next);
}

/*** Reading it ***/

/* The place of a block of the world, false when it is outside */
static bool	find_place(const t_flow *flow, glm::vec2 pos, int *place)
{
	const glm::ivec2 tile = glm::ivec2(floor_int(pos.x), floor_int(pos.y)) - flow->corner;

	if (tile.x < 1 || tile.y < 1 || tile.x > flow->side - 2 || tile.y > flow->side - 2)
		return false;
	*place = place_of(flow, tile);
	return true;
}

int	flow_cost(const t_flow *flow, glm::vec2 pos)
{
	int place;

	return find_place(flow, pos, &place) ? cost_of(flow->cells[place]) : FLOW_UNKNOWN;
}

/* One block further on this line, is it closer to the player, and can we go there ? */
static bool	line_is_a_way(const t_flow *flow, int place, glm::vec2 pos, glm::vec2 line)
{
	/* one block on the longest axis, or it could be still the same block */
	const glm::vec2		ahead = pos + line / glm::max(fabsf(line.x), fabsf(line.y));
	const glm::ivec2	step = glm::ivec2(floor_int(ahead.x), floor_int(ahead.y))
		- glm::ivec2(floor_int(pos.x), floor_int(pos.y));
	const uint32_t		*here = &flow->cells[place];
	const int			next = cost_of(here[place_of(flow, step)]);

	return next != FLOW_WALL && next < cost_of(*here)
		&& cost_of(here[place_of(flow, {step.x, 0})]) != FLOW_WALL && cost_of(here[step.y]) != FLOW_WALL;
}

bool	flow_direction(const t_flow *flow, glm::vec2 pos, glm::vec2 player, bool strict, glm::vec2 *dir)
{
	const float	distance = glm::length(player - pos);
	glm::vec2	target = player;
	int			place;

	if (!find_place(flow, pos, &place))
		return false;
	const int cost = cost_of(flow->cells[place]);
	if (cost == FLOW_UNKNOWN || cost == FLOW_WALL)
		return false;
	*dir = distance > 0.001f ? (player - pos) / distance : glm::vec2(0);
	if (cost <= FLOW_START + FLOW_DIAGONAL || (!strict && line_is_a_way(flow, place, pos, *dir)))
		return true;
	target = glm::floor(pos) + 0.5f + glm::vec2(g_ways[flow->cells[place] & 7]);
	*dir = glm::normalize(target - pos);
	return true;
}
