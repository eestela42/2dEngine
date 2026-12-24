#include <classes/Game/Guns.hpp>

#include <algorithm>

void	guns_init(t_guns *guns, const t_gun_info *info)
{
	*guns = t_guns();
	for (int i = 0; i < GUN_COUNT; i++)
	{
		guns->info[i] = info ? info[i] : g_guns[i].info;
		guns->ammo[i] = guns->info[i].magazine;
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

t_shot	guns_shot(const t_guns *guns, glm::vec2 position, glm::vec2 direction)
{
	const t_gun_info	*gun = &guns->info[guns->current];

	return {position, direction, gun->bullets, gun->spread, gun->speed, gun->range, gun->damage,
		gun_muzzle(guns->current, direction), gun->pierce};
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
