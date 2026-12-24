#ifndef ENTITY_MODELS_HPP
#define ENTITY_MODELS_HPP

#include <classes/Game/Parts.hpp>

#define WALKER_PIXEL		(0.75f / 16)	// size of a pixel in blocks
#define WALKER_SWING_ANGLE	0.8f			// SWING_ANGLE in shaders/entity/animation.glsl
#define WALKER_RAISE_ANGLE	2.4f			// of the arms at the top of an attack

/* The parts of a walker that move apart from each other once it is dead (Ragdoll.hpp) */
enum e_walker_bone
{
	WALKER_CHEST,
	WALKER_HEAD,
	WALKER_RIGHT_ARM,
	WALKER_RIGHT_FOREARM,
	WALKER_LEFT_ARM,
	WALKER_LEFT_FOREARM,
	WALKER_RIGHT_LEG,
	WALKER_RIGHT_SHIN,
	WALKER_LEFT_LEG,
	WALKER_LEFT_SHIN,
	WALKER_BONES				// the same in shaders/ragdoll/bones.glsl
};

/*
The shapes of the entities of the ECS. To change one, change its list of parts in EntityModels.cpp.
The player is in PlayerModel.hpp, the guns in GunList.hpp.
*/
std::vector<t_entity_vertex>	entity_model(int model);			// e_model, in blocks
std::vector<t_entity_vertex>	entity_model_simple(int model);		// the same with few triangles, for far away

#endif
