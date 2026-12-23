#ifndef ENTITY_RENDERER_HPP
#define ENTITY_RENDERER_HPP

#include <glad/glad.h>
#include <glm/glm.hpp>
#include <classes/ECS/ECS.hpp>
#include <classes/Frustum.hpp>
#include <classes/Game/CrowdRenderer.hpp>
#include <classes/Game/PlayerAnimation.hpp>
#include <classes/Game/Ragdoll.hpp>
#include <classes/Shader.hpp>

/*
Everything alive or dead:
- the entities of the ECS, up to a million: CrowdRenderer.hpp, used through `crowd`
- the player, alone, who has a real skeleton: shaders/player puts each part on its bone
- the bodies of the dead walkers: shaders/ragdoll
*/

typedef struct s_entity_model
{
	GLuint	vao;
	GLuint	vertex_vbo;
	GLsizei	vertex_count;
}	t_entity_model;

typedef struct s_entity_renderer
{
	t_crowd_renderer	crowd;
	Shader			*player_shader;
	Shader			*player_shadow_shader;
	Shader			*ragdoll_shader;
	Shader			*ragdoll_shadow_shader;
	t_entity_model	player;
	t_entity_model	guns[GUN_COUNT];
	t_entity_model	ragdoll;	// a walker, without instances
	GLuint			ragdoll_buffer;
	bool			ragdolls_warm[2];	// each shader was used once
	GLuint			atlas;		// their materials
	t_ragdoll_look	ragdoll_looks[RAGDOLL_MAX];
}	t_entity_renderer;

t_entity_renderer	*entity_renderer_create(ShaderHandler *shaders);
void				entity_renderer_free(t_entity_renderer *renderer);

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
