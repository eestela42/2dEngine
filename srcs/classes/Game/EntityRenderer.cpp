#include <classes/Game/EntityRenderer.hpp>
#include <classes/Game/EntityModels.hpp>
#include <classes/Game/PlayerModel.hpp>
#include <classes/Game/Surface.hpp>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstddef>
#include <string>
#include <vector>

static double	now_us()
{
	return std::chrono::duration<double, std::micro>(std::chrono::steady_clock::now().time_since_epoch()).count();
}

static void	attribute(GLuint location, int size, size_t stride, size_t offset, GLuint divisor)
{
	glEnableVertexAttribArray(location);
	glVertexAttribPointer(location, size, GL_FLOAT, GL_FALSE, (GLsizei)stride, (void *)offset);
	glVertexAttribDivisor(location, divisor);
}

/* The vertices, alone: for what is drawn once, like the player */
static void	create_model(t_entity_model *model, const std::vector<t_entity_vertex> &vertices)
{
	model->vertex_count = (GLsizei)vertices.size();
	/* a limb turns around its joint, then the body turns around the feet */
	model->radius = 0;
	for (const t_entity_vertex &vertex : vertices)
	{
		const float joint = vertex.limb.y;
		model->radius = std::max(model->radius, joint + glm::length(vertex.pos - glm::vec3(0, joint, 0)));
	}

	glGenVertexArrays(1, &model->vao);
	glGenBuffers(1, &model->vertex_vbo);
	glBindVertexArray(model->vao);

	glBindBuffer(GL_ARRAY_BUFFER, model->vertex_vbo);
	glBufferData(GL_ARRAY_BUFFER, vertices.size() * sizeof(t_entity_vertex), vertices.data(), GL_STATIC_DRAW);
	attribute(0, 3, sizeof(t_entity_vertex), offsetof(t_entity_vertex, pos), 0);
	attribute(1, 3, sizeof(t_entity_vertex), offsetof(t_entity_vertex, normal), 0);
	attribute(2, 2, sizeof(t_entity_vertex), offsetof(t_entity_vertex, uv), 0);
	attribute(3, 3, sizeof(t_entity_vertex), offsetof(t_entity_vertex, limb), 0);
	glBindVertexArray(0);
}

/* For what is drawn many times: one t_instance each */
static void	add_instances(t_entity_model *model)
{
	glGenBuffers(1, &model->instance_vbo);
	glBindVertexArray(model->vao);
	glBindBuffer(GL_ARRAY_BUFFER, model->instance_vbo);
	attribute(4, 4, sizeof(t_instance), offsetof(t_instance, place), 1);
	attribute(5, 4, sizeof(t_instance), offsetof(t_instance, anim), 1);
	attribute(6, 4, sizeof(t_instance), offsetof(t_instance, effect), 1);
	glBindVertexArray(0);
}

/* The materials of every model, in one texture */
static GLuint	create_atlas()
{
	const std::vector<uint8_t>	image = surface_atlas();
	GLuint						texture;

	glGenTextures(1, &texture);
	glBindTexture(GL_TEXTURE_2D, texture);
	glTexImage2D(GL_TEXTURE_2D, 0, GL_RGB8, ATLAS_SIZE, ATLAS_SIZE, 0, GL_RGB, GL_UNSIGNED_BYTE, image.data());
	glGenerateMipmap(GL_TEXTURE_2D);
	/* not smaller than that: the materials would mix with each other */
	glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAX_LEVEL, 3);
	glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR);
	glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
	glBindTexture(GL_TEXTURE_2D, 0);
	return texture;
}

t_entity_renderer	*entity_renderer_create(Shader *shader, Shader *shadow_shader,
						Shader *player_shader, Shader *player_shadow_shader,
						Shader *ragdoll_shader, Shader *ragdoll_shadow_shader)
{
	t_entity_renderer *renderer = new t_entity_renderer();

	renderer->shader = shader;
	renderer->shadow_shader = shadow_shader;
	renderer->player_shader = player_shader;
	renderer->player_shadow_shader = player_shadow_shader;
	renderer->ragdoll_shader = ragdoll_shader;
	renderer->ragdoll_shadow_shader = ragdoll_shadow_shader;
	renderer->atlas = create_atlas();
	for (int i = 0; i < MODEL_COUNT; i++)
	{
		create_model(&renderer->models[i], entity_model(i));
		add_instances(&renderer->models[i]);
	}
	create_model(&renderer->player, player_model());
	create_model(&renderer->ragdoll, entity_model(MODEL_WALKER));
	glGenBuffers(1, &renderer->ragdoll_buffer);
	for (int i = 0; i < GUN_COUNT; i++)
		create_model(&renderer->guns[i], gun_model(i));
	return renderer;
}

static void	free_model(t_entity_model *model)
{
	glDeleteVertexArrays(1, &model->vao);
	glDeleteBuffers(1, &model->vertex_vbo);
	glDeleteBuffers(1, &model->instance_vbo);
}

void	entity_renderer_free(t_entity_renderer *renderer)
{
	for (int i = 0; i < MODEL_COUNT; i++)
		free_model(&renderer->models[i]);
	free_model(&renderer->player);
	free_model(&renderer->ragdoll);
	glDeleteBuffers(1, &renderer->ragdoll_buffer);
	for (int i = 0; i < GUN_COUNT; i++)
		free_model(&renderer->guns[i]);
	glDeleteTextures(1, &renderer->atlas);
	delete renderer;
}

/* by the shortest way around the circle */
static float	mix_angle(float a, float b, float blend)
{
	return a + remainderf(b - a, 2 * (float)M_PI) * blend;
}

/* times the flash of the pose. More than 1: brighter than what the sun lights */
static glm::vec3	flash_color(int model)
{
	switch (model)
	{
	case MODEL_WALKER:	return glm::vec3(0.45f, 0.02f, 0.01f);
	case MODEL_BULLET:	return glm::vec3(9, 3.6f, 0.8f);
	}
	return glm::vec3(1.6f, 0.35f, 0.08f);		// the bomb gets red hot
}

static t_instance	make_instance(int model, const t_pose *a, const t_pose *b, float blend)
{
	const glm::vec2	pos = glm::mix(a->pos, b->pos, blend);
	const glm::vec3	color = flash_color(model);
	t_instance		instance;

	instance.place = glm::vec4(pos.x, glm::mix(a->height, b->height, blend), pos.y, mix_angle(a->yaw, b->yaw, blend));
	instance.anim.x = mix_angle(a->phase, b->phase, blend);
	instance.anim.y = glm::mix(a->swing, b->swing, blend);
	instance.anim.z = glm::mix(a->scale, b->scale, blend);
	instance.anim.w = 0;		// not used
	instance.effect = glm::vec4(color * glm::mix(a->flash, b->flash, blend), 0);
	return instance;
}

/*
Fill renderer->instances with the entities that use this model, and return how many.
Only the ones the frustum sees are sent to the GPU.
*/
static int	collect_instances(t_entity_renderer *renderer, const t_snapshot *snapshot, float blend,
				int model, const t_frustum *frustum)
{
	const float		radius = renderer->models[model].radius;
	const double	start = now_us();
	int				count = 0;

	for (int i = 0; i < snapshot->count; i++)
	{
		if (snapshot->model[i] != model)
			continue;
		const t_instance instance = make_instance(model, &snapshot->prev[i], &snapshot->curr[i], blend);
		if (frustum_sees_sphere(frustum, glm::vec3(instance.place), radius * instance.anim.z))
			renderer->instances[count++] = instance;
	}
	renderer->times.fill += now_us() - start;
	return count;
}

static void	draw_instances(t_entity_renderer *renderer, const t_entity_model *model, Shader *shader, int count)
{
	const double start = now_us();

	shader->SetTexture("entityTexture", renderer->atlas, GL_TEXTURE0);
	glBindBuffer(GL_ARRAY_BUFFER, model->instance_vbo);
	glBufferData(GL_ARRAY_BUFFER, count * sizeof(t_instance), renderer->instances, GL_STREAM_DRAW);
	renderer->times.upload += now_us() - start;
	glBindVertexArray(model->vao);
	glDrawArraysInstanced(GL_TRIANGLES, 0, model->vertex_count, count);
	glBindVertexArray(0);
}

/*
The ECS ticks 20 times per second : draw between its last two ticks to look smooth.
*/
void	entity_renderer_draw(t_entity_renderer *renderer, const t_snapshot *snapshot, float blend,
			const glm::mat4 &view, const glm::mat4 &proj, const t_frustum *frustum)
{
	renderer->total = snapshot->count;
	renderer->drawn = 0;
	renderer->shader->Use();
	renderer->shader->Setmat4("view", view);
	renderer->shader->Setmat4("proj", proj);
	for (int m = 0; m < MODEL_COUNT; m++)
	{
		const int count = collect_instances(renderer, snapshot, blend, m, frustum);

		if (count == 0)
			continue;
		draw_instances(renderer, &renderer->models[m], renderer->shader, count);
		renderer->drawn += count;
	}
}

void	entity_renderer_draw_shadows(t_entity_renderer *renderer, const t_snapshot *snapshot, float blend,
			const glm::mat4 &sun_matrix, const t_frustum *frustum)
{
	renderer->shadow_shader->Use();
	renderer->shadow_shader->Setmat4("view", glm::mat4(1));
	renderer->shadow_shader->Setmat4("proj", sun_matrix);
	for (int m = 0; m < MODEL_COUNT; m++)
	{
		const int count = collect_instances(renderer, snapshot, blend, m, frustum);

		if (count > 0)
			draw_instances(renderer, &renderer->models[m], renderer->shadow_shader, count);
	}
}

static void	draw_model(const t_entity_model *model)
{
	glBindVertexArray(model->vao);
	glDrawArrays(GL_TRIANGLES, 0, model->vertex_count);
	glBindVertexArray(0);
}

static void	draw_player(const t_entity_renderer *renderer, Shader *shader, const t_body *body, const glm::mat4 &matrix)
{
	shader->Use();
	shader->Setmat4("matrix", matrix);
	for (int i = 0; i < BONE_COUNT; i++)
		shader->Setmat4("bones[" + std::to_string(i) + "]", body->bones[i]);
	shader->SetTexture("entityTexture", renderer->atlas, GL_TEXTURE0);
	draw_model(&renderer->player);
	if (body->gun >= 0)
		draw_model(&renderer->guns[body->gun]);
}

void	entity_renderer_draw_player(t_entity_renderer *renderer, const t_body *body,
			const glm::mat4 &view, const glm::mat4 &proj)
{
	draw_player(renderer, renderer->player_shader, body, proj * view);
}

void	entity_renderer_draw_player_shadow(t_entity_renderer *renderer, const t_body *body, const glm::mat4 &sun_matrix)
{
	draw_player(renderer, renderer->player_shadow_shader, body, sun_matrix);
}

/* All the bones of all the bodies go in one buffer, the shader finds its own with gl_InstanceID */
static void	draw_ragdolls(t_entity_renderer *renderer, Shader *shader, const t_ragdolls *ragdolls,
				const glm::mat4 &matrix, const t_frustum *frustum)
{
	const int count = ragdolls_collect(ragdolls, frustum, renderer->ragdoll_looks);

	if (count == 0)
		return;
	shader->Use();
	shader->Setmat4("matrix", matrix);
	shader->SetTexture("entityTexture", renderer->atlas, GL_TEXTURE0);
	glBindBuffer(GL_SHADER_STORAGE_BUFFER, renderer->ragdoll_buffer);
	glBufferData(GL_SHADER_STORAGE_BUFFER, count * sizeof(t_ragdoll_look), renderer->ragdoll_looks, GL_STREAM_DRAW);
	glBindBufferBase(GL_SHADER_STORAGE_BUFFER, 0, renderer->ragdoll_buffer);
	glBindVertexArray(renderer->ragdoll.vao);
	glDrawArraysInstanced(GL_TRIANGLES, 0, renderer->ragdoll.vertex_count, count);
	glBindVertexArray(0);
}

void	entity_renderer_draw_ragdolls(t_entity_renderer *renderer, const t_ragdolls *ragdolls,
			const glm::mat4 &matrix, const t_frustum *frustum)
{
	draw_ragdolls(renderer, renderer->ragdoll_shader, ragdolls, matrix, frustum);
}

void	entity_renderer_draw_ragdoll_shadows(t_entity_renderer *renderer, const t_ragdolls *ragdolls,
			const glm::mat4 &sun_matrix, const t_frustum *frustum)
{
	draw_ragdolls(renderer, renderer->ragdoll_shadow_shader, ragdolls, sun_matrix, frustum);
}
