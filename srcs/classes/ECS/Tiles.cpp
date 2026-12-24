#include <classes/ECS/Tiles.hpp>

#include <cmath>

/* Tolerance when a box touches a tile, above the float precision at 10 000 blocks */
#define EPS			0.002f
#define MAX_STEP	0.4f	// a move is cut in steps smaller than a tile

/* a tile -> its chunk, and its place in the chunk (right for the negatives too) */
#define CHUNK_OF(tile)	((tile) >> 4)
#define IN_CHUNK(tile)	((tile) & (TILES_SIZE - 1))
static_assert(1 << 4 == TILES_SIZE, "CHUNK_OF");

/*** Cache ***/

void	tiles_init(t_tiles *tiles, t_terrain terrain)
{
	tiles->terrain = terrain;
	tiles->version = terrain.version(terrain.ctx);
	tiles->stamp = 1;
	tiles->turn = 2;			// the chunks start at 0 : none is up to date. They are never at 1 : see LOADING
}

/* The version is read before the chunks : a change in between only costs one more reload. */
void	tiles_refresh(t_tiles *tiles)
{
	const uint32_t	version = tiles->terrain.version(tiles->terrain.ctx);
	const bool		changed = version != tiles->version;

	if (!changed && !tiles->crowded)
		return;
	tiles->version = version;
	tiles->stamp += changed;
	tiles->turn++;
	tiles->crowded = false;
}

#define LOADING		1u

/*
Two chunks TILES_CACHE apart share a slot, and two threads can want the same one: the first takes it,
the other loads a copy for itself, valid until its next call.
*/
static const t_tile_chunk	*load_chunk(t_tiles *tiles, t_tile_chunk *slot, int x, int y)
{
	static thread_local t_tile_chunk	mine;
	uint32_t							turn = slot->turn.load(std::memory_order_acquire);
	const bool							taken = turn != LOADING && turn != tiles->turn
		&& slot->turn.compare_exchange_strong(turn, LOADING, std::memory_order_acquire);
	t_tile_chunk						*chunk = taken ? slot : &mine;

	chunk->x = x;
	chunk->y = y;
	chunk->loaded = tiles->terrain.load(tiles->terrain.ctx, x, y, &chunk->solid);
	if (taken)
		slot->turn.store(tiles->turn, std::memory_order_release);
	else if (turn == tiles->turn)
		tiles->crowded = true;
	return chunk;
}

static const t_tile_chunk	*get_chunk(t_tiles *tiles, int x, int y)
{
	const int		place = (x & (TILES_CACHE - 1)) * TILES_CACHE + (y & (TILES_CACHE - 1));
	t_tile_chunk	*slot = &tiles->chunks[place];

	if (slot->turn.load(std::memory_order_acquire) == tiles->turn && slot->x == x && slot->y == y)
		return slot;
	return load_chunk(tiles, slot, x, y);
}

const t_tile_rows	*tiles_of_chunk(t_tiles *tiles, int chunk_x, int chunk_y)
{
	const t_tile_chunk *chunk = get_chunk(tiles, chunk_x, chunk_y);

	return chunk->loaded ? &chunk->solid : NULL;
}

/*** Boxes ***/

/* The part of one chunk between two tiles, both included */
static int	tiles_in_chunk(const t_tile_chunk *chunk, int x0, int y0, int x1, int y1)
{
	const uint32_t	column = ((2u << (y1 - y0)) - 1) << IN_CHUNK(y0);
	uint32_t		found = 0;

	if (!chunk->loaded)
		return TILE_UNLOADED;
	for (int x = x0; x <= x1; x++)
		found |= chunk->solid.row[IN_CHUNK(x)] & column;
	return found ? TILE_SOLID : TILE_EMPTY;
}

/* What is between two corners of the world */
static int	tiles_in_area(t_tiles *tiles, glm::vec2 low, glm::vec2 high)
{
	const int	x0 = floor_int(low.x + EPS);
	const int	y0 = floor_int(low.y + EPS);
	const int	x1 = floor_int(high.x - EPS);
	const int	y1 = floor_int(high.y - EPS);
	int			found = 0;

	if (x1 < x0 || y1 < y0)		// a box without size, on the side of a tile
		return TILE_EMPTY;
	/* 1 chunk nearly always, 2 or 4 on its sides */
	for (int chunk_x = CHUNK_OF(x0); chunk_x <= CHUNK_OF(x1); chunk_x++)
	for (int chunk_y = CHUNK_OF(y0); chunk_y <= CHUNK_OF(y1); chunk_y++)
		found |= tiles_in_chunk(get_chunk(tiles, chunk_x, chunk_y),
			glm::max(x0, chunk_x * TILES_SIZE), glm::max(y0, chunk_y * TILES_SIZE),
			glm::min(x1, chunk_x * TILES_SIZE + TILES_SIZE - 1), glm::min(y1, chunk_y * TILES_SIZE + TILES_SIZE - 1));
	return found;
}

int	tiles_under_box(t_tiles *tiles, glm::vec2 pos, float radius)
{
	return tiles_in_area(tiles, pos - radius, pos + radius);
}

/* Moves on one axis, stops against the tile in front. Returns true when blocked. */
static bool	move_axis(t_tiles *tiles, glm::vec2 *pos, int axis, float delta, float radius)
{
	glm::vec2 next = *pos;

	if (delta == 0)
		return false;
	next[axis] += delta;
	/* an unloaded chunk is a wall : we don't know what is inside */
	if (!tiles_under_box(tiles, next, radius))
	{
		*pos = next;
		return false;
	}
	if (delta > 0)
		(*pos)[axis] = floor_int(next[axis] + radius - EPS) - radius;
	else
		(*pos)[axis] = floor_int(next[axis] - radius + EPS) + 1 + radius;
	return true;
}

void	tiles_move_box(t_tiles *tiles, glm::vec2 *pos, glm::vec2 delta, float radius, glm::bvec2 *hit)
{
	const glm::vec2	end = *pos + delta;
	const float		longest = glm::max(fabsf(delta.x), fabsf(delta.y));

	/* nearly always : a small move with nothing around */
	*hit = glm::bvec2(false);
	if (longest <= MAX_STEP
		&& !tiles_in_area(tiles, glm::min(*pos, end) - radius, glm::max(*pos, end) + radius))
	{
		*pos = end;
		return;
	}
	if (tiles_under_box(tiles, *pos, radius))	// its chunk is not loaded
	{
		*hit = glm::bvec2(true);
		return;
	}

	const int		steps = glm::max(1, (int)ceilf(longest / MAX_STEP));
	const glm::vec2	step = delta / (float)steps;
	for (int i = 0; i < steps; i++)
	{
		if (!hit->x)
			hit->x = move_axis(tiles, pos, 0, step.x, radius);
		if (!hit->y)
			hit->y = move_axis(tiles, pos, 1, step.y, radius);
	}
}

/*** Rays ***/

/* From tile to tile, through the side that comes first : none is missed, whatever the speed */
float	tiles_ray(t_tiles *tiles, glm::vec2 from, glm::vec2 dir, float distance)
{
	int		tile[2] = {floor_int(from.x), floor_int(from.y)};
	int		step[2];
	float	next[2];		// distance to the next side, on each axis
	float	size[2];		// distance between two sides
	float	gone = 0;

	for (int i = 0; i < 2; i++)
	{
		step[i] = dir[i] < 0 ? -1 : 1;
		size[i] = dir[i] != 0 ? 1 / fabsf(dir[i]) : INFINITY;
		next[i] = dir[i] != 0 ? (tile[i] + (dir[i] > 0) - from[i]) / dir[i] : INFINITY;
	}
	while (gone < distance)
	{
		if (tiles_in_chunk(get_chunk(tiles, CHUNK_OF(tile[0]), CHUNK_OF(tile[1])),
			tile[0], tile[1], tile[0], tile[1]))
			return gone;
		const int axis = next[0] < next[1] ? 0 : 1;
		gone = next[axis];
		next[axis] += size[axis];
		tile[axis] += step[axis];
	}
	return distance;
}

/*** Digging ***/

/* Empties the tiles between two corners whose center is inside(center) */
template <typename T>
static void	dig(t_tiles *tiles, glm::vec2 min, glm::vec2 max, T inside)
{
	for (int chunk_x = CHUNK_OF(floor_int(min.x)); chunk_x <= CHUNK_OF(floor_int(max.x)); chunk_x++)
	for (int chunk_y = CHUNK_OF(floor_int(min.y)); chunk_y <= CHUNK_OF(floor_int(max.y)); chunk_y++)
	{
		t_tile_rows	hole = {};

		for (int x = 0; x < TILES_SIZE; x++)
		for (int y = 0; y < TILES_SIZE; y++)
			if (inside(glm::vec2(chunk_x * TILES_SIZE + x + 0.5f, chunk_y * TILES_SIZE + y + 0.5f)))
				hole.row[x] |= 1 << y;
		tiles->terrain.dig(tiles->terrain.ctx, chunk_x, chunk_y, &hole);
	}
}

void	tiles_dig_disc(t_tiles *tiles, glm::vec2 center, float radius)
{
	dig(tiles, center - radius, center + radius, [&](glm::vec2 tile) { return glm::length(tile - center) <= radius; });
}

void	tiles_dig_box(t_tiles *tiles, glm::vec2 center, glm::vec2 half)
{
	dig(tiles, center - half, center + half, [&](glm::vec2 tile) {
		const glm::vec2 away = glm::abs(tile - center);
		return away.x <= half.x && away.y <= half.y;
	});
}
