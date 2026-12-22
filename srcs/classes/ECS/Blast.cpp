#include <classes/ECS/Blast.hpp>

#include <cmath>

#define ARM_END_POWER	0.3f		// the end of an arm is weaker than the middle, but not harmless

glm::vec2	blast_middle(glm::vec2 bomb)
{
	return glm::floor(bomb) + 0.5f;
}

float	blast_half_width(const t_blast *blast)
{
	return std::floor(blast->width / 2) + 0.5f;
}

/* one line of the cross. along: how far on it, across: how far from it */
static float	arm_power(const t_blast *blast, float along, float across)
{
	const float reach = blast->length + 0.5f;

	if (blast->length <= 0 || std::abs(along) > reach || std::abs(across) > blast_half_width(blast))
		return 0;
	return glm::mix(1.0f, ARM_END_POWER, std::abs(along) / reach);
}

float	blast_power(const t_blast *blast, glm::vec2 bomb, glm::vec2 at, glm::vec2 *way)
{
	const glm::vec2	from_bomb = at - bomb, from_middle = at - blast_middle(bomb);
	const float		distance = glm::length(from_bomb);
	const float		disc = glm::max(0.0f, 1 - distance / blast->radius);
	const float		on_x = arm_power(blast, from_middle.x, from_middle.y);
	const float		on_y = arm_power(blast, from_middle.y, from_middle.x);

	*way = distance > 0.001f ? from_bomb / distance : glm::vec2(0);
	/* outside of the disc, it is pushed along the arm */
	if (disc == 0 && on_x > on_y)
		*way = glm::vec2(glm::sign(from_middle.x), 0);
	else if (disc == 0 && on_y > 0)
		*way = glm::vec2(0, glm::sign(from_middle.y));
	return glm::max(disc, glm::max(on_x, on_y));
}
