/* The grid, 1/3: how many walkers in each cell */
layout (local_size_x = 128) in;

layout (std430, binding = 0) readonly buffer Positions { vec2 position[]; };
layout (std430, binding = 4) readonly buffer Healths { Health health[]; };
layout (std430, binding = 9) buffer Cells { uint cells[]; };

void main()
{
	const uint id = gl_GlobalInvocationID.x;

	if (id >= count || health[id].hp == NOBODY)
		return;
	const int cell = cell_of(position[id], id);
	if (cell >= 0)
		atomicAdd(cells[cell], 1u);
}
