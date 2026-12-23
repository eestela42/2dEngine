/*
The grid, 0/3: no walker in any cell.
Not glClearNamedBufferData: Mesa d3d12 does it on the CPU, and waits for the GPU before (3 ms for a million walkers).
*/
layout (local_size_x = 256) in;

layout (std430, binding = 9) writeonly buffer Cells { uint cells[]; };

void main()
{
	cells[gl_GlobalInvocationID.x] = 0u;
}
