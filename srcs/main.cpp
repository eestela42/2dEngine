#include <classes/Game/Headless.hpp>
#include <classes/Params.hpp>
#include <cstdlib>
#include <iostream>
#include <string>
#include <vector>

/*
Both programs take:
	--params <file>   starting conditions (else params.conf when it exists, else the defaults)
	--dump-params     print every parameter with its value, then stop
*/

/* [seconds] overrides headless.seconds */
static bool	read_seconds(const std::vector<std::string> &rest, Params &params)
{
	if (rest.empty())
		return true;
	std::string error;
	if (rest.size() > 1 || !params.set("headless.seconds", rest[0], error))
	{
		std::cerr << "usage: [seconds] [--params <file>] [--dump-params]" << std::endl;
		return false;
	}
	return true;
}

#ifdef HEADLESS

/* ./ft_miencraft_headless [seconds] : no window and no graphics API at all. 0 seconds runs until Ctrl+C */
int main(int ac, char **av) {

	Params						params;
	std::vector<std::string>	rest;
	int							exit_code;

	if (!Params::fromCommandLine(ac, av, params, rest, exit_code))
		return exit_code;
	if (!read_seconds(rest, params))
		return 2;
	return headless_run(params);
}

#else

#include <classes/Game/Game.hpp>
#include <classes/Profiler.hpp>

/* ./ft_miencraft --headless [seconds] : same run, without a window, from the graphics build */
int main(int ac, char **av) {

	Params						params;
	std::vector<std::string>	rest;
	int							exit_code;

	if (!Params::fromCommandLine(ac, av, params, rest, exit_code))
		return exit_code;
	if (!rest.empty() && rest[0] == "--headless")
	{
		rest.erase(rest.begin());
		if (!read_seconds(rest, params))
			return 2;
		return headless_run(params);
	}
	if (!rest.empty())
	{
		std::cerr << "usage: ./ft_miencraft [--headless [seconds]] [--params <file>] [--dump-params]" << std::endl;
		return 2;
	}

	Game game(params);

	game.StartLoop();

	if (PROFILER_ON)
		Profiler::LogData();

	return 0;
}

#endif
