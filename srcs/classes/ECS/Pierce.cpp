#include <classes/ECS/Pierce.hpp>

#include <algorithm>
#include <climits>
#include <cmath>

#define POWER_MIN	1.5		// at 1 the chance would stay the same, and a bullet could go on for long

/*
The part of the bullets that goes through n enemies or more is exp(-(n / size)^power).
It is 1 for n = 0 and goes down to 0. Two numbers to find, for two things we know:
	- the part that goes through less than from
	- the part that goes through more than to
*/

/*
A wide range with a small percentage, like {1, 20, 30}: with equal parts on both sides, the chance would get bigger
at each enemy. The power is kept at its minimum, and more bullets stop before the range.
*/
static double	size_for_wide_range(double from, double end, double part)
{
	/* with scale = 1 / size^power, the part of the range is exp(-scale * a) - exp(-scale * b) */
	const double	a = std::pow(from, POWER_MIN), b = std::pow(end, POWER_MIN);
	double			low = std::log(b / a) / (b - a);		// here the part is the biggest
	double			high = 100 / a;							// and here it is 0

	for (int i = 0; i < 60; i++)
	{
		const double middle = (low + high) / 2;

		if (std::exp(-middle * a) - std::exp(-middle * b) > part)
			low = middle;
		else
			high = middle;
	}
	return std::pow(low, -1 / POWER_MIN);
}

t_pierce_odds	pierce_odds(const t_pierce *pierce)
{
	const int		from = (int)std::lround(std::max(0.0f, std::min(pierce->from, pierce->to)));
	const int		to = (int)std::lround(std::max(0.0f, std::max(pierce->from, pierce->to)));
	const double	end = to + 1;
	const double	part = std::min(std::max(pierce->percent / 100.0, 0.01), 0.9999);
	const double	outside = (1 - part) / 2;		// on each side of the range
	double			power = POWER_MIN, size;

	if (from == 0)			// nothing is before the range
		size = end / std::pow(-std::log(1 - part), 1 / power);
	else
	{
		const double	before = -std::log(1 - outside), after = -std::log(outside);

		power = std::log(after / before) / std::log(end / from);
		size = from / std::pow(before, 1 / power);
		if (power < POWER_MIN)
		{
			power = POWER_MIN;
			size = size_for_wide_range(from, end, part);
		}
	}
	const bool all = pierce->percent >= 100;
	return {(float)size, (float)power, all ? from : 0, all ? to : INT_MAX};
}

float	pierce_chance(const t_pierce_odds *odds, int hit)
{
	if (hit <= odds->sure)
		return 1;
	if (hit > odds->last)
		return 0;
	/*
	The bullets that go through this one, among the ones that arrived here:
	exp(-(hit / size)^power) / exp(-((hit - 1) / size)^power), written so that big numbers are not a problem
	*/
	const double less = std::pow((hit - 1.0) / hit, (double)odds->power);
	return std::exp(-std::pow((double)hit / odds->size, (double)odds->power) * (1 - less));
}
