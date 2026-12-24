/* From the sorted array back to the slots of the walkers. The bombs of the tick are here too: it is one look at each walker.
NO_BLAST: only to sort again between two pushes */
layout (local_size_x = 128) in;

layout (std430, binding = 0) writeonly buffer Positions { vec2 position[]; };
layout (std430, binding = 1) writeonly buffer Velocities { vec2 velocity[]; };
layout (std430, binding = 3) buffer Chases { Chase chase[]; };
layout (std430, binding = 4) buffer Healths { Health health[]; };
layout (std430, binding = 9) readonly buffer Cells { uint cells[]; };
layout (std430, binding = 10) readonly buffer Bodies { Body bodies[]; };
layout (std430, binding = 12) readonly buffer BodyVelocities { vec2 body_velocity[]; };

#ifdef USE_BURSTS
#define PUSH_UNIT	1024.0

/* The same as hurt_by_bursts in Systems.cpp */
void	hurt_by_bursts(uint id, vec2 pos, inout vec2 v)
{
	const ivec2	low = ivec2(floor((pos - BURST_RADIUS) / BURST_CELL)), high = ivec2(floor((pos + BURST_RADIUS) / BURST_CELL));
	ivec2		push = ivec2(0);
	int			hp = max(health[id].hp, -int(HP_MOST));
	float		most = 0.0;

	for (int x = low.x; x <= high.x; x++)
	for (int y = low.y; y <= high.y; y++)
		for (uint burst = bursts[burst_cell(ivec2(x, y))]; burst != 0u;)
		{
			const uint	place = burst_place(burst);
			const vec2	way = pos - vec2(uintBitsToFloat(bursts[place]), uintBitsToFloat(bursts[place + 1u]));
			const float	dist = length(way), power = burst_power(dist);

			burst = bursts[place + 2u];
			if (power <= 0.0)
				continue;
			if (dist > 0.001)
				push += ivec2(round(way / dist * (BURST_PUSH * (0.33 + power) * PUSH_UNIT)));
			hp = max(hp - hp_units(burst_damage * power * HP_UNIT), -int(HP_MOST));
			most = max(most, power);
		}
	if (most <= 0.0)
		return;
	v += vec2(push) / PUSH_UNIT;
	if (length(v) > BURST_FASTEST)
		v *= BURST_FASTEST / length(v);
	health[id].hp = hp;
	health[id].hurt_time = hurt_for(0.3);
	health[id].fall = packHalf2x16(vec2(BURST_PUSH * (0.2 + 0.4 * most), 0.0));
}
#endif

void main()
{
	const uint i = gl_GlobalInvocationID.x;

	if (i >= cells[cells_side * cells_side + 1])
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
		health[id].hurt_time = hurt_for(0.3);
		catches_fire = catches_fire || burn_ticks > 0;
		health[id].fall = packHalf2x16(vec2(blast.push * (0.2 + 0.4 * power), 0.0));
	}
	if (bursts_on != 0 && bursts[0] != 0u)
		hurt_by_bursts(id, me.pos, v);
#endif
	if (catches_fire)
		chase[id].hit = (chase[id].hit & ~BURN_MASK) | uint(burn_ticks) << BURN_BITS;
	position[id] = me.pos;
	velocity[id] = v;
}
