/*
The grid, 2/3: each cell becomes the sum of the cells up to it, so the place where it ends in the sorted array.
One invocation does EACH numbers in a row. Three levels: the cells, the sums of EACH cells, the sums of EACH of these.
	SUM_UP		each number of the upper level is the sum of EACH numbers of the lower one
	SUM_DOWN	each number of the lower level is the sum up to it, starting from the upper number before
	SUM_TOP		the same for the last level, that has nothing above: only one invocation

The usual way is a work group that shares its sums. Not here: with Mesa d3d12 on the AMD card, "shared" memory is
sometimes wrong, even what an invocation wrote itself (docs/gpu.md). This is slower, but right on both.
*/
layout (local_size_x = 64) in;

/* EACH: SUM_EACH in Crowd.cpp */

layout (std430, binding = 9) buffer Lower { uint lower[]; };
layout (std430, binding = 10) buffer Upper { uint upper[]; };

void main()
{
	const uint	me = gl_GlobalInvocationID.x;
	const uint	first = me * EACH;
	uint		sum = 0u;

#ifdef SUM_TOP
	if (me > 0u)
		return;
	for (uint i = 0u; i < uint(lower.length()); i++)
	{
		sum += lower[i];
		lower[i] = sum;
	}
#else
	if (first >= uint(lower.length()))		// the work group is bigger than what is left
		return;
# ifdef SUM_UP
	for (uint i = first; i < first + EACH; i++)
		sum += lower[i];
	upper[me] = sum;
# else
	if (me > 0u)
		sum = upper[me - 1u];
	for (uint i = first; i < first + EACH; i++)
	{
		sum += lower[i];
		lower[i] = sum;
	}
# endif
#endif
}
