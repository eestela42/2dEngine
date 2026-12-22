#ifndef PLAYER_ANIMATION_HPP
#define PLAYER_ANIMATION_HPP

#include <glm/glm.hpp>
#include <classes/Game/Guns.hpp>
#include <classes/Game/Skeleton.hpp>

/*
How the player moves its body: it stands, walks, runs, puts a bomb down, holds a gun, aims, shoots and reloads.
It only looks at where the player is: blocked by a wall, the legs stop.

	each frame: player_anim_update(&anim, position, direction, bombs_placed, dt);
	            player_anim_guns(&anim, guns, aiming, dt);		(without it: empty hands)
	            player_anim_body(&anim, &body);

The first two remember what is going on, the last one makes a t_stance from it: where the hands and the feet go.
The elbows and the knees follow alone (Skeleton.hpp).

To add an animation: something to remember in t_player_anim, moved in one of the first two, and a function that
changes the stance, called by player_anim_body. No OpenGL here, EntityRenderer draws the body.
*/
typedef struct s_player_anim
{
	bool		started;
	glm::vec3	position;		// in the last frame
	int			bombs;			// placed until the last frame
	float		time;
	float		yaw;
	float		target_yaw;		// where it wants to look
	float		speed;			// blocks per second, smoothed
	glm::vec2	way;			// where it goes, seen by the body: x its left, y its front
	float		run;			// 0: walks, 1: runs
	float		swing;			// how far the legs go
	float		phase;			// of the legs, radians
	float		place_time;		// seconds left to put the bomb down

	bool		armed;
	int			gun;
	int			shots;			// until the last frame
	float		aim;			// 0: the gun is held low, 1: in front
	float		recoil;			// 1 when it shoots, then 0
	float		change;			// 1 when it takes another gun, then 0
	float		reload;			// 0: no, then 0..1 until it is done
}	t_player_anim;

/* Ready to be drawn */
typedef struct s_body
{
	t_stance	stance;
	glm::mat4	bones[BONE_COUNT];
	int			gun;			// in the hands, -1: none
	glm::vec3	muzzle;			// of the gun, in the world
}	t_body;

void	player_anim_update(t_player_anim *anim, glm::vec3 position, glm::vec3 direction, int bombs, float dt);
/* aiming: the gun is in front, else it is held low */
void	player_anim_guns(t_player_anim *anim, const t_guns *guns, bool aiming, float dt);
void	player_anim_body(const t_player_anim *anim, t_body *body);

#endif
