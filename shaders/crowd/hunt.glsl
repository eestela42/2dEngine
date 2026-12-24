/* Before the walk: where each camp is. The CPU does it in sys_camps */
layout (local_size_x = 128) in;

layout (std430, binding = 0) readonly buffer Positions { vec2 position[]; };
layout (std430, binding = 4) readonly buffer Healths { Health health[]; };
layout (std430, binding = 9) buffer Camps { int camps[]; };

void main()
{
	const uint id = gl_GlobalInvocationID.x;

	if (id >= count || health[id].hp == NOBODY)
		return;
	const ivec2	cell = ivec2(floor(position[id] / float(HUNT_CELL)));
	const ivec2	inside = ivec2((position[id] - vec2(cell * HUNT_CELL)) * HUNT_UNIT);
	const int	place = hunt_place(cell, camp_of(id));

	if (place < 0)
		return;
	atomicAdd(camps[place], 1);
	atomicAdd(camps[place + 1], inside.x);
	atomicAdd(camps[place + 2], inside.y);
}
