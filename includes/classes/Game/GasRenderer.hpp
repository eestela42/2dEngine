#ifndef GAS_RENDERER_HPP
#define GAS_RENDERER_HPP

#include <glad/glad.h>
#include <glm/glm.hpp>
#include <classes/Game/Gas.hpp>
#include <classes/Shader.hpp>

/*
Draws all the gas with one instanced draw call, after everything solid:
the depth of the scene tells where the gas stops.
*/
typedef struct s_gas_renderer
{
	Shader		*shader;
	GLuint		fbo;			// the color of the scene, without its depth: it is read
	GLuint		scene_depth;
	GLuint		noise;
	GLuint		vao;
	GLuint		vbo;
	int			drawn;			// balls in the last frame
	bool			warm;		// its shader was used once
	t_gas_look	looks[GAS_MAX_LOOKS];
}	t_gas_renderer;

/* scene_color, scene_depth: the textures the scene is drawn in */
t_gas_renderer	*gas_renderer_create(Shader *shader, GLuint scene_color, GLuint scene_depth);
void			gas_renderer_free(t_gas_renderer *renderer);

/* The shader must have received the sun before (sun_send) */
void			gas_renderer_draw(t_gas_renderer *renderer, const t_gas *gas, const t_frustum *frustum,
					const glm::mat4 &view, const glm::mat4 &proj, glm::vec3 camera, glm::vec3 direction);

#endif
