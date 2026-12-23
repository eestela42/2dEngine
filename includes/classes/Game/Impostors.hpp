#ifndef IMPOSTORS_HPP
#define IMPOSTORS_HPP

#include <glad/glad.h>
#include <classes/Shader.hpp>

/*
Pictures of a model, taken once when the game starts: from every side, from several heights, at each moment of a step.
Far away, an entity is one square with the closest picture instead of thousands of triangles.
Each pixel has its material, its normal and its depth: the light, the shadows and the flash are computed as usual.
*/
#define IMPOSTOR_CELL		32		// pixels on the side of a picture. The same in shaders/impostor/size.glsl
#define IMPOSTOR_TURNS		16
#define IMPOSTOR_HEIGHTS	7
#define IMPOSTOR_SWINGS		9

/* units of these textures. 0 to 3: the models and the shadow maps */
#define IMPOSTOR_COLOR_UNIT	4
#define IMPOSTOR_SHAPE_UNIT	5

typedef struct s_impostors
{
	GLuint	color;
	GLuint	shape;
}	t_impostors;

/*
shader: shaders/impostor_bake. The model is what the vao draws, with these indices.
middle, radius: a sphere that holds it whatever its animation
*/
void	impostors_create(t_impostors *impostors, Shader *shader, GLuint atlas,
			GLuint vao, GLsizei indices, size_t first_index, GLint first_vertex, float middle, float radius);
void	impostors_free(t_impostors *impostors);
/* Give the pictures to the active shader */
void	impostors_send(const t_impostors *impostors, Shader *shader);

#endif
