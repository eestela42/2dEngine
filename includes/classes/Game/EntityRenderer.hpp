#ifndef ENTITY_RENDERER_HPP
#define ENTITY_RENDERER_HPP

#include <glad/glad.h>
#include <glm/glm.hpp>
#include <classes/ECS/ECS.hpp>
#include <classes/Frustum.hpp>
#include <classes/Game/PlayerAnimation.hpp>
#include <classes/Game/Ragdoll.hpp>
#include <classes/Shader.hpp>

/*
Draws every entity with one instanced draw call per model: shaders/entity moves their limbs.
The player is alone and has a real skeleton: shaders/player puts each part on its bone.
*/

/* Per instance data, same order as the shader's locations 4 to 6 */
typedef struct s_instance
{
	glm::vec4	place;		// world x, y, z, yaw
	glm::vec4	anim;		// walk phase, swing, scale
	glm::vec4	effect;		// flash color (rgb) * strength, how much is gone
}	t_instance;

typedef struct s_entity_model
{
	GLuint	vao;
	GLuint	vertex_vbo;
	GLuint	instance_vbo;	// 0 for the player and its guns
	GLsizei	vertex_count;
	float	radius;			// no vertex goes further from the feet, whatever the animation
}	t_entity_model;

/* What the CPU did, in microseconds, since somebody put them back to 0 (bench/draw) */
typedef struct s_entity_times
{
	double	fill;			// blend, cull, write the instances
	double	upload;			// give them to OpenGL
}	t_entity_times;

typedef struct s_entity_renderer
{
	Shader			*shader;
	Shader			*shadow_shader;
	Shader			*player_shader;
	Shader			*player_shadow_shader;
	Shader			*ragdoll_shader;
	Shader			*ragdoll_shadow_shader;
	t_entity_model	models[MODEL_COUNT];
	t_entity_model	player;
	t_entity_model	guns[GUN_COUNT];
	t_entity_model	ragdoll;	// a walker, without instances
	GLuint			ragdoll_buffer;
	GLuint			atlas;		// their materials
	int				total;		// entities in the last frame
	int				drawn;		// the ones the camera saw, in the last frame
	t_entity_times	times;
	t_instance		instances[ECS_MAX_ENTITIES];
	t_ragdoll_look	ragdoll_looks[RAGDOLL_MAX];
}	t_entity_renderer;

t_entity_renderer	*entity_renderer_create(Shader *shader, Shader *shadow_shader,
						Shader *player_shader, Shader *player_shadow_shader,
						Shader *ragdoll_shader, Shader *ragdoll_shadow_shader);
void				entity_renderer_free(t_entity_renderer *renderer);
/* blend: where we are between the two ticks of the snapshot, see ecs_read_snapshot */
void				entity_renderer_draw(t_entity_renderer *renderer, const t_snapshot *snapshot, float blend,
						const glm::mat4 &view, const glm::mat4 &proj, const t_frustum *frustum);
/* their depth only, seen from the sun */
void				entity_renderer_draw_shadows(t_entity_renderer *renderer, const t_snapshot *snapshot, float blend,
						const glm::mat4 &sun_matrix, const t_frustum *frustum);

/* The character of the player. It is not in the ECS: it comes from the main thread, each frame */
void				entity_renderer_draw_player(t_entity_renderer *renderer, const t_body *body,
						const glm::mat4 &view, const glm::mat4 &proj);
void				entity_renderer_draw_player_shadow(t_entity_renderer *renderer, const t_body *body,
						const glm::mat4 &sun_matrix);

/* The bodies of the dead walkers. They come from the main thread too */
void				entity_renderer_draw_ragdolls(t_entity_renderer *renderer, const t_ragdolls *ragdolls,
						const glm::mat4 &matrix, const t_frustum *frustum);
void				entity_renderer_draw_ragdoll_shadows(t_entity_renderer *renderer, const t_ragdolls *ragdolls,
						const glm::mat4 &sun_matrix, const t_frustum *frustum);

#endif
