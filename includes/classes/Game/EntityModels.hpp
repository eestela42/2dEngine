#ifndef ENTITY_MODELS_HPP
#define ENTITY_MODELS_HPP

#include <classes/ECS/ECS.hpp>
#include <classes/Game/Parts.hpp>

/*
The shapes of the entities of the ECS. To change one, change its list of parts in EntityModels.cpp.
The player is in PlayerModel.hpp, the guns in GunList.hpp.
*/
std::vector<t_entity_vertex>	entity_model(int model);		// e_model, in blocks

#endif
