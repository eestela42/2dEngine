#ifndef GUNS_HPP
#define GUNS_HPP

#include <glm/glm.hpp>
#include <classes/ECS/ECS.hpp>

/*
The guns of the player: which one is in the hands, what is left in each magazine, when it can shoot.

	guns_scroll(&guns, steps);							the mouse wheel
	if (guns_update(&guns, &trigger, dt))				each frame, true when a shot goes out
		shot = guns_shot(&guns, position, direction);	what the ECS needs to make the bullets

To add a gun: one name in e_gun, one line in g_guns (Guns.cpp), and its boxes in EntityRenderer.cpp.
Only the main thread uses it. No OpenGL here.
*/
enum e_gun
{
	GUN_PISTOL,
	GUN_RIFLE,
	GUN_SHOTGUN,
	GUN_SNIPER,
	GUN_COUNT
};

typedef struct s_gun_info
{
	const char	*name;
	int			magazine;
	float		reload;			// seconds
	float		delay;			// seconds between two shots
	bool		automatic;		// shoots as long as the trigger is held
	bool		two_hands;
	float		length;			// blocks, from the player to the end of the gun
	int			bullets;		// per shot
	float		spread;			// radians, on each side
	float		damage;			// of each bullet. A walker has 100 hp
	float		speed;			// blocks per second
	float		range;			// blocks
	int			pierce;			// enemies a bullet goes through, 0: it stops in the first one
}	t_gun_info;

extern const t_gun_info	g_guns[GUN_COUNT];		// the defaults, params.conf can change them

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

#define GUN_HEIGHT	0.85f		// of the bullets, in blocks: lower than the walls that stop them

/* Full magazines. info: GUN_COUNT of them, g_guns or the ones of the parameters */
void	guns_init(t_guns *guns, const t_gun_info *info = g_guns);
/* steps: guns to go forward, or back when it is negative. It goes around */
void	guns_scroll(t_guns *guns, int steps);
/* The time goes on. True when a shot goes out: at most one per frame */
bool	guns_update(t_guns *guns, const t_trigger *trigger, float dt);
/* The end of the gun when it aims, from the player. y: the one of the hands */
glm::vec3	guns_muzzle(const t_guns *guns, glm::vec2 direction);
t_shot	guns_shot(const t_guns *guns, glm::vec2 position, glm::vec2 direction);

/*
What the mouse points at: the point of the plane y = height under it. mouse: -1..1, y goes up.
False when the camera looks above the horizon.
*/
bool	aim_point(const glm::mat4 &camera_matrix, glm::vec2 mouse, float height, glm::vec3 *point);

#endif
