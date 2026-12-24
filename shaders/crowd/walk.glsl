/* For each walker, alone: sys_unstick, sys_chase, sys_move */
layout (local_size_x = 128) in;

#define FLOW_WALL		0
#define FLOW_START		1
#define FLOW_DIAGONAL	7
#define FLOW_UNKNOWN	0xfffffff

layout (std430, binding = 0) buffer Positions { vec2 position[]; };
layout (std430, binding = 1) buffer Velocities { vec2 velocity[]; };
layout (std430, binding = 2) buffer Anims { vec4 anim[]; };			// yaw, target, phase, swing
layout (std430, binding = 3) buffer Chases { Chase chase[]; };
layout (std430, binding = 4) readonly buffer Healths { Health health[]; };
layout (std430, binding = 6) buffer PosesLast { Pose pose_last[]; };
layout (std430, binding = 9) readonly buffer Camps { int camps[]; };	// see hunt.glsl
layout (std430, binding = 8) readonly buffer Flow { uint flow[]; };	// cost << 4 | arrow

const ivec2 WAYS[8] = ivec2[8](ivec2(1, 0), ivec2(-1, 0), ivec2(0, 1), ivec2(0, -1),
	ivec2(1, 1), ivec2(-1, -1), ivec2(1, -1), ivec2(-1, 1));

/*** Unstick ***/

#define UNSTICK_RANGE	8

vec2	nearest_hole(vec2 pos, float radius)
{
	vec2	found = pos;
	float	best = 1e9;

	for (int x = -UNSTICK_RANGE; x <= UNSTICK_RANGE; x++)
	for (int y = -UNSTICK_RANGE; y <= UNSTICK_RANGE; y++)
	{
		const vec2	hole = floor(pos) + vec2(x, y) + 0.5;
		const float	dist = length(hole - pos);
		if (dist >= best || tiles_under_box(hole, radius) != 0u)
			continue;
		best = dist;
		found = hole;
	}
	return found;
}

/*** Flow field ***/

struct Field
{
	int		first;		// in the buffer
	int		side;		// 0: there is none
	ivec2	corner;
};

int		cost_at(Field field, ivec2 tile)
{
	return int(flow[field.first + tile.x * field.side + tile.y] >> 4);
}

bool	line_is_a_way(Field field, ivec2 tile, vec2 pos, vec2 line)
{
	const vec2	ahead = pos + line / max(abs(line.x), abs(line.y));
	const ivec2	way = ivec2(floor(ahead)) - ivec2(floor(pos));
	const int	next = cost_at(field, tile + way);

	return next != FLOW_WALL && next < cost_at(field, tile)
		&& cost_at(field, tile + ivec2(way.x, 0)) != FLOW_WALL && cost_at(field, tile + ivec2(0, way.y)) != FLOW_WALL;
}

bool	flow_direction(Field field, vec2 pos, vec2 to_player, bool exact, out vec2 dir)
{
	const ivec2 tile = ivec2(floor(pos)) - field.corner;

	dir = to_player;
	if (tile.x < 1 || tile.y < 1 || tile.x > field.side - 2 || tile.y > field.side - 2)
		return false;
	const uint	cell = flow[field.first + tile.x * field.side + tile.y];
	const int	cost = int(cell >> 4);
	if (cost == FLOW_UNKNOWN || cost == FLOW_WALL)
		return false;
	if (cost <= FLOW_START + FLOW_DIAGONAL || (!exact && line_is_a_way(field, tile, pos, dir)))
		return true;
	dir = normalize(floor(pos) + 0.5 + vec2(WAYS[cell & 7u]) - pos);
	return true;
}

/*** Chase ***/

#define STRICT_TIME		0.5
#define STUCK_TIME		0.5
#define SQUEEZE_SPEED	0.5
#define SQUEEZE_MAX		0.2

void	start_detour(inout Chase c, uint id, vec2 dir)
{
	if (c.hit == 3u)
	{
		const int axis = random(id, 0u, 0.0, 1.0) < 0.5 ? 0 : 1;
		c.detour_dir = vec2(0);
		c.detour_dir[axis] = dir[axis] > 0.0 ? -1.0 : 1.0;
		c.detour_time = random(id, 1u, 0.4, 1.2);
		return;
	}
	const int side = (c.hit & 1u) != 0u ? 1 : 0;
	if (c.detour_time > 0.0 || abs(dir[side]) >= 0.5)
		return;
	float way = id % 2u == 1u ? 1.0 : -1.0;
	if (abs(dir[side]) > 0.05)
		way = dir[side] > 0.0 ? 1.0 : -1.0;
	c.detour_dir = dir * 0.3;
	c.detour_dir[side] = way;
	c.detour_time = 0.4;
}

void	squeeze(inout Chase c, vec2 v)
{
	const bool slow = length(v) < 0.3 * c.speed;

	c.stuck_time = slow && c.detour_time > 0.0 ? c.stuck_time + DT : 0.0;
	c.squeeze += (c.stuck_time > STUCK_TIME ? SQUEEZE_SPEED : -SQUEEZE_SPEED) * DT;
	c.squeeze = clamp(c.squeeze, 0.0, SQUEEZE_MAX);
}

vec2	choose_direction(inout Chase c, uint id, vec2 pos, vec2 v, vec2 to_player)
{
	const bool	exact = c.hit != 0u || c.detour_time > 0.0;
	vec2		dir;

	if (flow_direction(Field(0, flow_side, flow_corner), pos, to_player, exact, dir)
		|| flow_direction(Field(far_first, far_side, far_corner), pos, to_player, exact, dir))
	{
		if (c.hit != 0u)
			c.detour_time = STRICT_TIME;
		if (c.detour_time > 0.0)
			c.detour_time -= DT;
		squeeze(c, v);
		c.detour_dir = dir;
		return dir;
	}
	/* only with a flow field, as on the CPU */
	if (flow_side > 0)
		squeeze(c, v);
	else
		c.squeeze = 0.0;
	/* too far to know: straight, and around what blocks it */
	if (c.hit != 0u)
		start_detour(c, id, to_player);
	if (c.detour_time <= 0.0)
		return to_player;
	c.detour_time -= DT;
	return c.detour_dir;
}

/* As in Systems.cpp: the way to the middle of the closest group of enemies, if the player is not closer */
void	hunt(uint id, vec2 pos, float player_dist, inout vec2 dir)
{
	const ivec2	middle = ivec2(floor(pos / float(HUNT_CELL)));
	const uint	enemy = 1u - camp_of(id);
	float		closest = min(player_dist, hunt_range);

	for (int x = middle.x - 1; x <= middle.x + 1; x++)
	for (int y = middle.y - 1; y <= middle.y + 1; y++)
	{
		const int	place = hunt_place(ivec2(x, y), enemy);
		if (place < 0 || camps[place] == 0)
			continue;
		const vec2	way = vec2(x, y) * float(HUNT_CELL) + vec2(camps[place + 1], camps[place + 2]) / (float(camps[place]) * HUNT_UNIT) - pos;
		const float	dist = length(way);

		if (dist >= closest || dist < 0.001)
			continue;
		closest = dist;
		dir = way / dist;
	}
}

/* As in Systems.cpp: never toward more poison, but along its side */
void	avoid_poison(uint id, vec2 pos, inout vec2 dir)
{
	const ivec2	corner = poison_felt_corner;
	const vec2	less = vec2(poison_at(pos + vec2(-1, 0), corner) - poison_at(pos + vec2(1, 0), corner),
		poison_at(pos + vec2(0, -1), corner) - poison_at(pos + vec2(0, 1), corner));
	const float	slope = length(less);

	if (slope < POISON_FELT)
		return;
	const vec2	outside = less / slope;
	const float	toward = -dot(dir, outside);

	if (toward <= 0.0)
		return;
	vec2		side = dir + outside * toward;

	if (length(side) < 0.2)
		side = vec2(-outside.y, outside.x) * ((id & 1u) != 0u ? 1.0 : -1.0);
	dir = normalize(normalize(side) + outside * 0.5);
}

void	walk(inout Chase c, uint id, vec2 pos, inout vec2 v)
{
	const vec2	to_player = player - pos;
	const float	dist = length(to_player);
	const bool	blocked = c.hit != 0u;
	vec2		dir = choose_direction(c, id, pos, v, dist > 0.001 ? to_player / dist : vec2(0));

	if (hunt_range > 0.0 && !blocked)		// against a wall it follows the way to the player, that goes around
		hunt(id, pos, dist, dir);
	if (wary > 0 && !blocked && int(id * 47u % 100u) < wary)
		avoid_poison(id, pos, dir);

	const float	speed = c.speed * (leap_tick(id) > 0u ? LEAP_SPEED : 1.0);
	v += (dir * speed - v) * min(1.0, 6.0 * DT);
	if (dist > 0.001)			// in C atan2(0, 0) is 0, here it is anything
		anim[id].y = dir == vec2(0) ? 0.0 : atan(dir.x, dir.y);
}

void main()
{
	const uint id = gl_GlobalInvocationID.x;

	if (id >= count || health[id].hp == NOBODY)
		return;
	vec2	pos = position[id];
	vec2	v = velocity[id];
	Chase	c = chase[id];
	const bool	flies = leap_tick(id) > 0u;
	const uint	others = c.hit & ~(flies ? HIT_MASK | FIGHTS : HIT_MASK);		// its attack and its fire. No push says that it does not fight any more
	c.hit &= HIT_MASK;
	if (squeeze_end != 0)
		c.squeeze = 0.0;

	if ((tiles_under_box(pos, wall_radius(c.radius)) & SOLID) != 0u)
	{
		pos = nearest_hole(pos, wall_radius(c.radius));
		pose_last[id].pos = pos;				// a jump, not a move
	}

	const bool climbs = c.stuck_time < 0.0;

	if (climbs || staggers(health[id].hurt_time))			// only the others can move it
	{
		if (climbs)
			c.stuck_time = min(0.0, c.stuck_time + DT);
		v -= v * min(1.0, 6.0 * DT);
	}
	else
		walk(c, id, pos, v);

	const bvec2 hit = move_box(pos, v * DT, wall_radius(c.radius));
	c.hit = others | uint(hit.x) | uint(hit.y) << 1;
	position[id] = pos;
	velocity[id] = mix(v, vec2(0), hit);
	chase[id] = c;
}
