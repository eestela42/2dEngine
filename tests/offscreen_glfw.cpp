/*
A fake GLFW, linked in place of the real one by "make offscreen".
The real game draws on the CPU (llvmpipe) in memory : no window, no GPU.

A script presses the keys, frames are saved in $OFFSCREEN_DIR as ppm files.
*/
#include <EGL/egl.h>
#include <EGL/eglext.h>
#include <glad/glad.h>
#include <GLFW/glfw3.h>

#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>
#include <unistd.h>

typedef struct s_key_event
{
	int		key;
	float	from;		// seconds
	float	to;
}	t_key_event;

static const t_key_event	g_script[] = {
	{GLFW_KEY_W, 1, 2},
	{GLFW_KEY_B, 10, 10.3f},
	{GLFW_KEY_B, 14, 14.3f},
	{GLFW_KEY_E, 16, 16.3f},
	{GLFW_KEY_LEFT_CONTROL, 4, 4.6f},	// zoom out
};

static const float	g_shots[] = {0.5f, 3, 7, 9.9f, 10.5f, 11.5f, 12.05f, 12.2f, 12.4f, 13, 16.1f, 17};

static EGLDisplay	g_display;
static EGLSurface	g_surface;
static EGLContext	g_context;
static int			g_width, g_height;
static bool			g_close = false;
static size_t		g_shot = 0;
static int			g_frames = 0;
static int			g_errors = 0;
static void			*g_user = NULL;
static int			g_window;		// only its address is used
static int			g_cursor_mode = GLFW_CURSOR_NORMAL;

static double	now()
{
	static const auto start = std::chrono::steady_clock::now();
	return std::chrono::duration<double>(std::chrono::steady_clock::now() - start).count();
}

static void	fail(const char *message)
{
	fprintf(stderr, "offscreen: %s (EGL 0x%x)\n", message, eglGetError());
	exit(1);
}

static void	save_frame(float time)
{
	const char					*dir = getenv("OFFSCREEN_DIR");
	std::vector<unsigned char>	pixels(g_width * g_height * 3);

	if (!dir)
		return;
	glBindFramebuffer(GL_READ_FRAMEBUFFER, 0);
	glPixelStorei(GL_PACK_ALIGNMENT, 1);
	glReadPixels(0, 0, g_width, g_height, GL_RGB, GL_UNSIGNED_BYTE, pixels.data());
	char name[32];
	snprintf(name, sizeof(name), "/frame_%05.2f.ppm", time);
	FILE *file = fopen((std::string(dir) + name).c_str(), "wb");
	if (!file)
		fail("cannot write in OFFSCREEN_DIR");
	fprintf(file, "P6\n%d %d\n255\n", g_width, g_height);
	for (int y = g_height - 1; y >= 0; y--)
		fwrite(&pixels[y * g_width * 3], 1, g_width * 3, file);
	fclose(file);
}

extern "C" {

int	glfwInit(void)
{
	setenv("LIBGL_ALWAYS_SOFTWARE", "1", 1);
	setenv("GALLIUM_DRIVER", "llvmpipe", 1);
	g_display = eglGetPlatformDisplay(EGL_PLATFORM_SURFACELESS_MESA, EGL_DEFAULT_DISPLAY, NULL);
	return g_display != EGL_NO_DISPLAY && eglInitialize(g_display, NULL, NULL) && eglBindAPI(EGL_OPENGL_API);
}

GLFWwindow	*glfwCreateWindow(int width, int height, const char *, GLFWmonitor *, GLFWwindow *)
{
	const EGLint	config_info[] = {EGL_SURFACE_TYPE, EGL_PBUFFER_BIT, EGL_RENDERABLE_TYPE, EGL_OPENGL_BIT,
		EGL_RED_SIZE, 8, EGL_GREEN_SIZE, 8, EGL_BLUE_SIZE, 8, EGL_DEPTH_SIZE, 24, EGL_NONE};
	const EGLint	surface_info[] = {EGL_WIDTH, width, EGL_HEIGHT, height, EGL_NONE};
	const EGLint	context_info[] = {EGL_CONTEXT_MAJOR_VERSION, 4, EGL_CONTEXT_MINOR_VERSION, 5,
		EGL_CONTEXT_OPENGL_PROFILE_MASK, EGL_CONTEXT_OPENGL_CORE_PROFILE_BIT, EGL_NONE};
	EGLConfig		config;
	EGLint			count = 0;

	g_width = width;
	g_height = height;
	if (!eglChooseConfig(g_display, config_info, &config, 1, &count) || count == 0)
		fail("no config");
	g_surface = eglCreatePbufferSurface(g_display, config, surface_info);
	g_context = eglCreateContext(g_display, config, EGL_NO_CONTEXT, context_info);
	if (g_surface == EGL_NO_SURFACE || g_context == EGL_NO_CONTEXT)
		fail("no surface or no context");
	return (GLFWwindow *)&g_window;
}

void	glfwMakeContextCurrent(GLFWwindow *)
{
	typedef const unsigned char *(*t_get_string)(unsigned int);

	if (!eglMakeCurrent(g_display, g_surface, g_surface, g_context))
		fail("eglMakeCurrent");
	const char *renderer = (const char *)((t_get_string)eglGetProcAddress("glGetString"))(GL_RENDERER);
	if (!renderer || !strstr(renderer, "llvmpipe"))
		fail("not a CPU renderer, stopping before touching the GPU");
}

void	glfwSwapBuffers(GLFWwindow *)
{
	const float time = (float)now();

	g_frames++;
	for (GLenum error = glGetError(); error != GL_NO_ERROR; error = glGetError())
		if (g_errors++ < 10)
			fprintf(stderr, "offscreen: OpenGL error 0x%x, frame %d\n", error, g_frames);
	if (g_shot < sizeof(g_shots) / sizeof(*g_shots) && time >= g_shots[g_shot])
	{
		save_frame(time);
		while (g_shot < sizeof(g_shots) / sizeof(*g_shots) && time >= g_shots[g_shot])
			g_shot++;
	}
	g_close = g_shot == sizeof(g_shots) / sizeof(*g_shots);
}

int	glfwGetKey(GLFWwindow *, int key)
{
	const float time = (float)now();

	for (const t_key_event &event : g_script)
		if (event.key == key && time >= event.from && time < event.to)
			return GLFW_PRESS;
	return GLFW_RELEASE;
}

int		glfwWindowShouldClose(GLFWwindow *) { return g_close; }
void	glfwSetWindowShouldClose(GLFWwindow *, int value) { g_close = value; }
void	glfwDestroyWindow(GLFWwindow *) {}
void	glfwTerminate(void)
{
	printf("offscreen: %d frames, %d OpenGL errors : %s\n", g_frames, g_errors, g_errors ? "FAILED" : "OK");
	fflush(stdout);
	if (g_errors)
		_exit(1);
}

GLFWglproc	glfwGetProcAddress(const char *name) { return (GLFWglproc)eglGetProcAddress(name); }
GLFWwindow	*glfwGetCurrentContext(void) { return (GLFWwindow *)&g_window; }
double		glfwGetTime(void) { return now(); }
int			glfwGetInputMode(GLFWwindow *, int) { return g_cursor_mode; }
void		glfwSetInputMode(GLFWwindow *, int, int value) { g_cursor_mode = value; }
void		glfwGetCursorPos(GLFWwindow *, double *x, double *y) { *x = 1; *y = 1; }
void		glfwGetWindowSize(GLFWwindow *, int *w, int *h) { *w = g_width; *h = g_height; }
void		glfwGetFramebufferSize(GLFWwindow *, int *w, int *h) { *w = g_width; *h = g_height; }
void		glfwGetWindowContentScale(GLFWwindow *, float *x, float *y) { *x = *y = 1; }
void		glfwGetMonitorContentScale(GLFWmonitor *, float *x, float *y) { *x = *y = 1; }
GLFWmonitor	**glfwGetMonitors(int *count) { *count = 0; return NULL; }
int			glfwGetWindowAttrib(GLFWwindow *, int attribute) { return attribute == GLFW_FOCUSED; }
void		glfwSetWindowUserPointer(GLFWwindow *, void *user) { g_user = user; }
void		*glfwGetWindowUserPointer(GLFWwindow *) { return g_user; }
int			glfwGetError(const char **) { return GLFW_NO_ERROR; }
const char	*glfwGetVersionString(void) { return "offscreen"; }
const char	*glfwGetKeyName(int, int) { return NULL; }
const char	*glfwGetClipboardString(GLFWwindow *) { return ""; }
void		glfwSetClipboardString(GLFWwindow *, const char *) {}
int			glfwGetGamepadState(int, GLFWgamepadstate *) { return 0; }
GLFWcursor	*glfwCreateStandardCursor(int) { return NULL; }
void		glfwDestroyCursor(GLFWcursor *) {}
void		glfwSetCursor(GLFWwindow *, GLFWcursor *) {}
void		glfwSetCursorPos(GLFWwindow *, double, double) {}
void		glfwSwapInterval(int) {}
void		glfwWindowHint(int, int) {}
void		glfwPollEvents(void) {}
void		*glfwGetX11Display(void) { return NULL; }

GLFWerrorfun			glfwSetErrorCallback(GLFWerrorfun) { return NULL; }
GLFWmonitorfun			glfwSetMonitorCallback(GLFWmonitorfun) { return NULL; }
GLFWkeyfun				glfwSetKeyCallback(GLFWwindow *, GLFWkeyfun) { return NULL; }
GLFWcharfun				glfwSetCharCallback(GLFWwindow *, GLFWcharfun) { return NULL; }
GLFWscrollfun			glfwSetScrollCallback(GLFWwindow *, GLFWscrollfun) { return NULL; }
GLFWcursorposfun		glfwSetCursorPosCallback(GLFWwindow *, GLFWcursorposfun) { return NULL; }
GLFWcursorenterfun		glfwSetCursorEnterCallback(GLFWwindow *, GLFWcursorenterfun) { return NULL; }
GLFWmousebuttonfun		glfwSetMouseButtonCallback(GLFWwindow *, GLFWmousebuttonfun) { return NULL; }
GLFWwindowfocusfun		glfwSetWindowFocusCallback(GLFWwindow *, GLFWwindowfocusfun) { return NULL; }
GLFWframebuffersizefun	glfwSetFramebufferSizeCallback(GLFWwindow *, GLFWframebuffersizefun) { return NULL; }

}
