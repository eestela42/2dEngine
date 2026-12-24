#ifndef ECS_TILES_HPP
#define ECS_TILES_HPP

#include <atomic>
#include <cstdint>
#include <glm/glm.hpp>

/*
The ground as the ECS sees it : tiles that are solid or not, by chunks of 16x16.

The ECS never reads the world tile by tile. It copies a chunk the first time it
needs it (one bit per tile, 32 bytes) and keeps it until the world changes.
So a tick in a quiet world does not take a single lock.

Several threads can read at the same time, except during tiles_refresh. A chunk that is up to date in the cache
is never changed until then: who finds its slot taken by another chunk loads its own copy instead.
*/

#define TILES_SIZE		16		// tiles on the side of a chunk
#define TILES_CACHE		128		// chunks on the side of the cache, power of 2

/* What is under a box : a set of flags, 0 when the way is free */
enum e_tile
{
	TILE_EMPTY		= 0,
	TILE_SOLID		= 1 << 0,
	TILE_UNLOADED	= 1 << 1
};

/* 16x16 tiles, one bit each : row[x] & (1 << y) */
typedef struct s_tile_rows
{
	uint16_t	row[TILES_SIZE];
}	t_tile_rows;

/*
Where the tiles come from : the game (Terrain.hpp) or a test.
- version : any number that changes after every change of the world
- load    : copies the solid tiles of a chunk, false when it is not loaded
- dig     : empties these tiles of a chunk
*/
typedef struct s_terrain
{
	void		*ctx;
	uint32_t	(*version)(void *ctx);
	bool		(*load)(void *ctx, int chunk_x, int chunk_y, t_tile_rows *solid);
	void		(*dig)(void *ctx, int chunk_x, int chunk_y, const t_tile_rows *tiles);
}	t_terrain;

typedef struct s_tile_chunk
{
	int			x;
	int			y;
	std::atomic<uint32_t>	turn;	// up to date when it is the turn of the cache
	bool		loaded;
	t_tile_rows	solid;
}	t_tile_chunk;

typedef struct s_tiles
{
	t_terrain		terrain;
	uint32_t		version;	// of the world, when the stamp was given
	uint32_t		stamp;		// changes with the world
	uint32_t		turn;		// of the cache: changes with the stamp, or to give the slots to other chunks
	std::atomic<bool>	crowded;	// somebody did not find a free slot
	t_tile_chunk	chunks[TILES_CACHE * TILES_CACHE];
}	t_tiles;

void	tiles_init(t_tiles *tiles, t_terrain terrain);
void	tiles_refresh(t_tiles *tiles);			// once per tick : forgets the chunks if the world changed

/* The solid tiles of a chunk, NULL when it is not loaded. Valid until the next call of this thread. */
const t_tile_rows	*tiles_of_chunk(t_tiles *tiles, int chunk_x, int chunk_y);

/* Boxes : radius is half of the side, 0.5 max */
int		tiles_under_box(t_tiles *tiles, glm::vec2 pos, float radius);
/* Moves axis by axis, so a blocked box slides along the wall. hit says which axis is blocked. */
void	tiles_move_box(t_tiles *tiles, glm::vec2 *pos, glm::vec2 delta, float radius, glm::bvec2 *hit);
/* How far we go from a point before a solid tile, distance if there is none. dir has a length of 1. */
float	tiles_ray(t_tiles *tiles, glm::vec2 from, glm::vec2 dir, float distance);
/* Empties the tiles whose center is in the disc */
void	tiles_dig_disc(t_tiles *tiles, glm::vec2 center, float radius);
void	tiles_dig_box(t_tiles *tiles, glm::vec2 center, glm::vec2 half);

/* floorf is a call to the libm, this is 3 instructions */
static inline int	floor_int(float value)
{
	const int i = (int)value;

	return i - (value < (float)i);
}

#endif
