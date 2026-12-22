#include <classes/Game/Headless.hpp>
#include <cstdlib>
#include <cstring>

#ifdef HEADLESS

/* ./ft_miencraft_headless [seconds] : no window and no graphics API at all.
   0 seconds runs until Ctrl+C. */
int main(int ac, char **av) {

	return headless_run(ac > 1 ? atof(av[1]) : 10);
}

#else

#include <classes/Game/Game.hpp>
#include <classes/Profiler.hpp>

/* ./ft_miencraft --headless [seconds] : same run, without a window, from the graphics build */
int main(int ac, char **av) {

	if (ac > 1 && strcmp(av[1], "--headless") == 0)
		return headless_run(ac > 2 ? atof(av[2]) : 10);

	Game game;

	game.StartLoop();

	if (PROFILER_ON)
		Profiler::LogData();

	return 0;
}

#endif
