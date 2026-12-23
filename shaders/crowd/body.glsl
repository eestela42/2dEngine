/* For each dead walker, alone. See Dead in common.glsl */
layout (local_size_x = 128) in;

layout (std430, binding = 5) writeonly buffer Poses { Pose pose[]; };

#define GRAVITY			14.0
#define SLIDE			8.0			// part of its speed that the ground takes, per second
#define FALL_TICKS		9.0			// from standing to lying
#define SINK_TICKS		20.0
#define SINK_DEPTH		0.6			// at a scale of 1
#define DEAD_RADIUS		0.25		// against the walls
#define HIGHEST			3.0

void	throw_away(inout Dead me)
{
	for (int b = 0; b < blast_count; b++)
	{
		vec2		way;
		const float	power = blast_power(blasts[b], me.pos, way);

		if (power <= 0.0)
			continue;
		me.v += way * blasts[b].push * (0.2 + 0.5 * power);
		me.up += blasts[b].push * 0.4 * power;
	}
}

void	fly(inout Dead me)
{
	if (me.height == 0.0 && me.up <= 0.0 && dot(me.v, me.v) < 0.01)
		return;
	const bvec2 hit = move_box(me.pos, me.v * DT, DEAD_RADIUS);

	me.v = mix(me.v, vec2(0), hit);
	me.height = min(me.height + me.up * DT, HIGHEST);
	me.up -= GRAVITY * DT;
	if (me.height > 0.0)
		return;
	me.height = me.up = 0.0;
	me.v *= 1.0 - SLIDE * DT;
}

void main()
{
	const uint i = gl_GlobalInvocationID.x;

	if (i >= max_bodies)
		return;
	Dead me = dead[i];
	const float left = float(body_ticks - me.age);
	if (me.age == 0 || left < 0.0)
	{
		if (me.age != 0)
			dead[i].age = 0;
		pose[first_body + i] = Pose(vec2(0), 0u, 0u);
		return;
	}
	if (me.age > 1)				// a bomb of this tick is already in the speed of who it kills
		throw_away(me);
	fly(me);
	const float	fallen = min(1.0, float(me.age) / FALL_TICKS);
	const float	sunk = SINK_DEPTH * me.scale * max(0.0, 1.0 - left / SINK_TICKS);

	pose[first_body + i] = body_pose(me.pos, me.angles, me.swing, me.scale, me.height - sunk, me.way * fallen * fallen);
	me.age++;
	dead[i] = me;
}
