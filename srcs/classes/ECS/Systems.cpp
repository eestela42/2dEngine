#include <classes/ECS/Systems.hpp>

#include <cmath>

/* Tolerance when a box touches a block, above the float precision at 10 000 blocks */
#define EPS				0.002f
#define MAX_STEP		0.4f	// a move is cut in steps smaller than a block
#define PLAYER_RADIUS	0.3f
#define UNSTICK_RANGE	8
#define PUSH_PASSES		4

/*** Terrain helpers ***/

static int	floor_int(float value)
{
	return (int)floorf(value);
}

/* Is one of the blocks under the box of this kind ? */
static bool	box_touches(const t_terrain *terrain, glm::vec2 pos, float radius, int tile)
{
	for (int x = floor_int(pos.x - radius + EPS); x <= floor_int(pos.x + radius - EPS); x++)
		for (int y = floor_int(pos.y - radius + EPS); y <= floor_int(pos.y + radius - EPS); y++)
			if (terrain->tile(terrain->ctx, x, y) == tile)
				return true;
	return false;
}

/* An unloaded chunk is a wall : we don't know what is inside. */
static bool	box_blocked(const t_terrain *terrain, glm::vec2 pos, float radius)
{
	return box_touches(terrain, pos, radius, TILE_SOLID)
		|| box_touches(terrain, pos, radius, TILE_UNLOADED);
}

/* Move on one axis, stop against the block in front. Returns 1 when blocked. */
static int	move_axis(const t_terrain *terrain, glm::vec2 *pos, int axis, float delta, float radius)
{
	glm::vec2 next = *pos;

	if (delta == 0)
		return 0;
	next[axis] += delta;
	if (!box_blocked(terrain, next, radius))
	{
		*pos = next;
		return 0;
	}
	if (delta > 0)
		(*pos)[axis] = floorf(next[axis] + radius - EPS) - radius;
	else
		(*pos)[axis] = floorf(next[axis] - radius + EPS) + 1 + radius;
	return 1;
}

/* Axis by axis, so a blocked entity slides along the wall */
static void	move_box(t_ecs *ecs, int id, glm::vec2 delta, int *hit_x, int *hit_y)
{
	const float	radius = ecs->collider[id].radius;
	glm::vec2	*pos = &ecs->position[id];

	*hit_x = 0;
	*hit_y = 0;
	if (box_blocked(&ecs->terrain, *pos, radius))	// its chunk is not loaded
	{
		*hit_x = *hit_y = 1;
		return;
	}
	const float	longest = glm::max(fabsf(delta.x), fabsf(delta.y));
	const int	steps = glm::max(1, (int)ceilf(longest / MAX_STEP));
	const glm::vec2 step = delta / (float)steps;
	for (int i = 0; i < steps; i++)
	{
		if (!*hit_x)
			*hit_x = move_axis(&ecs->terrain, pos, 0, step.x, radius);
		if (!*hit_y)
			*hit_y = move_axis(&ecs->terrain, pos, 1, step.y, radius);
	}
}

static float	wrap_angle(float angle)
{
	return remainderf(angle, 2 * (float)M_PI);
}

/*** Systems ***/

/* Entities placed in a wall (the chunk was generated after them) go to the nearest hole. */
static void	sys_unstick(t_ecs *ecs, const int *ids, int count)
{
	for (int i = 0; i < count; i++)
	{
		const int		id = ids[i];
		const float		radius = ecs->collider[id].radius;
		const glm::vec2	pos = ecs->position[id];
		float			best = INFINITY;

		if (!box_touches(&ecs->terrain, pos, radius, TILE_SOLID))
			continue;
		for (int x = -UNSTICK_RANGE; x <= UNSTICK_RANGE; x++)
		for (int y = -UNSTICK_RANGE; y <= UNSTICK_RANGE; y++)
		{
			const glm::vec2 hole = glm::floor(pos) + glm::vec2(x + 0.5f, y + 0.5f);
			const float dist = glm::length(hole - pos);
			if (dist >= best || box_blocked(&ecs->terrain, hole, radius))
				continue;
			best = dist;
			ecs->position[id] = hole;
		}
		ecs->prev_pose[id].pos = ecs->position[id];		// a jump, not a move
	}
}

/* Blocked by the terrain : go around it for a moment. dir is the way to the player. */
static void	start_detour(t_ecs *ecs, int id, glm::vec2 dir)
{
	t_chase				*chase = &ecs->chase[id];
	const t_collider	*collider = &ecs->collider[id];

	if (collider->hit_x && collider->hit_y)
	{
		/* in a corner : walk back on one axis, random so it can't loop forever */
		const int axis = ecs_random(ecs, 0, 1) < 0.5f ? 0 : 1;
		chase->detour_dir = glm::vec2(0);
		chase->detour_dir[axis] = dir[axis] > 0 ? -1 : 1;
		chase->detour_time = ecs_random(ecs, 0.4f, 1.2f);
		return;
	}
	const int side = collider->hit_x ? 1 : 0;	// the free axis
	if (chase->detour_time > 0 || fabsf(dir[side]) >= 0.5f)
		return;
	float sign = id % 2 ? 1 : -1;
	if (fabsf(dir[side]) > 0.05f)
		sign = dir[side] > 0 ? 1 : -1;
	chase->detour_dir = dir * 0.3f;
	chase->detour_dir[side] = sign;
	chase->detour_time = 0.4f;
}

static void	sys_chase(t_ecs *ecs, const int *ids, int count)
{
	for (int i = 0; i < count; i++)
	{
		const int			id = ids[i];
		t_chase				*chase = &ecs->chase[id];
		const t_collider	*collider = &ecs->collider[id];
		const glm::vec2		to_player = ecs->player - ecs->position[id];
		const float			dist = glm::length(to_player);
		glm::vec2			dir(0);

		if (dist > 0.001f)
			dir = to_player / dist;

		if (collider->hit_x || collider->hit_y)
			start_detour(ecs, id, dir);
		if (chase->detour_time > 0)
		{
			chase->detour_time -= ECS_DT;
			dir = chase->detour_dir;
		}

		/* blend, so the push of an explosion is not erased at once */
		glm::vec2 *v = &ecs->velocity[id].v;
		*v += (dir * chase->speed - *v) * glm::min(1.0f, 6 * ECS_DT);
		if (dist > 0.001f)
			ecs->rotation[id].target = atan2f(dir.x, dir.y);
	}
}

static void	sys_move(t_ecs *ecs, const int *ids, int count)
{
	for (int i = 0; i < count; i++)
	{
		const int	id = ids[i];
		t_velocity	*velocity = &ecs->velocity[id];
		t_collider	*collider = &ecs->collider[id];

		velocity->v *= glm::max(0.0f, 1 - velocity->drag * ECS_DT);
		move_box(ecs, id, velocity->v * ECS_DT, &collider->hit_x, &collider->hit_y);
		if (collider->hit_x)
			velocity->v.x = 0;
		if (collider->hit_y)
			velocity->v.y = 0;
	}
}

/*
Entities are circles between each other.
A grid of 1 block cells (a hash table of linked lists) avoids testing every pair.
*/
#define GRID_SIZE 8192

typedef struct s_grid
{
	int			head[GRID_SIZE];
	int			next[ECS_MAX_ENTITIES];
	glm::ivec2	cell[ECS_MAX_ENTITIES];
}	t_grid;

static int	grid_slot(glm::ivec2 cell)
{
	return ((uint32_t)cell.x * 73856093u ^ (uint32_t)cell.y * 19349663u) % GRID_SIZE;
}

static void	grid_fill(t_grid *grid, const t_ecs *ecs, const int *ids, int count)
{
	for (int i = 0; i < GRID_SIZE; i++)
		grid->head[i] = -1;
	for (int i = 0; i < count; i++)
	{
		const int id = ids[i];
		grid->cell[id] = glm::ivec2(glm::floor(ecs->position[id]));
		const int slot = grid_slot(grid->cell[id]);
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

static void	push_pair(t_ecs *ecs, int a, int b)
{
	int	hit_x, hit_y;
	const glm::vec2 push = overlap(ecs->position[a], ecs->position[b],
		ecs->collider[a].radius + ecs->collider[b].radius, a + b);

	if (push == glm::vec2(0))
		return;
	move_box(ecs, a, push * -0.5f, &hit_x, &hit_y);
	move_box(ecs, b, push * 0.5f, &hit_x, &hit_y);
	stop_toward(ecs, a, -glm::normalize(push));
	stop_toward(ecs, b, glm::normalize(push));
}

static void	sys_push(t_ecs *ecs, const int *ids, int count)
{
	static t_grid	grid;		// only the ECS thread comes here
	int				hit_x, hit_y;

	for (int pass = 0; pass < PUSH_PASSES; pass++)
	{
		grid_fill(&grid, ecs, ids, count);
		for (int i = 0; i < count; i++)
		{
			const int a = ids[i];
			for (int n = 0; n < 9; n++)
			{
				const glm::ivec2 cell = grid.cell[a] + glm::ivec2(n % 3 - 1, n / 3 - 1);
				for (int b = grid.head[grid_slot(cell)]; b != -1; b = grid.next[b])
					if (b > a && grid.cell[b] == cell)
						push_pair(ecs, a, b);
			}
		}
		/* the player is never pushed, a bomb can be dropped at its feet */
		for (int i = 0; i < count; i++)
		{
			const int id = ids[i];
			if (ecs_has(ecs, id, COMP_BOMB))
				continue;
			const glm::vec2 push = overlap(ecs->player, ecs->position[id],
				PLAYER_RADIUS + ecs->collider[id].radius, id);
			if (push == glm::vec2(0))
				continue;
			move_box(ecs, id, push, &hit_x, &hit_y);
			stop_toward(ecs, id, glm::normalize(push));
		}
	}
}

/* Turn toward the target by the shortest way */
static void	sys_rotate(t_ecs *ecs, const int *ids, int count)
{
	for (int i = 0; i < count; i++)
	{
		t_rotation	*rotation = &ecs->rotation[ids[i]];
		const float	max = rotation->turn_speed * ECS_DT;
		const float	diff = wrap_angle(rotation->target - rotation->yaw);

		rotation->yaw = wrap_angle(rotation->yaw + glm::clamp(diff, -max, max));
	}
}

static void	explode(t_ecs *ecs, int bomb)
{
	const glm::vec2	center = ecs->position[bomb];
	const float		radius = ecs->bomb[bomb].radius;

	ecs_kill(ecs, bomb);
	ecs_spawn_blast(ecs, center, radius);

	for (int x = floor_int(center.x - radius); x <= floor_int(center.x + radius); x++)
		for (int y = floor_int(center.y - radius); y <= floor_int(center.y + radius); y++)
			if (glm::length(glm::vec2(x + 0.5f, y + 0.5f) - center) <= radius)
				ecs->terrain.break_tile(ecs->terrain.ctx, x, y);

	for (int id = 0; id < ecs->end; id++)
	{
		if (!ecs_has(ecs, id, COMP_POSITION | COMP_VELOCITY))
			continue;
		const glm::vec2	diff = ecs->position[id] - center;
		const float		dist = glm::length(diff);
		if (dist >= radius)
			continue;

		const float power = 1 - dist / radius;			// 1 at the center, 0 at the edge
		if (dist > 0.001f)
			ecs->velocity[id].v += diff / dist * (4 + 12 * power);
		if (ecs_has(ecs, id, COMP_BOMB))				// chain reaction
			ecs->bomb[id].fuse = glm::min(ecs->bomb[id].fuse, 0.15f);
		if (!ecs_has(ecs, id, COMP_HEALTH))
			continue;
		ecs->health[id].hp -= 200 * power;
		ecs->health[id].hurt_time = 0.3f;
	}
}

static void	sys_bomb(t_ecs *ecs, const int *ids, int count)
{
	for (int i = 0; i < count; i++)
	{
		const int id = ids[i];

		ecs->rotation[id].target = ecs->rotation[id].yaw + glm::length(ecs->velocity[id].v) * ECS_DT;
		ecs->rotation[id].turn_speed = 20;
		ecs->bomb[id].fuse -= ECS_DT;
		if (ecs->bomb[id].fuse <= 0)
			explode(ecs, id);
	}
}

/* Without hp, an entity loses its brain, falls and disappears */
static void	sys_health(t_ecs *ecs, const int *ids, int count)
{
	for (int i = 0; i < count; i++)
	{
		const int id = ids[i];

		if (ecs->health[id].hurt_time > 0)
			ecs->health[id].hurt_time -= ECS_DT;
		if (ecs->health[id].hp > 0)
			continue;
		ecs->mask[id] &= ~(COMP_HEALTH | COMP_CHASE | COMP_PUSH | COMP_ROTATION);
		ecs->mask[id] |= COMP_LIFETIME;
		ecs->health[id].hurt_time = 0;
		ecs->lifetime[id].left = ecs->lifetime[id].total = 1;
		ecs->velocity[id].drag = 4;
	}
}

/* The legs follow the real speed : a blocked entity does not walk */
static void	sys_animate(t_ecs *ecs, const int *ids, int count)
{
	for (int i = 0; i < count; i++)
	{
		t_render	*render = &ecs->render[ids[i]];
		const float	speed = glm::length(ecs->velocity[ids[i]].v);
		const float	swing = glm::min(1.0f, speed / 2.5f);

		render->swing += (swing - render->swing) * glm::min(1.0f, 8 * ECS_DT);
		render->phase = wrap_angle(render->phase + glm::min(speed, 5.0f) * 4.2f * ECS_DT);
	}
}

static void	sys_lifetime(t_ecs *ecs, const int *ids, int count)
{
	for (int i = 0; i < count; i++)
	{
		ecs->lifetime[ids[i]].left -= ECS_DT;
		if (ecs->lifetime[ids[i]].left <= 0)
			ecs_kill(ecs, ids[i]);
	}
}

const t_system	g_systems[] = {
	{"unstick",		COMP_POSITION | COMP_COLLIDER,								sys_unstick},
	{"chase",		COMP_POSITION | COMP_VELOCITY | COMP_ROTATION | COMP_CHASE,	sys_chase},
	{"move",		COMP_POSITION | COMP_VELOCITY | COMP_COLLIDER,				sys_move},
	{"push",		COMP_POSITION | COMP_COLLIDER | COMP_PUSH,					sys_push},
	{"bomb",		COMP_POSITION | COMP_BOMB,									sys_bomb},
	{"rotate",		COMP_ROTATION,												sys_rotate},
	{"health",		COMP_HEALTH,												sys_health},
	{"animate",		COMP_VELOCITY | COMP_RENDER,								sys_animate},
	{"lifetime",	COMP_LIFETIME,												sys_lifetime},
};
const int		g_system_count = sizeof(g_systems) / sizeof(g_systems[0]);
