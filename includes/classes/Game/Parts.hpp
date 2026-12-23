#ifndef PARTS_HPP
#define PARTS_HPP

#include <glm/glm.hpp>
#include <vector>
#include <classes/Game/Surface.hpp>

/*
How every shape is described: a list of parts. A part is a box with rounded edges, made of a material of the
atlas (Surface.hpp). y is up and +z is the front, so the right side of a character is -x.

The unit is a "pixel": a character is 32 of them high. No OpenGL here, EntityRenderer draws them.
*/
typedef struct s_part
{
	float	x, y, z;		// lowest corner
	float	w, h, d;
	int		material;		// e_material
	float	round;			// 0: a sharp box, 1: as round as it can be
	float	bottom;			// how large the bottom is, compared to the top
	int		bone = 0;		// player: the bone it follows (Skeleton.hpp)
	float	swing = 0;		// walker: turns with the walk, 1 or -1. 0 does not
	float	joint = 0;		// walker: height of the joint it turns around
}	t_part;

typedef struct s_entity_vertex
{
	glm::vec3	pos;
	glm::vec3	normal;
	glm::vec2	uv;			// in the atlas
	glm::vec3	limb;		// swing, height of the joint, bone
}	t_entity_vertex;

/* Triangles, turned counter clockwise when seen from outside. pixel: the size of one in the result */
std::vector<t_entity_vertex>	parts_mesh(const std::vector<t_part> &parts, float pixel);
/*
The same from far: each part is a box. As large as the round one looks from any side, and its corners take the light
like the round edges did.
*/
std::vector<t_entity_vertex>	parts_mesh_simple(const std::vector<t_part> &parts, float pixel);

#endif
