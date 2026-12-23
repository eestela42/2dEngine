/* From the sorted array back to the slots of the walkers. The bombs of the tick are here too: it is one look at each walker.
NO_BLAST: only to sort again between two pushes */
layout (local_size_x = 128) in;

layout (std430, binding = 0) buffer Positions { vec2 position[]; };
layout (std430, binding = 1) writeonly buffer Velocities { vec2 velocity[]; };
layout (std430, binding = 3) buffer Chases { Chase chase[]; };
layout (std430, binding = 4) buffer Healths { Health health[]; };
layout (std430, binding = 9) readonly buffer Cells { uint cells[]; };
layout (std430, binding = 10) readonly buffer Bodies { Body bodies[]; };
layout (std430, binding = 12) readonly buffer BodyVelocities { vec2 body_velocity[]; };

#define ARM_END_POWER	0.3

float	arm_power(Blast blast, float along, float across)
{
	if (blast.reach <= 0.0 || abs(along) > blast.reach || abs(across) > blast.half_width)
		return 0.0;
	return mix(1.0, ARM_END_POWER, abs(along) / blast.reach);
}

/* As in Blast.cpp */
float	blast_power(Blast blast, vec2 at, out vec2 way)
{
	const vec2	from_bomb = at - blast.pos, from_middle = at - floor(blast.pos) - 0.5;
	const float	dist = length(from_bomb);
	const float	disc = max(0.0, 1.0 - dist / blast.radius);
	const float	on_x = arm_power(blast, from_middle.x, from_middle.y);
	const float	on_y = arm_power(blast, from_middle.y, from_middle.x);

	way = dist > 0.001 ? from_bomb / dist : vec2(0);
	if (disc == 0.0 && on_x > on_y)
		way = vec2(sign(from_middle.x), 0);
	else if (disc == 0.0 && on_y > 0.0)
		way = vec2(0, sign(from_middle.y));
	return max(disc, max(on_x, on_y));
}

void main()
{
	const uint i = gl_GlobalInvocationID.x;

	if (i >= cells[cells_side * cells_side])
		return;
	const Body	me = bodies[i];
	const uint	id = body_id(me);
	vec2		v = body_velocity[i];
	bool		catches_fire = (me.who & CATCHES_FIRE) != 0u;

#ifndef NO_BLAST
	for (int b = 0; b < blast_count; b++)
	{
		const Blast	blast = blasts[b];
		vec2		way;
		const float	power = blast_power(blast, me.pos, way);
		if (power <= 0.0)
			continue;
		v += way * (blast.push * (0.33 + power));
		health[id].hp = max(health[id].hp, -int(HP_MOST)) - hp_units(blast.damage * power * HP_UNIT);
		health[id].hurt_time = 0.3;
		catches_fire = catches_fire || burn_ticks > 0;
		health[id].fall = packHalf2x16(vec2(blast.push * (0.2 + 0.4 * power), 0.0));
	}
#endif
	if (catches_fire)
		chase[id].hit = (chase[id].hit & ~BURN_MASK) | uint(burn_ticks) << BURN_BITS;
#ifdef USE_EVENTS
	/* the bullets look for it where it was sorted. A pile takes some of them far */
	const vec2	pushed = abs(me.pos - position[id]);
	const float	far = max(pushed.x, pushed.y);
	if (far > DRIFT)
		atomicMax(drift, uint(ceil(far * DRIFT_UNIT)));
#endif
	position[id] = me.pos;
	velocity[id] = v;
}
