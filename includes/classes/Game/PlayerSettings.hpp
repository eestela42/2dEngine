#ifndef PLAYER_SETTINGS_HPP
#define PLAYER_SETTINGS_HPP

#include <glm/glm.hpp>

/* How the player moves (player.xxx in params.conf). The guns are in GunList.hpp */
typedef struct s_player_settings
{
	glm::vec2	start = glm::vec2(0);		// x z
	float		speed = 0.10f;				// blocks per frame
	float		sprint = 20.0f;				// times faster
	float		collision_radius = 0.2f;	// against the blocks
	float		health = 100;				// walkers.damage is what a blow takes
	float		heal = 10;					// per second, HEAL_WAIT seconds after the last blow
	bool		collision = true;			// stopped by the blocks
}	t_player_settings;

#endif
