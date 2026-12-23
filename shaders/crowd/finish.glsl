/* For each walker, alone: sys_rotate, sys_health, sys_animate, and its pose for the display */
layout (local_size_x = 128) in;

#define TURN_SPEED	8.0
#define THROW_MAX	9.0

layout (std430, binding = 0) readonly buffer Positions { vec2 position[]; };
layout (std430, binding = 1) readonly buffer Velocities { vec2 velocity[]; };
layout (std430, binding = 2) buffer Anims { vec4 anim[]; };			// yaw, target, phase, swing
layout (std430, binding = 3) buffer Chases { Chase chase[]; };
layout (std430, binding = 4) buffer Healths { Health health[]; };
layout (std430, binding = 5) writeonly buffer Poses { Pose pose[]; };
layout (std430, binding = 15) writeonly buffer FreeSlots { uint free_slots[]; };	// a queue: spawn.glsl takes them

/* sys_attack. Returns how high the arms are */
float	attack_player(uint id)
{
	const uint	state = chase[id].hit;
	const float	radius = chase[id].radius;
	int			attack = int((state & ATTACK_MASK) >> ATTACK_BITS);
	const bool	near = attacks != 0 && distance(position[id], player) < PLAYER_RADIUS + radius + ATTACK_REACH;

	if (attacks == 0 || (attack == 0 && !near))
		return 0.0;
	attack = (attack + 1) % ATTACK_END;
	chase[id].hit = (state & ~ATTACK_MASK) | uint(attack) << ATTACK_BITS;
	if (attack == ATTACK_BLOW && near)
		atomicAdd(blows, uint(BLOW_UNIT * radius * radius / (WALKER_RADIUS * WALKER_RADIUS) + 0.5));
	return attack_raise(attack);
}

/* sys_fire. true when it burns */
bool	burn(uint id)
{
	const uint	state = chase[id].hit;
	const int	hp = health[id].hp;

	if ((state >> BURN_BITS) == 0u)
		return false;
	chase[id].hit = state - (1u << BURN_BITS);
	if (hp > 0 && hp <= burn_damage)
		health[id].fall = 0u;
	health[id].hp = hp - burn_damage;
	return (state >> BURN_BITS) > 1u;
}

/* As burn_light in ECS.hpp */
float	burn_light(uint id)
{
	return 0.45 + 0.2 * sin(float(tick + int(id % 64u)) * 1.9);
}

void	explode(uint id)
{
	const uint	burst = atomicAdd(bursts[0], 1u) + 1u;
	const uint	place = burst_place(burst);

	bursts[place] = floatBitsToUint(position[id].x);
	bursts[place + 1u] = floatBitsToUint(position[id].y);
	bursts[place + 2u] = atomicExchange(bursts[burst_cell(ivec2(floor(position[id] / BURST_CELL)))], burst);
	atomicAdd(burst_hits, uint(BLOW_UNIT * burst_power(distance(position[id], player)) + 0.5));
}

/* As in ECS.hpp */
float	exploder_swell(uint id)
{
	return 1.08 + 0.08 * sin(float(tick + int(id % 64u)) * 0.9);
}

void	die(uint id, vec2 v, vec4 a, float scale)
{
	free_slots[atomicAdd(free_count, 1u) % capacity] = id;
	health[id].hp = NOBODY;
	pose[id] = Pose(vec2(0), 0u, 0u);
	if (explodes(id))
		explode(id);
	const uint n = atomicAdd(death_count, 1u);
	const vec2 fall = unpackHalf2x16(health[id].fall);		// up, hit

	if (length(v) > THROW_MAX)
		v *= THROW_MAX / length(v);
	/* one place, one body: more than that at once and two of them would mix */
	if (n - deaths_before < MAX_DEATHS)
		deaths[n % MAX_DEATHS] = Death(position[id], a.x, a.z, vec3(v.x, fall.x, v.y), a.w, fall.y, scale,
			id, attack_raise(int((chase[id].hit & ATTACK_MASK) >> ATTACK_BITS)));
}

void main()
{
	const uint id = gl_GlobalInvocationID.x;

	if (id >= count)
		return;
	if (health[id].hp == NOBODY)
	{
		pose[id] = Pose(vec2(0), 0u, 0u);	// a scale of 0: nothing to see. Both buffers of poses need it
		return;
	}
	const vec2	v = velocity[id];
	const float	speed = length(v);
	const float	scale = chase[id].radius / WALKER_RADIUS;
	vec4		a = anim[id];

	const bool	burns = burn(id);

	a.x = wrap_angle(a.x + clamp(wrap_angle(a.y - a.x), -TURN_SPEED * DT, TURN_SPEED * DT));
	if (health[id].hp <= 0)
	{
		die(id, v, a, scale);
		return;
	}
	const float hurt = health[id].hurt_time;
	if (hurt > 0.0)
		health[id].hurt_time = hurt - DT;
	/* the legs follow the real speed */
	a.w += (min(1.0, speed / 2.5) - a.w) * min(1.0, 8.0 * DT);
	a.z = wrap_angle(a.z + min(speed, 5.0) * 4.2 / scale * DT);
	anim[id] = a;
	pose[id] = make_pose(position[id], a, hurt > DT ? 1.0 : burns ? burn_light(id) : 0.0,
		explodes(id) ? scale * exploder_swell(id) : scale, attack_player(id));
}
