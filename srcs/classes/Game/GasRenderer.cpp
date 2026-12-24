#include <classes/Game/GasRenderer.hpp>

#include <cstddef>
#include <iostream>

static void	attribute(GLuint location, size_t offset)
{
	glEnableVertexAttribArray(location);
	glVertexAttribPointer(location, 4, GL_FLOAT, GL_FALSE, sizeof(t_gas_look), (void *)offset);
	glVertexAttribDivisor(location, 1);
}

static GLuint	noise_texture()
{
	const std::vector<unsigned char>	noise = gas_noise();
	GLuint								texture;

	glGenTextures(1, &texture);
	glBindTexture(GL_TEXTURE_3D, texture);
	glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
	glTexImage3D(GL_TEXTURE_3D, 0, GL_R8, GAS_NOISE_SIZE, GAS_NOISE_SIZE, GAS_NOISE_SIZE, 0,
		GL_RED, GL_UNSIGNED_BYTE, noise.data());
	glPixelStorei(GL_UNPACK_ALIGNMENT, 4);
	glTexParameteri(GL_TEXTURE_3D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
	glTexParameteri(GL_TEXTURE_3D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
	glTexParameteri(GL_TEXTURE_3D, GL_TEXTURE_WRAP_S, GL_REPEAT);
	glTexParameteri(GL_TEXTURE_3D, GL_TEXTURE_WRAP_T, GL_REPEAT);
	glTexParameteri(GL_TEXTURE_3D, GL_TEXTURE_WRAP_R, GL_REPEAT);
	glBindTexture(GL_TEXTURE_3D, 0);
	return texture;
}

t_gas_renderer	*gas_renderer_create(Shader *shader, GLuint scene_color, GLuint scene_depth)
{
	t_gas_renderer *renderer = new t_gas_renderer();

	renderer->shader = shader;
	renderer->scene_depth = scene_depth;
	renderer->noise = noise_texture();

	glGenVertexArrays(1, &renderer->vao);
	glGenBuffers(1, &renderer->vbo);
	glBindVertexArray(renderer->vao);
	glBindBuffer(GL_ARRAY_BUFFER, renderer->vbo);
	attribute(0, offsetof(t_gas_look, ball));
	attribute(1, offsetof(t_gas_look, color));
	attribute(2, offsetof(t_gas_look, shape));
	glBindVertexArray(0);

	glGenFramebuffers(1, &renderer->fbo);
	glBindFramebuffer(GL_FRAMEBUFFER, renderer->fbo);
	glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, scene_color, 0);
	if (glCheckFramebufferStatus(GL_FRAMEBUFFER) != GL_FRAMEBUFFER_COMPLETE)
		std::cerr << "gas: incomplete framebuffer" << std::endl;
	glBindFramebuffer(GL_FRAMEBUFFER, 0);
	return renderer;
}

void	gas_renderer_free(t_gas_renderer *renderer)
{
	glDeleteFramebuffers(1, &renderer->fbo);
	glDeleteVertexArrays(1, &renderer->vao);
	glDeleteBuffers(1, &renderer->vbo);
	glDeleteTextures(1, &renderer->noise);
	delete renderer;
}

void	gas_renderer_draw(t_gas_renderer *renderer, const t_gas *gas, const t_frustum *frustum,
			const glm::mat4 &view, const glm::mat4 &proj, glm::vec3 camera, glm::vec3 direction)
{
	const Shader	*shader = renderer->shader;

	renderer->drawn = gas_collect(gas, camera, frustum, renderer->looks);
	/* the first frame draws one without a size: the driver only finishes a shader when it is first used, see EntityRenderer.cpp */
	if (renderer->drawn == 0 && !renderer->warm)
		renderer->looks[renderer->drawn++] = t_gas_look();
	renderer->warm = true;
	if (renderer->drawn == 0)
		return;

	renderer->shader->Use();
	shader->Setmat4("matrix", proj * view);
	shader->SetFloat4("camera", camera.x, camera.y, camera.z, 0);
	shader->SetFloat4("cameraDirection", direction.x, direction.y, direction.z, 0);
	shader->SetFloat4("depthToDistance", proj[2][2], proj[3][2], 0, 0);
	shader->SetTexture("sceneDepth", renderer->scene_depth, GL_TEXTURE0);
	shader->SetInt("gasNoise", 1);
	glActiveTexture(GL_TEXTURE1);
	glBindTexture(GL_TEXTURE_3D, renderer->noise);
	glActiveTexture(GL_TEXTURE0);

	glBindBuffer(GL_ARRAY_BUFFER, renderer->vbo);
	glBufferData(GL_ARRAY_BUFFER, renderer->drawn * sizeof(t_gas_look), renderer->looks, GL_STREAM_DRAW);

	glBindFramebuffer(GL_FRAMEBUFFER, renderer->fbo);
	glDisable(GL_DEPTH_TEST);
	glDepthMask(GL_FALSE);
	/* only the back of the cubes: once per pixel, and it still works from inside of the gas */
	glEnable(GL_CULL_FACE);
	glCullFace(GL_FRONT);
	/* the colors are already multiplied by their opacity */
	glEnable(GL_BLEND);
	glBlendEquation(GL_FUNC_ADD);
	glBlendFunc(GL_ONE, GL_ONE_MINUS_SRC_ALPHA);

	glBindVertexArray(renderer->vao);
	glDrawArraysInstanced(GL_TRIANGLE_STRIP, 0, 14, renderer->drawn);
	glBindVertexArray(0);

	glDisable(GL_BLEND);
	glDisable(GL_CULL_FACE);
	glDepthMask(GL_TRUE);
	glEnable(GL_DEPTH_TEST);
}
