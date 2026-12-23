/* The bursts of the last tick were seen by everybody */
layout (local_size_x = 256) in;

void main()
{
	if (gl_GlobalInvocationID.x <= BURST_SIDE * BURST_SIDE)
		bursts[gl_GlobalInvocationID.x] = 0u;
}
