#ifndef PLAYER_MODEL_HPP
#define PLAYER_MODEL_HPP

#include <classes/Game/Parts.hpp>

/*
What the player looks like. To change its clothes, change the parts in PlayerModel.cpp:
each one follows a bone (Skeleton.hpp), the animations do not know about them.
*/
std::vector<t_entity_vertex>	player_model();			// in pixels

#endif
