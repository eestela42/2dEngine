/*
The grid, 0/3: no walker in any cell.
Not glClearNamedBufferData: with Mesa d3d12 the CPU stays 3 ms in this call for a million walkers.
*/
layout (local_size_x = 256) in;

layout (std430, binding = 9) writeonly buffer Cells { uint cells[]; };

void main()
{
	cells[gl_GlobalInvocationID.x] = 0u;
}
