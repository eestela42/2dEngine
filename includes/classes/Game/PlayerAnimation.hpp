#ifndef PLAYER_ANIMATION_HPP
#define PLAYER_ANIMATION_HPP

#include <glm/glm.hpp>
#include <classes/Game/Guns.hpp>

/*
How the character of the player moves its body: it stands, walks, runs, puts a bomb down,
holds a gun, aims, shoots and reloads.
It only looks at where the player is: blocked by a wall, the legs stop.

	each frame: player_anim_update(&anim, position, direction, bombs_placed, dt);
	            player_anim_guns(&anim, guns, aiming, dt);		(without it: empty hands)
	            const t_body body = player_anim_body(&anim);

To add an animation: something to remember in t_player_anim, moved in player_anim_update,
and what it does to the body in player_anim_body. No OpenGL here, EntityRenderer draws the body.
*/
typedef struct s_player_anim
{
	bool		started;
	glm::vec3	position;		// in the last frame
	int			bombs;			// placed until the last frame
	float		time;
	float		yaw;
	float		speed;			// blocks per second, smoothed
	float		run;			// 0: walks, 1: runs
	float		swing;			// how far the legs go
	float		phase;			// of the legs, radians
	float		place_time;		// seconds left to put the bomb down

	bool		armed;
	int			gun;
	int			shots;			// until the last frame
	float		aim;			// 0: the gun looks at the ground, 1: in front
	float		recoil;			// 1 when it shoots, then 0
	float		reload;			// 0: no, then 0..1 until it is done
}	t_player_anim;

/* Angles in radians, a positive one goes backwards for a limb and forwards for the body */
typedef struct s_body
{
	glm::vec3	position;
	float		yaw;
	float		phase;			// the legs and the arms swing with sin(phase)
	float		swing;
	float		right_arm;		// added to the swing
	float		left_arm;
	float		lean;
	float		head;			// turned to the side
	int			gun;			// in the right hand, -1: none
}	t_body;

#define PLAYER_PIXEL		(0.85f / 16)	// size of a pixel of its skin: it is 1.7 blocks high
#define PLAYER_LEG			(12 * PLAYER_PIXEL)
#define LIMB_SWING_ANGLE	0.8f			// the same in shaders/entity/animation.glsl

void	player_anim_update(t_player_anim *anim, glm::vec3 position, glm::vec3 direction, int bombs, float dt);
/* Before player_anim_body. aiming: the gun is in front, else it looks at the ground */
void	player_anim_guns(t_player_anim *anim, const t_guns *guns, bool aiming, float dt);
t_body	player_anim_body(const t_player_anim *anim);

#endif
