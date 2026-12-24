#ifndef LOOK_RENDERER_HPP
#define LOOK_RENDERER_HPP

#include <glad/glad.h>
#include <glm/glm.hpp>
#include <classes/Game/Look.hpp>
#include <classes/Shader.hpp>

/*
The style, on the GPU: the textures of the ground and of the blocks, the fog, and the final image.

Each frame:
	for each shader that includes look.glsl: look_send(&look, shader, camera, player);
	for the ground and the blocks: look_send_blocks(&renderer, &look, shader);
	when all is drawn: look_finish(&renderer, &look, post_shader, image);
*/
typedef struct s_look_renderer
{
	GLuint	surfaces;		// see Surface.hpp: the color then the detail of each one
	GLuint	vao;			// empty, but OpenGL wants one
	float	time;
}	t_look_renderer;

void	look_create(t_look_renderer *renderer);
void	look_free(t_look_renderer *renderer);

/* These three make the shader the active one */
void	look_send(const t_look *look, Shader *shader, glm::vec3 camera, glm::vec3 player);
void	look_send_blocks(const t_look_renderer *renderer, const t_look *look, Shader *shader);
/* Draws the image in the framebuffer in use, over all its viewport */
void	look_finish(t_look_renderer *renderer, const t_look *look, Shader *shader, GLuint image);

#endif
