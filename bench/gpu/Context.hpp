#ifndef GPU_CONTEXT_HPP
#define GPU_CONTEXT_HPP

#include <glad/glad.h>

/*
OpenGL 4.6 without a window: EGL gives a context that has no surface at all.
There is nothing to draw on, but compute shaders do not need it.

gpu: a part of the name of the card ("NVIDIA", "AMD"), NULL for the choice of Mesa.
*/
bool		context_open(const char *gpu);
void		context_close();
/* GL_RENDERER: the card that really runs the shaders. Always check it, Mesa does not say when it takes another one */
const char	*context_gpu();

#endif
