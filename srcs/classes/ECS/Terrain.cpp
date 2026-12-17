#include <classes/ECS/Terrain.hpp>

#include <cmath>

static int	floor_div(int a, int b)
{
	return a >= 0 ? a / b : -((-a + b - 1) / b);
}

/*
The tab is a ring : check that the chunk in the slot is the one we want.
tabChunks_mutex must be locked, it is what keeps the chunk alive.
*/
static AChunk	*find_chunk(std::vector<std::vector<AChunk*>> &tab, int chunk_x, int chunk_y)
{
	const int size = (int)tab.size();

	if (size == 0)
		return NULL;
	const int tab_x = mod_floor(chunk_x, size);
	const int tab_y = mod_floor(chunk_y, size);
	if (tab_y >= (int)tab[tab_x].size())
		return NULL;
	AChunk *chunk = tab[tab_x][tab_y];
	if (!chunk || chunk->getPos() != glm::ivec2(chunk_x, chunk_y))
		return NULL;
	return chunk;
}

AChunk	*getChunk(std::vector<std::vector<AChunk*>> &tabChunks, std::mutex &tabChunks_mutex, glm::vec3 pos)
{
	std::lock_guard<std::mutex> lock(tabChunks_mutex);

	AChunk *chunk = find_chunk(tabChunks,
		(int)std::floor(pos.x / AChunk::sizeX), (int)std::floor(pos.y / AChunk::sizeY));
	if (chunk)
		chunk->borrow();
	return chunk;
}

static int	chunk_tile(void *ctx, int x, int y)
{
	t_chunk_map	*map = (t_chunk_map *)ctx;
	const int	size_x = AChunk::sizeX;
	const int	size_y = AChunk::sizeY;
	std::lock_guard<std::mutex> lock(*map->mutex);

	AChunk *chunk = find_chunk(*map->tab, floor_div(x, size_x), floor_div(y, size_y));
	if (!chunk || !chunk->getIsGeneratedMutex())
		return TILE_UNLOADED;
	return chunk->pubIsFilled(mod_floor(x, size_x), mod_floor(y, size_y), 0) ? TILE_SOLID : TILE_EMPTY;
}

static void	chunk_break(void *ctx, int x, int y)
{
	t_chunk_map	*map = (t_chunk_map *)ctx;
	const int	size_x = AChunk::sizeX;
	const int	size_y = AChunk::sizeY;
	std::lock_guard<std::mutex> lock(*map->mutex);

	AChunk *chunk = find_chunk(*map->tab, floor_div(x, size_x), floor_div(y, size_y));
	if (chunk)
		chunk->pubChangeBlock(mod_floor(x, size_x), mod_floor(y, size_y), 0, AIR);
}

t_terrain	terrain_from_chunks(t_chunk_map *map)
{
	t_terrain terrain = {map, chunk_tile, chunk_break};

	return terrain;
}
