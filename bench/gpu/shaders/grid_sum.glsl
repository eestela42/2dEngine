/*
The grid, 2/3: each cell becomes the sum of the cells up to it, so the place where it ends in the sorted array.
A block is 2048 cells, one work group. Three passes:
	SUM_BLOCKS	the sum of each block
	SUM_TOP		the same sums, each one with all the blocks before it
	SUM_CELLS	the cells of each block, starting from the sum of the block before
*/
#define GROUP	256
#define EACH	8			// cells of one invocation

layout (local_size_x = GROUP) in;

layout (std430, binding = 9) buffer Cells { uint cells[]; };
layout (std430, binding = 10) buffer Blocks { uint blocks[]; };

#ifdef SUM_TOP
# define DATA	blocks
#else
# define DATA	cells
#endif

shared uint sums[GROUP];

void main()
{
	const uint	me = gl_LocalInvocationID.x;
	const uint	first = gl_GlobalInvocationID.x * EACH;
	uint		sum = 0u;

	for (uint i = first; i < first + EACH; i++)
		sum += DATA[i];
	sums[me] = sum;
	/* sums[i] becomes the sum of 0..i, in 8 steps: each one doubles how far it looks */
	for (uint bit = 1u; bit < GROUP; bit <<= 1)
	{
		barrier();
		if ((me & bit) != 0u)
			sums[me] += sums[(me & ~(2u * bit - 1u)) + bit - 1u];
	}
	barrier();

#ifdef SUM_BLOCKS
	if (me == GROUP - 1)
		blocks[gl_WorkGroupID.x] = sums[me];
#else
	uint total = me > 0u ? sums[me - 1u] : 0u;
# ifdef SUM_CELLS
	if (gl_WorkGroupID.x > 0u)
		total += blocks[gl_WorkGroupID.x - 1u];
# endif
	for (uint i = first; i < first + EACH; i++)
	{
		total += DATA[i];
		DATA[i] = total;
	}
#endif
}
