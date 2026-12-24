#include <classes/Game/Spawn.hpp>

void	spawn_entities(t_ecs *ecs, const Params &params, long seed)
{
	ecs->settings = params.ecs;
	/* the random of the ECS (xorshift) must not be 0 */
	ecs->random = (uint32_t)seed * 2654435761u + 1;
	if (ecs->random == 0)
		ecs->random = 2463534242u;
	ecs_spawn_walkers(ecs, params.entities_count, params.player.start, params.entities_radius);
	for (const glm::vec2 &at : params.entities_at)
		ecs_spawn_walker(ecs, at);
}
