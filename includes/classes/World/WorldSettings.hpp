#ifndef WORLD_SETTINGS_HPP
#define WORLD_SETTINGS_HPP

/* What the world is made from (world.xxx in params.conf) */
typedef struct s_world_settings
{
	long	seed = 0;				// of the terrain and of the entities, 0: a random one
	int		render_distance = 16;	// chunks loaded around the player, in each direction
	int		stone_percent = 5;		// chance (0-100) that a block is stone
}	t_world_settings;

#endif
