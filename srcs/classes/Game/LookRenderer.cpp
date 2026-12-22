#include <classes/Game/LookRenderer.hpp>
#include <classes/Game/Surface.hpp>

#include <algorithm>
#include <cmath>

void	look_create(t_look_renderer *renderer)
{
	float sharp = 1;

	*renderer = t_look_renderer();
	glGenTextures(1, &renderer->surfaces);
	glBindTexture(GL_TEXTURE_2D_ARRAY, renderer->surfaces);
	glTexImage3D(GL_TEXTURE_2D_ARRAY, 0, GL_RGB8, SURFACE_SIZE, SURFACE_SIZE, 2 * SURFACE_COUNT, 0,
		GL_RGB, GL_UNSIGNED_BYTE, nullptr);
	for (int i = 0; i < SURFACE_COUNT; i++)
	{
		const t_surface surface = surface_make(i);

		glTexSubImage3D(GL_TEXTURE_2D_ARRAY, 0, 0, 0, 2 * i, SURFACE_SIZE, SURFACE_SIZE, 1,
			GL_RGB, GL_UNSIGNED_BYTE, surface.color.data());
		glTexSubImage3D(GL_TEXTURE_2D_ARRAY, 0, 0, 0, 2 * i + 1, SURFACE_SIZE, SURFACE_SIZE, 1,
			GL_RGB, GL_UNSIGNED_BYTE, surface.detail.data());
	}
	glGenerateMipmap(GL_TEXTURE_2D_ARRAY);
	glTexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR);
	glTexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
	glTexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_WRAP_S, GL_REPEAT);
	glTexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_WRAP_T, GL_REPEAT);
	/* the ground stays sharp when it is seen from the side */
	glGetFloatv(GL_MAX_TEXTURE_MAX_ANISOTROPY, &sharp);
	glTexParameterf(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_MAX_ANISOTROPY, std::min(std::max(sharp, 1.0f), 8.0f));
	glBindTexture(GL_TEXTURE_2D_ARRAY, 0);
	glGenVertexArrays(1, &renderer->vao);
}

void	look_free(t_look_renderer *renderer)
{
	glDeleteTextures(1, &renderer->surfaces);
	glDeleteVertexArrays(1, &renderer->vao);
}

/* The menu shows the colors of the screen, the shaders use linear ones */
static glm::vec3	linear(glm::vec3 color)
{
	return glm::pow(glm::max(color, glm::vec3(0)), glm::vec3(2.2f));
}

void	look_send(const t_look *look, Shader *shader, glm::vec3 camera, glm::vec3 player)
{
	const glm::vec3 fog = linear(look->fog_color);

	shader->Use();
	shader->SetFloat4("fog", fog.r, fog.g, fog.b, look->fog_density);
	shader->SetFloat4("lookCamera", camera.x, camera.y, camera.z, 0);
	shader->SetFloat4("lookPlayer", player.x, player.y, player.z, 0);
}

void	look_send_blocks(const t_look_renderer *renderer, const t_look *look, Shader *shader)
{
	const glm::vec3	ground = linear(look->ground_color), stone = linear(look->stone_color);

	shader->Use();
	shader->SetFloat4("groundLook", ground.r, ground.g, ground.b, look->wetness);
	shader->SetFloat4("stoneLook", stone.r, stone.g, stone.b, look->bricks);
	shader->SetFloat("relief", look->relief);
	shader->SetInt("surfaces", 0);
	glActiveTexture(GL_TEXTURE0);
	glBindTexture(GL_TEXTURE_2D_ARRAY, renderer->surfaces);
}

void	look_finish(t_look_renderer *renderer, const t_look *look, Shader *shader, GLuint image)
{
	GLint lines[2] = {GL_FILL, GL_FILL};

	renderer->time = std::fmod(renderer->time + 0.617f, 100.0f);
	shader->Use();
	shader->SetFloat4("lookImage", look->exposure, look->contrast, look->saturation, look->vignette);
	shader->SetFloat("lookGrain", look->grain);
	shader->SetFloat("time", renderer->time);
	shader->SetTexture("scene", image, GL_TEXTURE0);
	/* when the triangles are drawn as lines (Window.cpp), this one still has to be full */
	glGetIntegerv(GL_POLYGON_MODE, lines);
	glPolygonMode(GL_FRONT_AND_BACK, GL_FILL);
	glDisable(GL_DEPTH_TEST);
	glBindVertexArray(renderer->vao);
	glDrawArrays(GL_TRIANGLES, 0, 3);
	glBindVertexArray(0);
	glEnable(GL_DEPTH_TEST);
	glPolygonMode(GL_FRONT_AND_BACK, lines[0]);
}
