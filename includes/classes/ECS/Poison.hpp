#ifndef ECS_POISON_HPP
#define ECS_POISON_HPP

#include <cstdint>
#include <vector>
#include <glm/glm.hpp>
#include <classes/ECS/Tiles.hpp>

/*
The poison gas of the bombs: how much there is in each block around the player.

At each tick it goes from a block to the 4 next to it, when they have less, never through a wall. Only integers, and what leaves a
block is what comes in the other one: nothing is lost, but what fades. It is small, so the CPU always does it, as the flow field,
and the GPU only reads it.
*/
#define POISON_SIDE		256			// blocks, a multiple of 32. The ones of the border are closed
#define POISON_FULL		4096		// a bomb puts this in each block. More than one: up to POISON_MOST
#define POISON_MOST		16384
#define POISON_CLOUD	2			// blocks on the side of a cloud, for the display

typedef struct s_poison_cloud
{
	glm::vec2	pos;				// the middle of what is in there
	float		amount;				// 1: what a bomb puts
}	t_poison_cloud;

typedef struct s_poison
{
	bool		on;					// there is some
	glm::ivec2	corner;				// the first block
	uint32_t	stamp;				// of the tiles in open
	uint16_t	cells[POISON_SIDE * POISON_SIDE];		// x * POISON_SIDE + y
	uint16_t	next[POISON_SIDE * POISON_SIDE];
	uint16_t	open[POISON_SIDE * POISON_SIDE];		// 0: a wall, or not loaded, 0xffff: gas can be there
}	t_poison;

void	poison_clear(t_poison *poison);
/* In all the free blocks of a disc */
void	poison_add(t_poison *poison, t_tiles *tiles, glm::vec2 player, glm::vec2 center, float radius);
/* One tick. seconds: until a third is left */
void	poison_tick(t_poison *poison, t_tiles *tiles, glm::vec2 player, float seconds);
void	poison_clouds(const t_poison *poison, std::vector<t_poison_cloud> *clouds);

/* 0 out of the window */
inline int	poison_at(const t_poison *poison, glm::vec2 pos)
{
	const glm::ivec2 cell = glm::ivec2(glm::floor(pos)) - poison->corner;

	if (cell.x < 0 || cell.y < 0 || cell.x >= POISON_SIDE || cell.y >= POISON_SIDE)
		return 0;
	return poison->cells[cell.x * POISON_SIDE + cell.y];
}

#endif
