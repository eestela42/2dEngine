#ifndef RANGES_HPP
#define RANGES_HPP

#include <map>

/*
Who has which part of a big buffer. It only counts: the buffer is somewhere else (ChunkMeshes.cpp).

	first = ranges_take(&ranges, 300);		300 places in a row, -1 when there is no hole that big
	ranges_grow(&ranges, room);				then the buffer has to be bigger
	ranges_give(&ranges, first, 300);
*/
typedef struct s_ranges
{
	std::map<int, int>	holes;		// where they start, and their size. Never two next to each other
	int					room;
}	t_ranges;

int		ranges_take(t_ranges *ranges, int count);
void	ranges_give(t_ranges *ranges, int first, int count);
void	ranges_grow(t_ranges *ranges, int room);

#endif
