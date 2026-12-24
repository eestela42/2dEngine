#ifndef OFFSCREEN_HPP
#define OFFSCREEN_HPP

#include <glad/glad.h>
#include <string>

/*
OpenGL without a window: EGL gives a context that has no surface, everything is drawn in a texture.

gpu: a part of the name of the card ("NVIDIA", "AMD"), NULL for the choice of Mesa.
*/
bool		offscreen_open(const char *gpu);
void		offscreen_close();
const char	*offscreen_gpu();		// the card that really draws: Mesa does not say when it takes another one

/* A framebuffer with one color texture, and a depth texture */
typedef struct s_target
{
	GLuint	fbo;
	GLuint	color;
	GLuint	depth;
	int		width;
	int		height;
}	t_target;

t_target	target_create(int width, int height, GLint color_format);
void		target_free(t_target *target);
bool		target_save_png(const t_target *target, const std::string &path);

/*
How different two pictures are: the mean and the greatest difference of a color (0 to 255),
and the part of the pixels where one is more than 8. False when one can not be read.
*/
typedef struct s_difference
{
	double	mean;
	int		worst;
	double	part;
}	t_difference;

bool		png_compare(const std::string &a, const std::string &b, t_difference *difference);

#endif
