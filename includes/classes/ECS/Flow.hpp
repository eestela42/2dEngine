#ifndef ECS_FLOW_HPP
#define ECS_FLOW_HPP

#include <cstdint>
#include <future>
#include <vector>
#include <glm/glm.hpp>
#include <classes/ECS/Tiles.hpp>

/*
A flow field: on each block around the player, an arrow to the next block on the shortest way to them.
It is computed once for everybody, then a walker only reads the arrow under its feet.

	flow_update(flow, tiles, player, radius);			once per tick, does nothing if nothing changed
	if (flow_direction(flow, pos, player, false, &dir))	false: no way is known from there
		...

The way is found from the player to the outside (Dijkstra), 8 directions, never through the corner of a block.
How it compares with walking straight: docs/pathfinding.md
*/
#define FLOW_MIN_RADIUS	16							// blocks: what can be asked in the parameters and in the menu
#define FLOW_MAX_RADIUS	256
#define FLOW_FAR_RADIUS	512							// the most for a t_far_flow
/* blocks on a side, for a radius of whole chunks. With a wall around, so nobody has to check the sides */
#define FLOW_SIDE(radius)	(2 * (radius) + TILES_SIZE + 2)

/* The cost of a way: 5 for a step, 7 for a diagonal one (5 * 1.4) */
#define FLOW_STEP		5
#define FLOW_DIAGONAL	7
#define FLOW_WALL		0
#define FLOW_START		1							// the block of the player
#define FLOW_UNKNOWN	0xfffffff

#define FLOW_NO_ARROW	8

typedef struct s_flow
{
	/* what it was made for: when one changes, it is made again */
	glm::ivec2			player;
	uint32_t			stamp;						// of the tiles, 0: never made
	int					radius;

	glm::ivec2			corner;						// the block of the world that is at 0 0
	int					side;						// blocks on each side
	int					builds;						// how many times it was made
	std::vector<uint32_t>		cells;				// cost of the way << 4 | arrow (0 to 7, or FLOW_NO_ARROW). As on the GPU
	std::vector<t_tile_rows>	walls;				// of its chunks
	std::vector<int>	waiting[FLOW_DIAGONAL + 1];	// blocks to look at, by cost
}	t_flow;

/*
A big field for the walkers that are outside of the first one. It takes many milliseconds to make, so another thread does it
while the ticks go on with the old one: from far away, the way is nearly the same.
It is used FLOW_FAR_TICKS after its start, never before even if it is ready: the same game gives the same walkers.
*/
#define FLOW_FAR_TICKS	8
#define FLOW_FAR_MOVE	8							// blocks: the player has to go further than this to need another one

typedef struct s_far_flow
{
	t_flow				fields[2];					// one is read, the other one belongs to the thread when it works
	int					ready;						// the one to read. Its side is 0 when there is none
	int					ticks;						// since the thread started
	int					builds;						// how many times ready changed
	std::future<void>	work;						// valid: the thread has something to do. Its end waits for the thread
}	t_far_flow;

/* radius: blocks around the player, rounded up to whole chunks. A bigger one costs more. */
void	flow_update(t_flow *flow, t_tiles *tiles, glm::vec2 player, int radius);
/* once per tick. radius 0: no field */
void	far_flow_update(t_far_flow *far, t_tiles *tiles, glm::vec2 player, int radius);
/*
Where to walk from pos, length of 1. false when there is no way, or when it is too far to know.
strict: goes to the middle of the next block. If not, it walks straight to the player each time it is also a way,
or everybody would walk in 8 directions only.
*/
bool	flow_direction(const t_flow *flow, glm::vec2 pos, glm::vec2 player, bool strict, glm::vec2 *dir);
/* FLOW_WALL, FLOW_UNKNOWN, or how long the way is: divide by FLOW_STEP to have blocks */
int		flow_cost(const t_flow *flow, glm::vec2 pos);

#endif
