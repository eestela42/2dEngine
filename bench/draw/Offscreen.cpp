#include "Offscreen.hpp"

#include <EGL/egl.h>
#include <EGL/eglext.h>
#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <vector>
#include <stb/stb_image.h>

static EGLDisplay	g_display = EGL_NO_DISPLAY;
static EGLContext	g_context = EGL_NO_CONTEXT;

static bool	fail(const char *what)
{
	fprintf(stderr, "EGL: %s failed (0x%x)\n", what, eglGetError());
	return false;
}

bool	offscreen_open(const char *gpu)
{
	const EGLint	config_wanted[] = {EGL_RENDERABLE_TYPE, EGL_OPENGL_BIT, EGL_SURFACE_TYPE, EGL_PBUFFER_BIT, EGL_NONE};
	const EGLint	context_wanted[] = {EGL_CONTEXT_MAJOR_VERSION, 4, EGL_CONTEXT_MINOR_VERSION, 5,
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
		return fail("context 4.5 core");
	if (!eglMakeCurrent(g_display, EGL_NO_SURFACE, EGL_NO_SURFACE, g_context))
		return fail("no surface");
	return gladLoadGLLoader((GLADloadproc)eglGetProcAddress) != 0;
}

void	offscreen_close()
{
	eglMakeCurrent(g_display, EGL_NO_SURFACE, EGL_NO_SURFACE, EGL_NO_CONTEXT);
	eglDestroyContext(g_display, g_context);
	eglTerminate(g_display);
}

const char	*offscreen_gpu()
{
	return (const char *)glGetString(GL_RENDERER);
}

/*** Where we draw ***/

static GLuint	create_texture(int width, int height, GLint format)
{
	GLuint texture;

	glGenTextures(1, &texture);
	glBindTexture(GL_TEXTURE_2D, texture);
	glTexStorage2D(GL_TEXTURE_2D, 1, format, width, height);
	glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
	glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
	glBindTexture(GL_TEXTURE_2D, 0);
	return texture;
}

t_target	target_create(int width, int height, GLint color_format)
{
	t_target target;

	target.width = width;
	target.height = height;
	target.color = create_texture(width, height, color_format);
	target.depth = create_texture(width, height, GL_DEPTH_COMPONENT32F);
	glGenFramebuffers(1, &target.fbo);
	glBindFramebuffer(GL_FRAMEBUFFER, target.fbo);
	glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, target.color, 0);
	glFramebufferTexture2D(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_TEXTURE_2D, target.depth, 0);
	if (glCheckFramebufferStatus(GL_FRAMEBUFFER) != GL_FRAMEBUFFER_COMPLETE)
		fprintf(stderr, "incomplete framebuffer\n");
	return target;
}

void	target_free(t_target *target)
{
	glDeleteFramebuffers(1, &target->fbo);
	glDeleteTextures(1, &target->color);
	glDeleteTextures(1, &target->depth);
}

/*** PNG, without compression: no library is needed ***/

static void	put_u32(std::vector<uint8_t> &out, uint32_t value)
{
	for (int shift = 24; shift >= 0; shift -= 8)
		out.push_back(value >> shift & 0xFF);
}

static uint32_t	crc(const uint8_t *data, size_t size)
{
	uint32_t crc = 0xFFFFFFFF;

	for (size_t i = 0; i < size; i++)
	{
		crc ^= data[i];
		for (int bit = 0; bit < 8; bit++)
			crc = crc >> 1 ^ (crc & 1 ? 0xEDB88320 : 0);
	}
	return ~crc;
}

static void	put_chunk(std::vector<uint8_t> &out, const char *type, const std::vector<uint8_t> &data)
{
	put_u32(out, data.size());
	const size_t start = out.size();
	out.insert(out.end(), type, type + 4);
	out.insert(out.end(), data.begin(), data.end());
	put_u32(out, crc(&out[start], out.size() - start));
}

/* The zlib format: blocks of 65535 bytes at most, copied as they are */
static std::vector<uint8_t>	not_compressed(const std::vector<uint8_t> &data)
{
	std::vector<uint8_t>	out = {0x78, 0x01};
	uint32_t				a = 1, b = 0;

	for (size_t at = 0; at < data.size(); at += 65535)
	{
		const size_t size = std::min<size_t>(65535, data.size() - at);

		out.push_back(at + size == data.size());
		out.insert(out.end(), {(uint8_t)size, (uint8_t)(size >> 8), (uint8_t)~size, (uint8_t)(~size >> 8)});
		out.insert(out.end(), data.begin() + at, data.begin() + at + size);
	}
	for (uint8_t byte : data)
	{
		a = (a + byte) % 65521;
		b = (b + a) % 65521;
	}
	put_u32(out, b << 16 | a);
	return out;
}

bool	target_save_png(const t_target *target, const std::string &path)
{
	const int				line = target->width * 3;
	std::vector<uint8_t>	pixels(line * target->height), lines, header, file = {137, 80, 78, 71, 13, 10, 26, 10};

	glBindFramebuffer(GL_FRAMEBUFFER, target->fbo);
	glPixelStorei(GL_PACK_ALIGNMENT, 1);
	glReadPixels(0, 0, target->width, target->height, GL_RGB, GL_UNSIGNED_BYTE, pixels.data());
	for (int y = target->height - 1; y >= 0; y--)		// OpenGL starts from the bottom
	{
		lines.push_back(0);
		lines.insert(lines.end(), pixels.begin() + y * line, pixels.begin() + (y + 1) * line);
	}
	put_u32(header, target->width);
	put_u32(header, target->height);
	header.insert(header.end(), {8, 2, 0, 0, 0});		// 8 bits, red green blue
	put_chunk(file, "IHDR", header);
	put_chunk(file, "IDAT", not_compressed(lines));
	put_chunk(file, "IEND", {});

	FILE *out = fopen(path.c_str(), "wb");
	if (!out)
		return false;
	const bool ok = fwrite(file.data(), 1, file.size(), out) == file.size();
	return fclose(out) == 0 && ok;
}

bool	png_compare(const std::string &a, const std::string &b, t_difference *difference)
{
	int			size[2][3];
	stbi_uc		*pixels[2] = {stbi_load(a.c_str(), &size[0][0], &size[0][1], &size[0][2], 3),
		stbi_load(b.c_str(), &size[1][0], &size[1][1], &size[1][2], 3)};
	const bool	ok = pixels[0] && pixels[1] && size[0][0] == size[1][0] && size[0][1] == size[1][1];

	*difference = {0, 0, 0};
	for (int i = 0; ok && i < size[0][0] * size[0][1]; i++)
	{
		int worst = 0;

		for (int c = 0; c < 3; c++)
		{
			const int distance = std::abs(pixels[0][3 * i + c] - pixels[1][3 * i + c]);
			difference->mean += distance;
			worst = std::max(worst, distance);
		}
		difference->worst = std::max(difference->worst, worst);
		difference->part += worst > 8;
	}
	if (ok)
	{
		difference->mean /= size[0][0] * size[0][1] * 3.0;
		difference->part /= size[0][0] * size[0][1];
	}
	stbi_image_free(pixels[0]);
	stbi_image_free(pixels[1]);
	return ok;
}
