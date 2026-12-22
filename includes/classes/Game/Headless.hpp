#ifndef HEADLESS_HPP
#define HEADLESS_HPP

/*
Run the world without any graphics : no window, no OpenGL, no display needed.
The chunk thread and the ECS thread are the real ones, the player is moved by a script,
and the meshes are checked instead of being sent to the GPU.

Built alone with -DHEADLESS (make headless), the program does not link any graphics library.

What happens is written in headless/<date>_<time>/ (headless/latest points to the last run):
	summary.log		settings, then the result
	timeline.log	once per second: player, chunks, meshes, entities
	chunks.log		every mesh made by the chunk thread, every mesh removed
	events.log		what the script did: explosions, unload, seed, render distance
	entities.log	where the ECS entities are, once per second and at the end

seconds <= 0 runs until Ctrl+C.
Returns 0 when everything went well, to be used as the exit code.
*/
int	headless_run(float seconds);

#endif
