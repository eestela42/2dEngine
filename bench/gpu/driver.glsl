/* For Driver.cpp: something to wait for (WORK), or a sum that must be right (SHARED), or the same sum without sharing */
#define GROUP	256

layout (local_size_x = GROUP) in;

layout (std430, binding = 0) buffer Output { uint result[]; };

shared uint sums[GROUP];

void	wait_for_all()
{
#ifdef MORE_BARRIER
	memoryBarrierShared();
#endif
	barrier();
}

void main()
{
	const uint	me = gl_LocalInvocationID.x;
	uint		sum = 0u;

#if defined(WORK)
	sum = me;
	for (uint i = 0u; i < WORK; i++)
		sum = sum * 1664525u + i;
#elif defined(SHARED)
	/* sums[i] becomes the sum of 0..i, in 8 steps. No invocation reads what another one writes in the same step */
	sums[me] = 1u;
	for (uint bit = 1u; bit < GROUP; bit <<= 1)
	{
		wait_for_all();
		if ((me & bit) != 0u)
			sums[me] += sums[(me & ~(2u * bit - 1u)) + bit - 1u];
	}
	wait_for_all();
	sum = sums[me] - (me + 1u);
#else
	for (uint i = 0u; i <= me; i++)
		sum++;
	sum -= me + 1u;
#endif
	result[gl_GlobalInvocationID.x] = sum;
}
