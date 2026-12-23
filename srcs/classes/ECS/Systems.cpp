#include <classes/ECS/Systems.hpp>

#include <cmath>

#define PLAYER_RADIUS	0.3f		// for the entities. Against the blocks it is player.collision_radius, smaller
#define UNSTICK_RANGE	8
#define PUSH_PASSES		4

/* To [-PI, PI]. The angles are nearly always less than one turn away : no libm call. */
static float	wrap_angle(float angle)
{
	const float turn = 2 * (float)M_PI;

	if (fabsf(angle) > 1.4f * turn)
		return remainderf(angle, turn);
	if (angle > turn / 2)
		return angle - turn;
	if (angle < -turn / 2)
		return angle + turn;
	return angle;
}

/* Entities placed in a wall (the chunk was generated after them) go to the nearest hole. */
static void	sys_unstick(t_ecs *ecs)
{
	ECS_EACH(ecs, id, COMP_POSITION | COMP_COLLIDER)
	{
		const float		radius = ecs->collider[id].radius;
		const glm::vec2	pos = ecs->position[id];
		float			best = INFINITY;

		if (!(tiles_under_box(&ecs->tiles, pos, radius) & TILE_SOLID))
			continue;
		for (int x = -UNSTICK_RANGE; x <= UNSTICK_RANGE; x++)
		for (int y = -UNSTICK_RANGE; y <= UNSTICK_RANGE; y++)
		{
			const glm::vec2	hole = glm::floor(pos) + glm::vec2(x + 0.5f, y + 0.5f);
			const float		dist = glm::length(hole - pos);
			if (dist >= best || tiles_under_box(&ecs->tiles, hole, radius))
				continue;
			best = dist;
			ecs->position[id] = hole;
		}
		ecs->last_pose[id].pos = ecs->position[id];		// a jump, not a move
	}
}

/* Blocked by the terrain : go around it for a moment. dir is the way to the player. */
static void	start_detour(t_ecs *ecs, int id, glm::vec2 dir)
{
	t_chase				*chase = &ecs->chase[id];
	const t_collider	*collider = &ecs->collider[id];

	if (collider->hit.x && collider->hit.y)
	{
		/* in a corner : walk back on one axis, random so it can't loop forever */
		const int axis = ecs_random(ecs, 0, 1) < 0.5f ? 0 : 1;
		chase->detour_dir = glm::vec2(0);
		chase->detour_dir[axis] = dir[axis] > 0 ? -1 : 1;
		chase->detour_time = ecs_random(ecs, 0.4f, 1.2f);
		return;
	}
	const int side = collider->hit.x ? 1 : 0;	// the free axis
	if (chase->detour_time > 0 || fabsf(dir[side]) >= 0.5f)
		return;
	float sign = id % 2 ? 1 : -1;
	if (fabsf(dir[side]) > 0.05f)
		sign = dir[side] > 0 ? 1 : -1;
	chase->detour_dir = dir * 0.3f;
	chase->detour_dir[side] = sign;
	chase->detour_time = 0.4f;
}

/* to_player has a length of 1, or 0 on the player */
static glm::vec2	chase_line(t_ecs *ecs, int id, glm::vec2 to_player)
{
	t_chase *chase = &ecs->chase[id];

	if (ecs->collider[id].hit.x || ecs->collider[id].hit.y)
		start_detour(ecs, id, to_player);
	if (chase->detour_time <= 0)
		return to_player;
	chase->detour_time -= ECS_DT;
	return chase->detour_dir;
}

/* Against a wall, it follows the arrows exactly for a moment: they never touch a corner */
#define STRICT_TIME	0.5f

/*
A crowd can lock a door of one block: two walkers side by side in front of it, the others pushing them from each side.
So who is stuck against a wall gets thinner for the others, until it moves again.
*/
#define STUCK_TIME		0.5f		// seconds before it gets thinner
#define SQUEEZE_SPEED	0.5f		// blocks per second
#define SQUEEZE_MAX		0.2f		// blocks

static void	squeeze(t_ecs *ecs, int id)
{
	t_chase		*chase = &ecs->chase[id];
	t_collider	*collider = &ecs->collider[id];
	const bool	slow = glm::length(ecs->velocity[id].v) < 0.3f * chase->speed;

	chase->stuck_time = slow && chase->detour_time > 0 ? chase->stuck_time + ECS_DT : 0;
	collider->squeeze += (chase->stuck_time > STUCK_TIME ? SQUEEZE_SPEED : -SQUEEZE_SPEED) * ECS_DT;
	collider->squeeze = glm::clamp(collider->squeeze, 0.0f, SQUEEZE_MAX);
}

static glm::vec2	chase_flow(t_ecs *ecs, int id, glm::vec2 to_player)
{
	t_chase		*chase = &ecs->chase[id];
	glm::vec2	dir;

	if (ecs->collider[id].hit.x || ecs->collider[id].hit.y)
		chase->detour_time = STRICT_TIME;
	if (!flow_direction(&ecs->flow, ecs->position[id], ecs->player, chase->detour_time > 0, &dir))
	{
		squeeze(ecs, id);
		return chase_line(ecs, id, to_player);
	}
	if (chase->detour_time > 0)
		chase->detour_time -= ECS_DT;
	squeeze(ecs, id);
	chase->detour_dir = dir;
	return dir;
}

/* To add a way to chase: a name in e_chase, a function like these two, its line here */
static glm::vec2	(*const g_chases[CHASE_COUNT])(t_ecs *ecs, int id, glm::vec2 to_player) = {
	chase_line,
	chase_flow,
};

/* The arrows, if somebody needs them */
static void	sys_flow(t_ecs *ecs)
{
	if (ecs->settings.chase != CHASE_FLOW)
		return;
	ECS_EACH(ecs, id, COMP_CHASE)
	{
		flow_update(&ecs->flow, &ecs->tiles, ecs->player, ecs->settings.flow_radius);
		return;
	}
}

static void	sys_chase(t_ecs *ecs)
{
	ECS_EACH(ecs, id, COMP_POSITION | COMP_VELOCITY | COMP_ROTATION | COMP_CHASE)
	{
		const glm::vec2	to_player = ecs->player - ecs->position[id];
		const float		dist = glm::length(to_player);
		const glm::vec2	dir = g_chases[ecs->settings.chase](ecs, id,
			dist > 0.001f ? to_player / dist : glm::vec2(0));

		/* blend, so the push of an explosion is not erased at once */
		glm::vec2 *v = &ecs->velocity[id].v;
		*v += (dir * ecs->chase[id].speed - *v) * glm::min(1.0f, 6 * ECS_DT);
		if (dist > 0.001f)
			ecs->rotation[id].target = atan2f(dir.x, dir.y);
	}
}

static void	sys_move(t_ecs *ecs)
{
	ECS_EACH(ecs, id, COMP_POSITION | COMP_VELOCITY | COMP_COLLIDER)
	{
		t_velocity	*velocity = &ecs->velocity[id];
		t_collider	*collider = &ecs->collider[id];

		velocity->v *= glm::max(0.0f, 1 - velocity->drag * ECS_DT);
		tiles_move_box(&ecs->tiles, &ecs->position[id], velocity->v * ECS_DT, collider->radius, &collider->hit);
		if (collider->hit.x)
			velocity->v.x = 0;
		if (collider->hit.y)
			velocity->v.y = 0;
	}
}

/*** Push : entities are circles between each other, the grid avoids testing every pair ***/

#define PUSHED	(COMP_POSITION | COMP_COLLIDER | COMP_PUSH)

/* Neighbour cells are neighbours in memory. Far cells can share a slot : grid->cell tells. */
static int	grid_slot(int x, int y)
{
	return (x & (GRID_SIDE - 1)) * GRID_SIDE + (y & (GRID_SIDE - 1));
}

static void	grid_fill(t_ecs *ecs)
{
	t_grid *grid = &ecs->grid;

	for (int i = 0; i < GRID_SIDE * GRID_SIDE; i++)
		grid->head[i] = -1;
	ECS_EACH(ecs, id, PUSHED)
	{
		grid->cell[id] = glm::ivec2(floor_int(ecs->position[id].x), floor_int(ecs->position[id].y));
		const int slot = grid_slot(grid->cell[id].x, grid->cell[id].y);
		grid->next[id] = grid->head[slot];
		grid->head[slot] = id;
	}
}

/* Returns the vector that gets b out of a, 0 if they don't touch */
static glm::vec2	overlap(glm::vec2 a, glm::vec2 b, float radius, int seed)
{
	const glm::vec2	diff = b - a;
	const float		dist = glm::length(diff);

	if (dist >= radius)
		return glm::vec2(0);
	if (dist < 0.0001f)		// same place : any direction, but not the same for everybody
		return radius * glm::vec2(cosf(seed * 2.4f), sinf(seed * 2.4f));
	return diff * ((radius - dist) / dist);
}

/* Stop walking toward what we touch. dir goes from the obstacle to the entity. */
static void	stop_toward(t_ecs *ecs, int id, glm::vec2 dir)
{
	glm::vec2	*v = &ecs->velocity[id].v;
	const float	speed = glm::dot(*v, dir);

	if (speed < 0)
		*v -= dir * speed;
}

/* Moves an entity out of what it touches, as far as the walls let it */
static void	push_out(t_ecs *ecs, int id, glm::vec2 push)
{
	glm::bvec2 hit;

	tiles_move_box(&ecs->tiles, &ecs->position[id], push, ecs->collider[id].radius, &hit);
}

/* The push functions return true when somebody was pushed */
static bool	push_pair(t_ecs *ecs, int a, int b)
{
	const t_collider	*body_a = &ecs->collider[a], *body_b = &ecs->collider[b];
	const glm::vec2		push = overlap(ecs->position[a], ecs->position[b],
		body_a->radius + body_b->radius - body_a->squeeze - body_b->squeeze, a + b);

	if (push == glm::vec2(0))
		return false;
	push_out(ecs, a, push * -0.5f);
	push_out(ecs, b, push * 0.5f);
	const glm::vec2 dir = glm::normalize(push);
	stop_toward(ecs, a, -dir);
	stop_toward(ecs, b, dir);
	return true;
}

static bool	push_neighbours(t_ecs *ecs, int a)
{
	const t_grid	*grid = &ecs->grid;
	bool			pushed = false;

	for (int y = grid->cell[a].y - 1; y <= grid->cell[a].y + 1; y++)
	for (int x = grid->cell[a].x - 1; x <= grid->cell[a].x + 1; x++)
	{
		/* the last ids come first in a slot : after b < a there is nobody left */
		for (int b = grid->head[grid_slot(x, y)]; b > a; b = grid->next[b])
			if (grid->cell[b].x == x && grid->cell[b].y == y)
				pushed |= push_pair(ecs, a, b);
	}
	return pushed;
}

static bool	push_from_player(t_ecs *ecs, int id)
{
	const glm::vec2 push = overlap(ecs->player, ecs->position[id],
		PLAYER_RADIUS + ecs->collider[id].radius, id);

	if (push == glm::vec2(0))
		return false;
	push_out(ecs, id, push);
	stop_toward(ecs, id, glm::normalize(push));
	return true;
}

static void	sys_push(t_ecs *ecs)
{
	bool pushed = true;

	for (int pass = 0; pushed && pass < PUSH_PASSES; pass++)
	{
		pushed = false;
		grid_fill(ecs);
		ECS_EACH(ecs, id, PUSHED)
			pushed |= push_neighbours(ecs, id);
		/* the player is never pushed */
		ECS_EACH(ecs, id, PUSHED)
			pushed |= push_from_player(ecs, id);
	}
}

/*** Bombs and life ***/

#define THROW_MAX	9.0f		// blocks per second: how fast a hit can throw a body

static void	dig_blast(t_ecs *ecs, const t_blast *blast, glm::vec2 bomb)
{
	const glm::vec2	middle = blast_middle(bomb);
	const float		reach = blast->length + 0.5f, half = blast_half_width(blast);

	tiles_dig_disc(&ecs->tiles, bomb, blast->radius);
	if (blast->length <= 0)
		return;
	tiles_dig_box(&ecs->tiles, middle, glm::vec2(reach, half));
	tiles_dig_box(&ecs->tiles, middle, glm::vec2(half, reach));
}

static void	explode(t_ecs *ecs, int bomb)
{
	const glm::vec2	center = ecs->position[bomb];
	const t_blast	blast = ecs->bomb[bomb].blast;
	const float		push = ecs->settings.bomb_push;

	ecs_kill(ecs, bomb);
	ecs->explosions[ecs->explosion_count++ % ECS_MAX_EXPLOSIONS] = {center, blast, push};
	dig_blast(ecs, &blast, center);

	ECS_EACH(ecs, id, COMP_POSITION)
	{
		glm::vec2	way;
		const float	power = blast_power(&blast, center, ecs->position[id], &way);
		if (power <= 0)
			continue;

		if (ecs_has(ecs, id, COMP_VELOCITY))
			ecs->velocity[id].v += way * (push * (0.33f + power));
		if (ecs_has(ecs, id, COMP_BOMB))				// chain reaction
			ecs->bomb[id].fuse = glm::min(ecs->bomb[id].fuse, 0.15f);
		if (!ecs_has(ecs, id, COMP_HEALTH))
			continue;
		ecs->health[id].hp -= ecs->settings.bomb_damage * power;
		ecs->health[id].hurt_time = 0.3f;
		ecs->health[id].up = push * (0.2f + 0.4f * power);
		ecs->health[id].hit = 0;
	}
}

static void	sys_bomb(t_ecs *ecs)
{
	ECS_EACH(ecs, id, COMP_POSITION | COMP_BOMB)
	{
		ecs->bomb[id].fuse -= ECS_DT;
		if (ecs->bomb[id].fuse <= 0)
			explode(ecs, id);
	}
}

/*** Bullets ***/

#define BULLET_RADIUS	0.1f
#define TARGET			(COMP_POSITION | COMP_COLLIDER | COMP_HEALTH)

static bool	was_hit(const t_bullet *bullet, int id)
{
	for (int i = 0; i < BULLET_HITS && i < bullet->hit_count; i++)
		if (bullet->hits[i] == id)
			return true;
	return false;
}

/*
The first living entity on the way that this bullet did not hit yet, -1 if there is none.
It is searched from after to distance, and distance becomes how far it is.
*/
static int	first_target(const t_ecs *ecs, const t_bullet *bullet, glm::vec2 from, glm::vec2 dir,
				float after, float *distance)
{
	int target = -1;

	ECS_EACH(ecs, id, TARGET)
	{
		/* killed in this tick by another bullet: this one is for the next entity */
		if (ecs->health[id].hp <= 0)
			continue;
		/* the center of the entity, seen from the bullet: how far forward, and how far on the side */
		const glm::vec2	to = ecs->position[id] - from;
		const float		along = glm::dot(to, dir);
		const float		side = to.x * dir.y - to.y * dir.x;
		const float		radius = ecs->collider[id].radius + BULLET_RADIUS;

		if (along < -radius || fabsf(side) >= radius)
			continue;
		/* where the line enters the circle */
		const float entry = glm::max(0.0f, along - sqrtf(radius * radius - side * side));
		if (entry < after || entry >= *distance || (along < 0 && glm::length(to) >= radius) || was_hit(bullet, id))
			continue;
		*distance = entry;
		target = id;
	}
	return target;
}

static void	hit_target(t_ecs *ecs, t_bullet *bullet, int target, glm::vec2 pos, glm::vec2 dir)
{
	bullet->hits[bullet->hit_count++ % BULLET_HITS] = target;
	ecs->impacts[ecs->impact_count++ % ECS_MAX_IMPACTS] = {pos, false};
	ecs->health[target].hp -= bullet->damage;
	ecs->health[target].hurt_time = 0.15f;
	ecs->health[target].up = 1.5f;
	ecs->health[target].hit = BULLET_HEIGHT;
	if (!ecs_has(ecs, target, COMP_VELOCITY))
		return;
	/* a small push, stronger with a bigger gun. The last one throws the body away */
	if (ecs->health[target].hp > 0)
		ecs->velocity[target].v += dir * bullet->damage * 0.08f;
	else
		ecs->velocity[target].v = dir * (4 + bullet->damage * 0.03f);
}

/* All the way of the tick is checked : a fast bullet does not jump over anything */
static void	sys_bullet(t_ecs *ecs)
{
	ECS_EACH(ecs, id, COMP_POSITION | COMP_BULLET)
	{
		t_bullet	*bullet = &ecs->bullet[id];

		if (bullet->range <= 0)		// it stopped in the last tick, and was drawn there
		{
			ecs_kill(ecs, id);
			continue;
		}
		const float		speed = glm::length(bullet->v);
		const glm::vec2	dir = bullet->v / speed;
		const glm::vec2	from = ecs->position[id];
		const float		way = glm::min(speed * ECS_DT, bullet->range);
		/* the wall first: only the entities in front of it can still be hit */
		float			end = tiles_ray(&ecs->tiles, from, dir, way);
		const bool		wall = end < way;
		float			last = 0;			// where the last hit was: hits only remembers a few of them
		bool			stopped = false;

		/* from the closest to the furthest, until one stops it */
		while (!stopped)
		{
			float		distance = end;
			const int	target = first_target(ecs, bullet, from, dir, last, &distance);

			if (target < 0)
				break;
			hit_target(ecs, bullet, target, from + dir * distance, dir);
			last = distance;
			stopped = ecs_random(ecs, 0, 1) >= pierce_chance(&bullet->pierce, bullet->hit_count);
			if (stopped)
				end = distance;
		}
		ecs->position[id] = from + dir * end;
		bullet->range = wall || stopped ? 0 : bullet->range - way;
		if (wall && !stopped)
			ecs->impacts[ecs->impact_count++ % ECS_MAX_IMPACTS] = {ecs->position[id], true};
	}
}

/* Turn toward the target by the shortest way */
static void	sys_rotate(t_ecs *ecs)
{
	ECS_EACH(ecs, id, COMP_ROTATION)
	{
		t_rotation	*rotation = &ecs->rotation[id];
		const float	max = rotation->turn_speed * ECS_DT;
		const float	diff = wrap_angle(rotation->target - rotation->yaw);

		rotation->yaw = wrap_angle(rotation->yaw + glm::clamp(diff, -max, max));
	}
}

/* Without hp, an entity leaves the ECS. Its body goes on in the main thread (Ragdoll.hpp) */
static void	sys_health(t_ecs *ecs)
{
	ECS_EACH(ecs, id, COMP_HEALTH)
	{
		const t_health	*health = &ecs->health[id];
		const t_render	*render = &ecs->render[id];

		if (health->hurt_time > 0)
			ecs->health[id].hurt_time -= ECS_DT;
		if (health->hp > 0)
			continue;
		glm::vec2 v = ecs->velocity[id].v;
		if (glm::length(v) > THROW_MAX)
			v *= THROW_MAX / glm::length(v);
		ecs->deaths[ecs->death_count++ % ECS_MAX_DEATHS] = {ecs->position[id], ecs->rotation[id].yaw,
			render->phase, render->swing, render->scale, glm::vec3(v.x, health->up, v.y), health->hit};
		ecs_kill(ecs, id);
	}
}

/* The legs follow the real speed : a blocked entity does not walk */
static void	sys_animate(t_ecs *ecs)
{
	ECS_EACH(ecs, id, COMP_VELOCITY | COMP_RENDER)
	{
		t_render	*render = &ecs->render[id];
		const float	speed = glm::length(ecs->velocity[id].v);
		const float	swing = glm::min(1.0f, speed / 2.5f);

		render->swing += (swing - render->swing) * glm::min(1.0f, 8 * ECS_DT);
		render->phase = wrap_angle(render->phase + glm::min(speed, 5.0f) * 4.2f * ECS_DT);
	}
}

const t_system	g_systems[] = {
	{"unstick",		sys_unstick},
	{"flow",		sys_flow},
	{"chase",		sys_chase},
	{"move",		sys_move},
	{"push",		sys_push},
	{"bomb",		sys_bomb},
	{"bullet",		sys_bullet},
	{"rotate",		sys_rotate},
	{"health",		sys_health},
	{"animate",		sys_animate},
};
const int		g_system_count = sizeof(g_systems) / sizeof(g_systems[0]);
static_assert(sizeof(g_systems) / sizeof(g_systems[0]) <= ECS_MAX_SYSTEMS, "ECS_MAX_SYSTEMS");
