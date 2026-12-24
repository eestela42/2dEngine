#ifndef ECS_CROWD_HPP
#define ECS_CROWD_HPP

#include <cstdint>
#include <vector>
#include <glm/glm.hpp>

/*
The entities that have a body, sorted by the block they stand on: who is near who.
docs/crowd.md explains it, with pictures.

	crowd_sort(ecs);			copies the bodies here, sorted
	crowd_find_pairs(ecs);		who can touch who
	crowd_spread_fire(ecs);		from who burns to who touches it
	crowd_fight(ecs);			the two camps hurt each other
	crowd_heal(ecs);			the healers give life around them
	crowd_push(ecs);			pushes them out of each other, and writes the entities back
	crowd_first_on_line(...)	who a bullet meets

The neighbours of a body are next to it in memory: this is what makes it fast, much more than the threads.
*/

struct s_ecs;

#define CROWD_ROWS		16			// rows of blocks in a stripe, 4 at least: a stripe also writes on the 2 rows after it
#define CROWD_MIN_SIDE	64			// 2 stripes at least, and an even number of them

enum e_body
{
	BODY_PUSHED		= 1 << 0,		// COMP_PUSH: the others ignore it without this
	BODY_NEAR_WALL	= 1 << 1,		// something solid or not loaded around its block
	BODY_BURNS		= 1 << 2,		// when it was sorted: who catches fire gives it in the next tick only
	BODY_FLIES		= 1 << 3		// it leaps: it touches nobody
};

/* What is read or written only when two bodies touch */
typedef struct s_crowd_body
{
	int			id;
	uint32_t	slot;				// its block, see slot_of
	glm::vec2	v;
	float		radius;				// against the walls
	uint32_t	flags;				// e_body
}	t_crowd_body;

/* Two bodies that touch, or could after a push. a < b, except where the grid wraps around */
typedef struct s_pair
{
	int	a;
	int	b;
}	t_pair;

typedef struct s_crowd
{
	int						count;
	int						side;		// blocks on the side of the grid, power of 2. It wraps around
	int						reach = 1;	// blocks around it where a body looks for others, 2 once there was a giant
	int						drift;		// how many blocks away from its slot a body can be, after the pushes
	std::vector<int>		start;		// start[slot] to start[slot + 1]: who is on this block

	/* what is read for each pair is alone in its arrays */
	std::vector<glm::vec2>	pos;
	std::vector<float>		room;		// its radius for the other bodies
	std::vector<t_crowd_body>		body;

	/* who is close to who, for all the passes. One list for each stripe */
	std::vector<std::vector<t_pair>>	pairs;
	std::vector<int>					pair_count;

	/* first step of the sort: by stripe */
	std::vector<glm::vec2>	loose_pos;
	std::vector<float>		loose_room;
	std::vector<t_crowd_body>		loose_body;
	std::vector<int>		stripe_start;
	std::vector<int>		block_counts;
}	t_crowd;

void	crowd_sort(struct s_ecs *ecs);
void	crowd_find_pairs(struct s_ecs *ecs);
void	crowd_spread_fire(struct s_ecs *ecs);
void	crowd_fight(struct s_ecs *ecs);
void	crowd_heal(struct s_ecs *ecs);
void	crowd_push(struct s_ecs *ecs);

/*
The closest body that a disc of this radius touches when it goes from `after` to *distance on a line.
At `after` itself, only the ids bigger than after_id: so to ask again after each answer gives everybody, once.
Returns its id, and *distance becomes how far it is. -1 if there is none.
wanted(id) says if it counts. Same distance: the smallest id.
*/
int		crowd_first_on_line(const t_crowd *crowd, glm::vec2 from, glm::vec2 dir, float radius, float after,
			int after_id, float *distance, bool (*wanted)(const void *ctx, int id), const void *ctx);

#endif
