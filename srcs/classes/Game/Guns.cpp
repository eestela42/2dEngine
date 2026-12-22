#include <classes/Game/Guns.hpp>

#include <algorithm>

const t_gun_info	g_guns[GUN_COUNT] = {
	/*			magazine	reload	delay	automatic	2 hands	length	bullets	spread	damage	speed	range	pierce */
	{"Pistol",	15,			0.9f,	0.12f,	false,		false,	0.8f,	1,		0.02f,	34,		60,		35,		100},
	{"Rifle",	45,			1.5f,	0.05f,	true,		true,	1.1f,	1,		0.05f,	20,		80,		45,		100},
	{"Shotgun",	8,			1.8f,	0.35f,	false,		true,	1.05f,	8,		0.16f,	16,		60,		16,		100},
	{"Sniper",	6,			2.0f,	0.5f,	false,		true,	1.3f,	1,		0,		150,	150,	100,	100},
};

void	guns_init(t_guns *guns, const t_gun_info *info)
{
	*guns = t_guns();
	for (int i = 0; i < GUN_COUNT; i++)
	{
		guns->info[i] = info[i];
		guns->ammo[i] = info[i].magazine;
	}
}

/* A magazine that was not finished is lost: the reload starts again when the gun comes back */
void	guns_scroll(t_guns *guns, int steps)
{
	const int next = ((guns->current + steps) % GUN_COUNT + GUN_COUNT) % GUN_COUNT;

	if (next == guns->current)
		return;
	guns->current = next;
	guns->reload = 0;
	guns->wait = 0.2f;		// the time to take it
}

static void	reload(t_guns *guns, float dt)
{
	guns->reload -= dt;
	if (guns->reload > 0)
		return;
	guns->reload = 0;
	guns->ammo[guns->current] = guns->info[guns->current].magazine;
}

bool	guns_update(t_guns *guns, const t_trigger *trigger, float dt)
{
	const t_gun_info	*gun = &guns->info[guns->current];
	int					*ammo = &guns->ammo[guns->current];

	/* a bit late is kept for the next shot, so the fire rate does not depend on the fps */
	guns->wait = std::max(guns->wait - dt, -dt);
	if (guns->reload > 0)
	{
		reload(guns, dt);
		return false;
	}
	if ((trigger->reload && *ammo < gun->magazine) || *ammo == 0)
	{
		guns->reload = gun->reload;
		return false;
	}
	if (guns->wait > 0 || !(trigger->pressed || (gun->automatic && trigger->held)))
		return false;
	guns->wait += gun->delay;
	guns->shots++;
	(*ammo)--;
	return true;
}

glm::vec3	guns_muzzle(const t_guns *guns, glm::vec2 direction)
{
	const float	length = guns->info[guns->current].length;
	const float	right = 0.32f;		// it is in the right hand

	return glm::vec3(direction.x * length - direction.y * right, 1.17f, direction.y * length + direction.x * right);
}

t_shot	guns_shot(const t_guns *guns, glm::vec2 position, glm::vec2 direction)
{
	const t_gun_info	*gun = &guns->info[guns->current];
	const glm::vec3		muzzle = guns_muzzle(guns, direction);

	return {position, direction, gun->bullets, gun->spread, gun->speed, gun->range, gun->damage,
		glm::vec2(muzzle.x, muzzle.z), gun->pierce};
}

bool	aim_point(const glm::mat4 &camera_matrix, glm::vec2 mouse, float height, glm::vec3 *point)
{
	const glm::mat4	inverse = glm::inverse(camera_matrix);
	const glm::vec4	near = inverse * glm::vec4(mouse, -1, 1);
	const glm::vec4	middle = inverse * glm::vec4(mouse, 0, 1);
	const glm::vec3	from = glm::vec3(near) / near.w;
	const glm::vec3	way = glm::vec3(middle) / middle.w - from;
	const float		down = height - from.y;

	/* the plane has to be in front of the camera */
	if (way.y == 0 || down / way.y <= 0)
		return false;
	*point = from + way * (down / way.y);
	return true;
}
