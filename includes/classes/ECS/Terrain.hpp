#ifndef ECS_TERRAIN_HPP
#define ECS_TERRAIN_HPP

#include <mutex>
#include <vector>
#include <classes/ECS/ECS.hpp>
#include <classes/World/AChunk.hpp>

typedef struct s_chunk_map
{
	std::vector<std::vector<AChunk*>>	*tab;
	std::mutex							*mutex;
}	t_chunk_map;

/* The map must live as long as the terrain. */
t_terrain	terrain_from_chunks(t_chunk_map *map);

/*
Borrow the chunk under a position, NULL if it is not loaded.
The caller gives it back with chunk->deleter(), with tabChunks_mutex locked.
*/
AChunk		*getChunk(std::vector<std::vector<AChunk*>> &tabChunks, std::mutex &tabChunks_mutex, glm::vec3 pos);

#endif
