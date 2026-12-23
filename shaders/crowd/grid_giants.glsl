/* The lists of the giants, see common.glsl. CLEAR: empty first */
#ifdef CLEAR
layout (local_size_x = 256) in;

void main()
{
	if (gl_GlobalInvocationID.x <= giants_side() * giants_side())
		giants[gl_GlobalInvocationID.x] = 0u;
}
#else
layout (local_size_x = 128) in;

layout (std430, binding = 9) readonly buffer Cells { uint cells[]; };
layout (std430, binding = 10) readonly buffer Bodies { Body bodies[]; };

void main()
{
	const uint i = gl_GlobalInvocationID.x;

	if (i >= cells[cells_side * cells_side] || bodies[i].radius <= WALL_RADIUS)
		return;
	const ivec2	cell = ivec2(floor(bodies[i].pos)) - land_corner;
	const ivec2	big = cell / GIANT_CELL;
	const uint	giant = atomicAdd(giants[0], 1u) + 1u;
	const uint	place = giant_place(giant);

	giants[place] = i;
	giants[place + 1u] = uint(cell.x * cells_side + cell.y);
	giants[place + 2u] = atomicExchange(giants[1 + big.x * giants_side() + big.y], giant);
}
#endif
