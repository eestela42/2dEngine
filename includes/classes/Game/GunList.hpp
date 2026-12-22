#ifndef GUN_LIST_HPP
#define GUN_LIST_HPP

#include <glm/glm.hpp>
#include <vector>
#include <classes/ECS/Pierce.hpp>
#include <classes/Game/Parts.hpp>

/*
Every gun of the game. GunList.cpp has one block per gun with all of it: what it does, its shape, and its
anchor points. The hands, the bullets, the flash, the wheel, the menu and the parameters follow.

To add a gun:
	1. a name in e_gun
	2. a block in g_guns (GunList.cpp), at the same place in the list
	3. make test T=gun		says if a hand can not reach its anchor
	4. make params-example	writes its parameters
*/
enum e_gun
{
	GUN_PISTOL,
	GUN_RIFLE,
	GUN_SHOTGUN,
	GUN_SNIPER,
	GUN_COUNT
};

/* What it does. params.conf can change it: guns.<name>.<value> */
typedef struct s_gun_info
{
	const char	*name;
	int			magazine;
	float		reload;			// seconds
	float		delay;			// seconds between two shots
	bool		automatic;		// shoots as long as the trigger is held
	int			bullets;		// per shot
	float		spread;			// radians, on each side
	float		damage;			// of each bullet, see walkers.health in params.conf
	float		speed;			// blocks per second
	float		range;			// blocks
	t_pierce	pierce;			// enemies a bullet goes through: from, to, percentage of the bullets (Pierce.hpp)
}	t_gun_info;

/*
Its shape, in pixels (Parts.hpp), looking at +z. The anchor points are points of the gun:
move the parts as you want, then put the points on them.
*/
typedef struct s_gun_shape
{
	glm::vec3			right_hand;		// on the grip
	glm::vec3			left_hand;		// under the barrel, or on the other hand
	glm::vec3			muzzle;			// where the bullets and the flash come out
	/* how the player aims with it */
	glm::vec3			hold;			// where the right hand is, from the feet. Closer: the arm bends more
	float				twist;			// how much the left shoulder comes in front, radians
	std::vector<t_part>	parts;
}	t_gun_shape;

typedef struct s_gun
{
	t_gun_info	info;
	t_gun_shape	shape;
}	t_gun;

extern const t_gun	g_guns[GUN_COUNT];

/* In pixels, on BONE_GUN */
std::vector<t_entity_vertex>	gun_model(int gun);
/* Where the muzzle is when the player aims there, from its feet, in blocks. direction: x and z, length of 1 */
glm::vec3						gun_muzzle(int gun, glm::vec2 direction);

#endif
