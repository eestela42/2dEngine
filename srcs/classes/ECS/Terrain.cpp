#include <classes/ECS/Terrain.hpp>

static_assert(AChunk::sizeX == TILES_SIZE && AChunk::sizeY == TILES_SIZE, "a chunk is 16x16 tiles");

/*
The tab is a ring : check that the chunk in the slot is the one we want.
map->mutex must be locked, it is what keeps the chunk alive.
*/
static AChunk	*find_chunk(const t_chunk_map *map, int chunk_x, int chunk_y)
{
	const std::vector<std::vector<AChunk*>>	&tab = *map->tab;
	const int								size = (int)tab.size();

	if (size == 0)
		return NULL;
	AChunk *chunk = tab[mod_floor(chunk_x, size)][mod_floor(chunk_y, size)];
	if (!chunk || chunk->getPos() != glm::ivec2(chunk_x, chunk_y))
		return NULL;
	return chunk;
}

/*** One block ***/

u_char	chunk_map_get(const t_chunk_map *map, int x, int y)
{
	std::lock_guard<std::mutex>	lock(*map->mutex);
	AChunk						*chunk = find_chunk(map, x >> 4, y >> 4);

	return chunk ? chunk->pubBlockType(x & 15, y & 15, 0) : AIR;
}

bool	chunk_map_set(const t_chunk_map *map, int x, int y, u_char type)
{
	std::lock_guard<std::mutex>	lock(*map->mutex);
	AChunk						*chunk = find_chunk(map, x >> 4, y >> 4);

	if (!chunk)
		return false;
	chunk->pubChangeBlock(x & 15, y & 15, 0, type);
	return chunk->pubBlockType(x & 15, y & 15, 0) == type;
}

/*** The ground of the ECS ***/

static uint32_t	chunks_version(void *)
{
	return AChunk::worldVersion;
}

static bool	chunks_load(void *ctx, int chunk_x, int chunk_y, t_tile_rows *solid)
{
	const t_chunk_map			*map = (const t_chunk_map *)ctx;
	std::lock_guard<std::mutex>	lock(*map->mutex);
	AChunk						*chunk = find_chunk(map, chunk_x, chunk_y);

	return chunk && chunk->pubGetSolid(solid->row);
}

static void	chunks_dig(void *ctx, int chunk_x, int chunk_y, const t_tile_rows *tiles)
{
	const t_chunk_map			*map = (const t_chunk_map *)ctx;
	std::lock_guard<std::mutex>	lock(*map->mutex);
	AChunk						*chunk = find_chunk(map, chunk_x, chunk_y);

	if (chunk)
		chunk->pubDig(tiles->row);
}

t_terrain	terrain_from_chunks(t_chunk_map *map)
{
	t_terrain terrain = {map, chunks_version, chunks_load, chunks_dig};

	return terrain;
}
