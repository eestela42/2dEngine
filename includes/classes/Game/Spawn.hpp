#ifndef SPAWN_HPP
#define SPAWN_HPP

#include <classes/ECS/ECS.hpp>
#include <classes/Params.hpp>

/*
Who is in the world when it starts, for the game and for the simulation without a window:
entities.count walkers at random around player.start, then one per entity line. Same seed, same places.
It gives its settings to the ECS too. Only before the ECS thread starts.
*/
void	spawn_entities(t_ecs *ecs, const Params &params, long seed);

#endif
