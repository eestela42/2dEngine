#ifndef ECS_TERRAIN_HPP
#define ECS_TERRAIN_HPP

#include <mutex>
#include <vector>
#include <classes/ECS/Tiles.hpp>
#include <classes/World/AChunk.hpp>

/*
The loaded chunks, seen from the threads that don't own them (player, ECS).
Every function takes the mutex once, and nothing has to be given back.
*/
typedef struct s_chunk_map
{
	std::vector<std::vector<AChunk*>>	*tab;
	std::mutex							*mutex;
}	t_chunk_map;

/* The block of the world at x y. Not loaded : AIR, and chunk_map_set returns false. */
u_char		chunk_map_get(const t_chunk_map *map, int x, int y);
bool		chunk_map_set(const t_chunk_map *map, int x, int y, u_char type);

/* The chunks as the ground of the ECS. The map must live as long as the ECS. */
t_terrain	terrain_from_chunks(t_chunk_map *map);

#endif
