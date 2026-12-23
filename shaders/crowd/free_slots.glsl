/*
The slots of the dead of this tick go at the end of the queue of the free slots, from the smallest: the dead come in any order,
and who takes a slot must not be luck, or two runs would be different.
finish.glsl puts one bit for each. Then COUNT: how many in each block. SUM: where the ones of each block go. Then the list itself.
*/
layout (local_size_x = 16) in;

#define BLOCK_WORDS		256

layout (std430, binding = 15) writeonly buffer FreeSlots { uint free_slots[]; };

uint	word_count()
{
	return (uint(capacity) + 31u) / 32u;
}

uint	block_count()
{
	return (word_count() + BLOCK_WORDS - 1u) / BLOCK_WORDS;
}

void main()
{
	const uint block = gl_GlobalInvocationID.x;

#ifdef SUM
	if (block != 0u)
		return;
	for (uint i = 0u; i < block_count(); i++)
	{
		const uint dead = freed[word_count() + i];

		freed[word_count() + i] = free_count;
		free_count += dead;
	}
#else
	if (block >= block_count())
		return;
	const uint	last = min((block + 1u) * BLOCK_WORDS, word_count());
# ifdef COUNT
	uint		dead = 0u;

	for (uint i = block * BLOCK_WORDS; i < last; i++)
		dead += uint(bitCount(freed[i]));
	freed[word_count() + block] = dead;
# else
	uint		place = freed[word_count() + block];

	for (uint i = block * BLOCK_WORDS; i < last; i++)
	{
		uint bits = freed[i];

		if (bits == 0u)
			continue;
		freed[i] = 0u;
		for (; bits != 0u; bits &= bits - 1u)
			free_slots[place++ % capacity] = i * 32u + uint(findLSB(bits));
	}
# endif
#endif
}
