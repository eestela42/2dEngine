#include <classes/Game/EntityRenderer.hpp>
#include <classes/Game/EntityModels.hpp>
#include <classes/Game/PlayerModel.hpp>
#include <classes/Game/Surface.hpp>

#include <cstddef>
#include <string>
#include <vector>

static void	attribute(GLuint location, int size, size_t offset)
{
	glEnableVertexAttribArray(location);
	glVertexAttribPointer(location, size, GL_FLOAT, GL_FALSE, sizeof(t_entity_vertex), (void *)offset);
}

static void	create_model(t_entity_model *model, const std::vector<t_entity_vertex> &vertices)
{
	model->vertex_count = (GLsizei)vertices.size();

	glGenVertexArrays(1, &model->vao);
	glGenBuffers(1, &model->vertex_vbo);
	glBindVertexArray(model->vao);

	glBindBuffer(GL_ARRAY_BUFFER, model->vertex_vbo);
	glBufferData(GL_ARRAY_BUFFER, vertices.size() * sizeof(t_entity_vertex), vertices.data(), GL_STATIC_DRAW);
	attribute(0, 3, offsetof(t_entity_vertex, pos));
	attribute(1, 3, offsetof(t_entity_vertex, normal));
	attribute(2, 2, offsetof(t_entity_vertex, uv));
	attribute(3, 3, offsetof(t_entity_vertex, limb));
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

t_entity_renderer	*entity_renderer_create(ShaderHandler *shaders)
{
	t_entity_renderer *renderer = new t_entity_renderer();

	renderer->player_shader = shaders->GetShader("player");
	renderer->player_shadow_shader = shaders->GetShader("player_shadow");
	renderer->ragdoll_shader = shaders->GetShader("ragdoll");
	renderer->ragdoll_shadow_shader = shaders->GetShader("ragdoll_shadow");
	renderer->atlas = create_atlas();
	crowd_renderer_create(&renderer->crowd, shaders, renderer->atlas);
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
}

void	entity_renderer_free(t_entity_renderer *renderer)
{
	crowd_renderer_free(&renderer->crowd);
	free_model(&renderer->player);
	free_model(&renderer->ragdoll);
	glDeleteBuffers(1, &renderer->ragdoll_buffer);
	for (int i = 0; i < GUN_COUNT; i++)
		free_model(&renderer->guns[i]);
	glDeleteTextures(1, &renderer->atlas);
	delete renderer;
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
/*
warm: the driver only finishes a shader when it is first used, and it takes 40 ms. So the first frame draws a body without
a size, that nobody sees, or the game would freeze when the first walker dies.
*/
static void	draw_ragdolls(t_entity_renderer *renderer, Shader *shader, const t_ragdolls *ragdolls,
				const glm::mat4 &matrix, const t_frustum *frustum, bool *warm)
{
	int count = ragdolls_collect(ragdolls, frustum, renderer->ragdoll_looks);

	if (count == 0 && !*warm)
	{
		t_ragdoll_look *look = &renderer->ragdoll_looks[count++];

		std::fill_n(look->bones, WALKER_BONES, glm::mat4(0));
		look->effect = glm::vec4(0);
	}
	*warm = true;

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
	draw_ragdolls(renderer, renderer->ragdoll_shader, ragdolls, matrix, frustum, &renderer->ragdolls_warm[0]);
}

void	entity_renderer_draw_ragdoll_shadows(t_entity_renderer *renderer, const t_ragdolls *ragdolls,
			const glm::mat4 &sun_matrix, const t_frustum *frustum)
{
	draw_ragdolls(renderer, renderer->ragdoll_shadow_shader, ragdolls, sun_matrix, frustum, &renderer->ragdolls_warm[1]);
}
