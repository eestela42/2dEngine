#include <classes/Game/Game.hpp>
#include <classes/Game/Headless.hpp>
#include <classes/Profiler.hpp>
#include <cstdlib>
#include <cstring>
#include <thread>

/* ./ft_miencraft --headless [seconds] : no window, no OpenGL */
int main(int ac, char **av) {

	if (ac > 1 && strcmp(av[1], "--headless") == 0)
		return headless_run(ac > 2 ? atof(av[2]) : 10);

	Game game;
	
	game.StartLoop();

	if (PROFILER_ON)
		Profiler::LogData();

	return 0;
}
