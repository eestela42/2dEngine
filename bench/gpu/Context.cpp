#include "Context.hpp"

#include <EGL/egl.h>
#include <EGL/eglext.h>
#include <cstdio>
#include <cstdlib>

static EGLDisplay	g_display = EGL_NO_DISPLAY;
static EGLContext	g_context = EGL_NO_CONTEXT;

static bool	fail(const char *what)
{
	fprintf(stderr, "EGL: %s failed (0x%x)\n", what, eglGetError());
	return false;
}

bool	context_open(const char *gpu)
{
	const EGLint	config_wanted[] = {EGL_RENDERABLE_TYPE, EGL_OPENGL_BIT, EGL_SURFACE_TYPE, EGL_PBUFFER_BIT, EGL_NONE};
	const EGLint	context_wanted[] = {EGL_CONTEXT_MAJOR_VERSION, 4, EGL_CONTEXT_MINOR_VERSION, 6,
		EGL_CONTEXT_OPENGL_PROFILE_MASK, EGL_CONTEXT_OPENGL_CORE_PROFILE_BIT, EGL_NONE};
	EGLConfig		config;
	EGLint			count = 0;

	if (gpu)				// read by Mesa when the display starts
		setenv("MESA_D3D12_DEFAULT_ADAPTER_NAME", gpu, 1);
	g_display = eglGetPlatformDisplay(EGL_PLATFORM_SURFACELESS_MESA, EGL_DEFAULT_DISPLAY, NULL);
	if (g_display == EGL_NO_DISPLAY || !eglInitialize(g_display, NULL, NULL))
		return fail("surfaceless display");
	if (!eglBindAPI(EGL_OPENGL_API))
		return fail("OpenGL");
	if (!eglChooseConfig(g_display, config_wanted, &config, 1, &count) || count == 0)
		return fail("config");
	g_context = eglCreateContext(g_display, config, EGL_NO_CONTEXT, context_wanted);
	if (g_context == EGL_NO_CONTEXT)
		return fail("context 4.6 core");
	if (!eglMakeCurrent(g_display, EGL_NO_SURFACE, EGL_NO_SURFACE, g_context))
		return fail("no surface");
	return gladLoadGLLoader((GLADloadproc)eglGetProcAddress) != 0;
}

void	context_close()
{
	eglMakeCurrent(g_display, EGL_NO_SURFACE, EGL_NO_SURFACE, EGL_NO_CONTEXT);
	eglDestroyContext(g_display, g_context);
	eglTerminate(g_display);
}

const char	*context_gpu()
{
	return (const char *)glGetString(GL_RENDERER);
}
