/*
sys_spit. FLY: the spits in the air. Without it: the walkers that spit in this tick.
A new one takes the place after the last one, whoever comes first: nothing depends on this order, only the sum of the hits
goes back to the CPU.
*/
layout (local_size_x = 128) in;

#define SPIT_SPEED		12.0
#define SPIT_RADIUS		0.15
#define SPIT_CLOSE		2.0
#define PUDDLE_RADIUS	0.5
#define PUDDLE_SCALE	4.0
#define PUDDLE_FLASH	0.1
#define TICK_RATE		20.0

struct Spit
{
	vec2	pos;
	vec2	dir;
	float	left;					// blocks. 0: it stopped, and is drawn once there. Under 0: a puddle, minus its ticks
	float	way;					// all of it. 0: a free place
};

layout (std430, binding = 0) readonly buffer Positions { vec2 position[]; };
layout (std430, binding = 3) readonly buffer Chases { Chase chase[]; };
layout (std430, binding = 4) readonly buffer Healths { Health health[]; };
layout (std430, binding = 5) writeonly buffer Poses { Pose pose[]; };
layout (std430, binding = 6) writeonly buffer PosesLast { Pose pose_last[]; };
layout (std430, binding = 12) buffer Spits
{
	uint	next;
	uint	unused_spit;
	Spit	spits[];
};

/* It goes up, then falls on the ground, and stays there */
Pose	spit_pose(Spit spit)
{
	if (spit.left < 0.0)
		return Pose(spit.pos, packSnorm2x16(vec2(atan(spit.dir.x, spit.dir.y) / PI, 0.0)),
			packUnorm4x8(vec4(1.0, PUDDLE_FLASH, PUDDLE_SCALE / 4.0 * min(1.0, -spit.left / TICK_RATE), 0.0)));
	const float	done = 1.0 - spit.left / spit.way;
	const float	height = 1.3 * (1.0 - done) + 4.0 * done * (1.0 - done) * min(1.5, spit.way * 0.08);

	return Pose(spit.pos, packSnorm2x16(vec2(atan(spit.dir.x, spit.dir.y) / PI, 0.0)),
		packUnorm4x8(vec4(0.0, 0.5, 0.25, height / 4.0)));
}

#ifdef FLY
void main()
{
	const uint i = gl_GlobalInvocationID.x;
	Spit spit = spits[i];

	if (spit.left < 0.0)
	{
		if (distance(spit.pos, player) < PLAYER_RADIUS + PUDDLE_RADIUS
			&& atomicExchange(puddle_last, uint(tick) + 1u) != uint(tick) + 1u)
			atomicAdd(puddle_hits, 1u);
		spit.left += 1.0;
		if (spit.left < 0.0)
		{
			spits[i].left = spit.left;
			pose[first_spit + i] = spit_pose(spit);
			return;
		}
	}
	if (spit.way == 0.0 || spit.left <= 0.0)
	{
		spits[i].way = 0.0;
		spits[i].left = 0.0;			// or a puddle that is gone would still hurt
		pose[first_spit + i] = Pose(vec2(0), 0u, 0u);
		return;
	}
	const float	way = min(SPIT_SPEED * DT, spit.left);
	const float	end = tiles_ray(spit.pos, spit.dir, way);
	const float	closest = clamp(dot(player - spit.pos, spit.dir), 0.0, end);
	const bool	hit = distance(spit.pos + spit.dir * closest, player) < PLAYER_RADIUS + SPIT_RADIUS;

	if (hit)
		atomicAdd(spit_hits, 1u);
	spit.left = hit || end < way ? 0.0 : spit.left - way;
	if (!hit && spit.left <= 0.0)
		spit.left = -float(puddle_ticks);
	spit.pos += spit.dir * (hit ? closest : end);
	spits[i] = spit;
	pose[first_spit + i] = spit_pose(spit);
}
#else
void main()
{
	const uint id = gl_GlobalInvocationID.x;

	/* the cheapest first: nearly nobody is close enough */
	if (id >= count || int(id * 37u % 100u) >= spitters || (uint(ecs_tick) + id + id / 100u) % uint(spit_period) != 0u)
		return;
	const vec2	to_player = player - position[id];
	const float	dist = length(to_player);

	if (dist < SPIT_CLOSE || dist > spit_range || health[id].hp == NOBODY || chase[id].stuck_time < 0.0 || staggers(health[id].hurt_time)
		|| tiles_ray(position[id], to_player / dist, dist) < dist)
		return;
	const Spit	spit = Spit(position[id], to_player / dist, dist, dist);
	const uint	i = atomicAdd(next, 1u) % uint(max_spits);
	spits[i] = spit;
	pose[first_spit + i] = pose_last[first_spit + i] = spit_pose(spit);
}
#endif
