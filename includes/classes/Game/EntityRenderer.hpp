#ifndef ENTITY_RENDERER_HPP
#define ENTITY_RENDERER_HPP

#include <glad/glad.h>
#include <glm/glm.hpp>
#include <classes/ECS/ECS.hpp>
#include <classes/Shader.hpp>

/*
Draws every entity with one instanced draw call per model.
The limbs are moved by shaders/entity/vertex_shader.glsl.
*/

/* Per instance data, same order as the shader's locations 4, 5 and 6 */
typedef struct s_instance
{
	glm::vec4	place;		// world x, y, z, yaw
	glm::vec4	anim;		// walk phase, swing, scale, tilt
	glm::vec4	effect;		// flash color (rgb) * strength, fade
}	t_instance;

typedef struct s_entity_model
{
	GLuint	vao;
	GLuint	vertex_vbo;
	GLuint	instance_vbo;
	GLuint	texture;
	GLsizei	vertex_count;
}	t_entity_model;

typedef struct s_entity_renderer
{
	Shader			*shader;
	t_entity_model	models[MODEL_COUNT];
	int				drawn;		// entities in the last frame
	t_instance		instances[ECS_MAX_ENTITIES];
}	t_entity_renderer;

t_entity_renderer	*entity_renderer_create(Shader *shader);
void				entity_renderer_free(t_entity_renderer *renderer);
void				entity_renderer_draw(t_entity_renderer *renderer, t_ecs *ecs,
						const glm::mat4 &view, const glm::mat4 &proj);

#endif
