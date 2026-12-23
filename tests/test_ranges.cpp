/* The parts of a buffer that are taken and given back: the meshes of the chunks */
#include "framework/test.hpp"

#include <classes/Ranges.hpp>
#include <vector>

TEST(ranges_the_first_hole_that_is_big_enough)
{
	t_ranges ranges = {};

	CHECK(ranges_take(&ranges, 1) == -1);
	ranges_grow(&ranges, 100);
	CHECK(ranges_take(&ranges, 10) == 0);
	CHECK(ranges_take(&ranges, 20) == 10);
	CHECK(ranges_take(&ranges, 10) == 30);
	ranges_give(&ranges, 10, 20);
	CHECK(ranges_take(&ranges, 21) == 40);
	CHECK(ranges_take(&ranges, 20) == 10);
	CHECK(ranges_take(&ranges, 40) == -1);
	CHECK(ranges_take(&ranges, 39) == 61);
	CHECK(ranges.holes.empty());
}

TEST(ranges_holes_that_touch_become_one)
{
	t_ranges ranges = {};

	ranges_grow(&ranges, 30);
	for (int i = 0; i < 3; i++)
		ranges_take(&ranges, 10);
	ranges_give(&ranges, 0, 10);
	ranges_give(&ranges, 20, 10);
	CHECK(ranges.holes.size() == 2);
	ranges_give(&ranges, 10, 10);
	CHECK(ranges.holes.size() == 1);
	/* what is new touches the last hole */
	ranges_grow(&ranges, 50);
	CHECK(ranges_take(&ranges, 50) == 0);
}

/* Each place has one owner at most, and at the end everything is free again */
TEST(ranges_nobody_shares_a_place)
{
	struct s_part { int first, count; };
	t_ranges				ranges = {};
	std::vector<int>		owner(4000, 0);
	std::vector<s_part>		parts;
	unsigned int			random = 42;

	ranges_grow(&ranges, 4000);
	for (int i = 1; i <= 20000; i++)
	{
		random = random * 1103515245u + 12345u;
		const int dice = (random >> 16) & 0x7fff;
		if (dice % 2 && !parts.empty())
		{
			const s_part part = parts[dice % parts.size()];
			parts[dice % parts.size()] = parts.back();
			parts.pop_back();
			for (int place = part.first; place < part.first + part.count; place++)
				owner[place] = 0;
			ranges_give(&ranges, part.first, part.count);
			continue;
		}
		const s_part part = {ranges_take(&ranges, 1 + dice % 97), 1 + dice % 97};
		if (part.first < 0)
			continue;
		CHECK(part.first + part.count <= 4000);
		for (int place = part.first; place < part.first + part.count; place++)
		{
			CHECK(owner[place] == 0);
			owner[place] = i;
		}
		parts.push_back(part);
	}
	for (const s_part &part : parts)
		ranges_give(&ranges, part.first, part.count);
	CHECK(ranges.holes.size() == 1 && ranges.holes[0] == 4000);
}
