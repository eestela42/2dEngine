#ifndef ENTITY_MODELS_HPP
#define ENTITY_MODELS_HPP

#include <glm/glm.hpp>
#include <vector>

#include <classes/ECS/ECS.hpp>
#include <classes/Game/Guns.hpp>
#include <classes/Game/PlayerAnimation.hpp>
#include <classes/Game/Surface.hpp>

/*
The shapes of the entities, of the player and of its guns. No OpenGL here, EntityRenderer draws them.

A model is a list of parts. A part is a box with rounded edges, made of a material of the atlas (Surface.hpp).
The unit is a "pixel": a character is 32 of them high. y = 0 is the ground, +z is the front.
*/
typedef struct s_part
{
	float	x, y, z;		// lowest corner
	float	w, h, d;
	int		material;		// e_material
	float	round;			// 0: a sharp box, 1: as round as it can be
	float	bottom;			// how large the bottom is, compared to the top
	float	swing;			// turns with the walk: 1 or -1, 0 does not
	float	joint;			// height of the joint it turns around
	int		limb;			// e_limb: what the animation of the player moves
}	t_part;

enum e_limb
{
	LIMB_NONE,
	LIMB_RIGHT_ARM,			// the same numbers in shaders/entity/animation.glsl
	LIMB_LEFT_ARM,
	LIMB_HEAD
};

typedef struct s_entity_vertex
{
	glm::vec3	pos;
	glm::vec3	normal;
	glm::vec2	uv;			// in the atlas
	glm::vec3	limb;		// swing, height of the joint, e_limb
}	t_entity_vertex;

/* Triangles, turned counter clockwise when seen from outside. Sizes in blocks. */
std::vector<t_entity_vertex>	entity_model(int model);		// e_model
std::vector<t_entity_vertex>	player_model();
std::vector<t_entity_vertex>	gun_model(int gun);				// e_gun

#endif
