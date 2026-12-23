/*
One pass of sys_push. The CPU moves one pair after another, each one sees the pairs before it (Gauss-Seidel).
Here everybody looks at where the others were at the end of the last pass, and moves at the same time (Jacobi).
So a push in the middle of a crowd is too strong if the pushes are only added: see relax and average.

The pushes are added as integers: a sum of floats depends on the order, and the order in a cell is never the same.
*/
/* SPREAD_FIRE: the first pass of a tick, it already looks at who touches who */
layout (local_size_x = 128) in;

#define UNIT			1048576.0

layout (std430, binding = 9) readonly buffer Cells { uint cells[]; };
layout (std430, binding = 10) readonly buffer Bodies { Body bodies[]; };
layout (std430, binding = 11) writeonly buffer BodiesOut { Body bodies_out[]; };
layout (std430, binding = 12) buffer BodyVelocities { vec2 body_velocity[]; };

vec2	away_from_player(inout vec2 pos, Body me)
{
	const vec2	diff = pos - player;
	const float	dist = length(diff);
	const float	room = PLAYER_RADIUS + body_room(me);

	if (dist >= room)
		return vec2(0);
	const vec2 dir = dist < 0.0001 ? vec2(cos(body_id(me) * 2.4), sin(body_id(me) * 2.4)) : diff / dist;
	move_box(pos, dir * (room - dist), wall_radius(me.radius));
	return dir;
}

void main()
{
	const uint i = gl_GlobalInvocationID.x;

	if (i >= cells[cells_side * cells_side])	// after the last one: everybody who is alive
		return;
	const Body	me = bodies[i];
	const float	my_room = body_room(me);
	const ivec2	cell = ivec2(floor(me.pos)) - land_corner;
	vec2		v = body_velocity[i];
	ivec2		push = ivec2(0);
	vec2		stop_low = vec2(0), stop_high = vec2(0);
	int			touched = 0;
	uint		who = me.who;
#ifdef SPREAD_FIRE
	const bool	can_burn = (who & BURNS) == 0u && random(body_id(me), 9u, 0.0, 1.0) < burn_chance;
#endif

	for (int x = max(cell.x - reach, 0); x <= min(cell.x + reach, cells_side - 1); x++)
	{
		/* the cells of a line are one after the other in memory */
		const uint first = cells[x * cells_side + max(cell.y - reach, 0)];
		const uint last = cells[x * cells_side + min(cell.y + reach, cells_side - 1) + 1];
		for (uint j = first; j < last; j++)
		{
			const Body	other = bodies[j];
			const vec2	diff = me.pos - other.pos;
			const float	room = my_room + body_room(other);
			const float	dist2 = dot(diff, diff);

			if (dist2 >= room * room || j == i)
				continue;
#ifdef SPREAD_FIRE
			if (can_burn && (other.who & BURNS) != 0u)
				who |= CATCHES_FIRE;
#endif
			const float	dist = sqrt(dist2);
			const float	seed = float(body_id(me) + body_id(other)) * 2.4;
			/* same place: any direction, but the opposite of the one of the other */
			const vec2	dir = dist < 0.0001 ? vec2(cos(seed), sin(seed)) * (body_id(me) > body_id(other) ? 1.0 : -1.0) : diff / dist;
			/* the weight of a body is its surface, even when it squeezes: the big ones make their way through the small ones */
			const float	mine = me.radius, its = other.radius;
			push += ivec2(round(dir * (its * its / (mine * mine + its * its) * (room - dist) * UNIT)));
			touched++;
			/* stop walking toward what we touch. The most each neighbour asks on each axis, or it would go back */
			const vec2	stop = dir * max(0.0, -dot(v, dir));
			stop_low = min(stop_low, stop);
			stop_high = max(stop_high, stop);
		}
	}

	vec2 pos = me.pos;
	if (touched > 0)
	{
		move_box(pos, vec2(push) / UNIT * relax * mix(1.0, 1.0 / float(touched), average), wall_radius(me.radius));
		v += stop_low + stop_high;
	}
	const vec2 dir = away_from_player(pos, me);
	v += dir * max(0.0, -dot(v, dir));
	bodies_out[i] = Body(pos, me.radius, who);
	body_velocity[i] = v;
}
