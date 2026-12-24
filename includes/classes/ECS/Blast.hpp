#ifndef BLAST_HPP
#define BLAST_HPP

#include <glm/glm.hpp>

/*
The shape of an explosion: a disc, and a cross like in Bomberman. In blocks.
Each bomb has its own, so an upgrade only has to change these numbers (t_bomb).
What it digs, who it hurts and where the fire goes all come from here.
*/
typedef struct s_blast
{
	float	radius;		// of the disc
	float	length;		// of each arm of the cross, from the block of the bomb. 0: no cross
	float	width;		// of the arms: 1, 3, 5... so the bomb is in the middle
}	t_blast;

/* The middle of the cross: it follows the blocks, not the exact place of the bomb */
glm::vec2	blast_middle(glm::vec2 bomb);
/* From the middle, how far each arm goes on its sides */
float		blast_half_width(const t_blast *blast);
/* How strong it is there: 0 outside, 1 at the bomb. way: where it pushes, length of 1 (0 at the exact center) */
float		blast_power(const t_blast *blast, glm::vec2 bomb, glm::vec2 at, glm::vec2 *way);

#endif
