#ifndef GUNS_HPP
#define GUNS_HPP

#include <glm/glm.hpp>
#include <classes/ECS/ECS.hpp>
#include <classes/Game/GunList.hpp>

/*
The guns of the player: which one is in the hands, what is left in each magazine, when it can shoot.

	guns_scroll(&guns, steps);							the mouse wheel
	if (guns_update(&guns, &trigger, dt))				each frame, true when a shot goes out
		shot = guns_shot(&guns, position, direction);	what the ECS needs to make the bullets

What each gun is, and how to add one: GunList.hpp.
Only the main thread uses it. No OpenGL here.
*/
typedef struct s_guns
{
	t_gun_info	info[GUN_COUNT];	// what they can do in this game
	int		current;
	int		ammo[GUN_COUNT];
	float	wait;				// seconds before the next shot
	float	reload;				// seconds left, 0: not reloading
	int		shots;				// since the start, for the animation and the flash
}	t_guns;

typedef struct s_trigger
{
	bool	held;
	bool	pressed;			// in this frame
	bool	reload;
}	t_trigger;

#define GUN_HEIGHT	BULLET_HEIGHT	// what the mouse aims at

/* Full magazines. info: GUN_COUNT of them, for example the ones of the parameters. Without: the ones of g_guns */
void	guns_init(t_guns *guns, const t_gun_info *info = nullptr);
/* steps: guns to go forward, or back when it is negative. It goes around */
void	guns_scroll(t_guns *guns, int steps);
/* The time goes on. True when a shot goes out: at most one per frame */
bool	guns_update(t_guns *guns, const t_trigger *trigger, float dt);
/* It hits from the center of the player, and is drawn from the muzzle of the gun */
t_shot	guns_shot(const t_guns *guns, glm::vec2 position, glm::vec2 direction);

/*
What the mouse points at: the point of the plane y = height under it. mouse: -1..1, y goes up.
False when the camera looks above the horizon.
*/
bool	aim_point(const glm::mat4 &camera_matrix, glm::vec2 mouse, float height, glm::vec3 *point);

#endif
