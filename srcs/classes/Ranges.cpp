#include <classes/Ranges.hpp>

#include <iterator>

/* The first hole that is big enough: the end of the buffer stays free as long as possible */
int		ranges_take(t_ranges *ranges, int count)
{
	if (count <= 0)
		return 0;
	for (auto hole = ranges->holes.begin(); hole != ranges->holes.end(); ++hole)
	{
		const int first = hole->first, left = hole->second - count;

		if (left < 0)
			continue;
		ranges->holes.erase(hole);
		if (left > 0)
			ranges->holes[first + count] = left;
		return first;
	}
	return -1;
}

/* The holes that touch become one */
void	ranges_give(t_ranges *ranges, int first, int count)
{
	if (count <= 0)
		return;
	auto next = ranges->holes.lower_bound(first);

	if (next != ranges->holes.end() && next->first == first + count)
	{
		count += next->second;
		next = ranges->holes.erase(next);
	}
	if (next != ranges->holes.begin())
	{
		const auto before = std::prev(next);

		if (before->first + before->second == first)
		{
			before->second += count;
			return;
		}
	}
	ranges->holes[first] = count;
}

void	ranges_grow(t_ranges *ranges, int room)
{
	if (room <= ranges->room)
		return;
	ranges_give(ranges, ranges->room, room - ranges->room);
	ranges->room = room;
}
