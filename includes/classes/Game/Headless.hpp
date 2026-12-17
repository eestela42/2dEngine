#ifndef HEADLESS_HPP
#define HEADLESS_HPP

/*
Run the world without any graphics : no window, no OpenGL, no display needed.
The chunk thread and the ECS thread are the real ones, the player is moved by a script,
and the meshes are checked instead of being sent to the GPU.

Returns 0 when everything went well, to be used as the exit code.
*/
int	headless_run(float seconds);

#endif
