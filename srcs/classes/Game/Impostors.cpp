#include <classes/Game/Impostors.hpp>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <iostream>
#include <vector>
#include <glm/glm.hpp>

#define WIDTH	(IMPOSTOR_CELL * IMPOSTOR_TURNS)
#define HEIGHT	(IMPOSTOR_CELL * IMPOSTOR_HEIGHTS * IMPOSTOR_SWINGS)

static GLuint	create_pictures(GLenum attachment)
{
	GLuint texture;

	glGenTextures(1, &texture);
	glBindTexture(GL_TEXTURE_2D, texture);
	glTexStorage2D(GL_TEXTURE_2D, 1, GL_RGBA8, WIDTH, HEIGHT);
	/* one pixel of a picture for one of the screen, never a mix: a mix with what is around the model is no material */
	glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
	glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
	glBindTexture(GL_TEXTURE_2D, 0);
	glFramebufferTexture2D(GL_FRAMEBUFFER, attachment, GL_TEXTURE_2D, texture, 0);
	return texture;
}

/*
The pixels with nothing cost as much as the others. The square only covers the smallest box around the model:
its first column and row, then the ones after its last.
*/
static GLuint	create_edges(GLuint color)
{
	std::vector<uint8_t>	pixels(WIDTH * HEIGHT * 4), edges;
	GLuint					texture;

	glBindTexture(GL_TEXTURE_2D, color);
	glGetTexImage(GL_TEXTURE_2D, 0, GL_RGBA, GL_UNSIGNED_BYTE, pixels.data());
	for (int row = 0; row < HEIGHT / IMPOSTOR_CELL; row++)
		for (int column = 0; column < IMPOSTOR_TURNS; column++)
		{
			glm::ivec2 low(IMPOSTOR_CELL), high(0);

			for (int y = 0; y < IMPOSTOR_CELL; y++)
				for (int x = 0; x < IMPOSTOR_CELL; x++)
					if (pixels[((row * IMPOSTOR_CELL + y) * WIDTH + column * IMPOSTOR_CELL + x) * 4 + 3])
					{
						low = glm::min(low, glm::ivec2(x, y));
						high = glm::max(high, glm::ivec2(x + 1, y + 1));
					}
			edges.insert(edges.end(), {(uint8_t)low.x, (uint8_t)low.y, (uint8_t)high.x, (uint8_t)high.y});
		}
	glGenTextures(1, &texture);
	glBindTexture(GL_TEXTURE_2D, texture);
	glTexStorage2D(GL_TEXTURE_2D, 1, GL_RGBA8UI, IMPOSTOR_TURNS, HEIGHT / IMPOSTOR_CELL);
	glTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, IMPOSTOR_TURNS, HEIGHT / IMPOSTOR_CELL,
		GL_RGBA_INTEGER, GL_UNSIGNED_BYTE, edges.data());
	glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
	glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
	glBindTexture(GL_TEXTURE_2D, 0);
	return texture;
}

void	impostors_create(t_impostors *impostors, Shader *shader, GLuint atlas,
			GLuint vao, GLsizei indices, size_t first_index, GLint first_vertex, float middle, float radius)
{
	const GLenum	outputs[2] = {GL_COLOR_ATTACHMENT0, GL_COLOR_ATTACHMENT1};
	const float		nothing[4] = {0, 0, 0, 0}, far = 1;
	GLuint			fbo, depth;
	GLint			viewport[4], before;

	glGetIntegerv(GL_VIEWPORT, viewport);
	glGetIntegerv(GL_FRAMEBUFFER_BINDING, &before);
	glGenFramebuffers(1, &fbo);
	glBindFramebuffer(GL_FRAMEBUFFER, fbo);
	impostors->color = create_pictures(outputs[0]);
	impostors->shape = create_pictures(outputs[1]);
	glGenRenderbuffers(1, &depth);
	glBindRenderbuffer(GL_RENDERBUFFER, depth);
	glRenderbufferStorage(GL_RENDERBUFFER, GL_DEPTH_COMPONENT24, WIDTH, HEIGHT);
	glFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_RENDERBUFFER, depth);
	glDrawBuffers(2, outputs);
	if (glCheckFramebufferStatus(GL_FRAMEBUFFER) != GL_FRAMEBUFFER_COMPLETE)
		std::cerr << "impostors: incomplete framebuffer" << std::endl;

	glEnable(GL_DEPTH_TEST);
	glDepthMask(GL_TRUE);
	glDepthFunc(GL_LESS);
	glViewport(0, 0, WIDTH, HEIGHT);
	glClearBufferfv(GL_COLOR, 0, nothing);
	glClearBufferfv(GL_COLOR, 1, nothing);
	glClearBufferfv(GL_DEPTH, 0, &far);
	shader->Use();
	shader->SetTexture("entityTexture", atlas, GL_TEXTURE0);
	shader->SetFloat4("shape", middle, radius, 0, 0);
	glBindVertexArray(vao);
	for (int height = 0; height < IMPOSTOR_HEIGHTS; height++)
		for (int swing = 0; swing < IMPOSTOR_SWINGS; swing++)
			for (int turn = 0; turn < IMPOSTOR_TURNS; turn++)
			{
				const float	up = height * (float)M_PI / 2 / (IMPOSTOR_HEIGHTS - 1);
				const float	around = turn * 2 * (float)M_PI / IMPOSTOR_TURNS;

				glViewport(turn * IMPOSTOR_CELL, (height * IMPOSTOR_SWINGS + swing) * IMPOSTOR_CELL,
					IMPOSTOR_CELL, IMPOSTOR_CELL);
				/* not exactly from above: the picture would not know which side is up */
				const float		flat = std::max(std::cos(up), 0.03f);
				const glm::vec3	from = glm::normalize(glm::vec3(std::sin(around) * flat, std::sin(up), std::cos(around) * flat));
				shader->SetFloat4("from", from.x, from.y, from.z, swing * 2.0f / (IMPOSTOR_SWINGS - 1) - 1);
				glDrawElementsBaseVertex(GL_TRIANGLES, indices, GL_UNSIGNED_INT,
					(void *)(first_index * sizeof(uint32_t)), first_vertex);
			}
	glBindVertexArray(0);
	glBindFramebuffer(GL_FRAMEBUFFER, before);
	glViewport(viewport[0], viewport[1], viewport[2], viewport[3]);
	impostors->edges = create_edges(impostors->color);
	glDeleteFramebuffers(1, &fbo);
	glDeleteRenderbuffers(1, &depth);
}

void	impostors_free(t_impostors *impostors)
{
	glDeleteTextures(1, &impostors->color);
	glDeleteTextures(1, &impostors->shape);
	glDeleteTextures(1, &impostors->edges);
}

void	impostors_send(const t_impostors *impostors, Shader *shader)
{
	shader->SetTexture("pictureColor", impostors->color, GL_TEXTURE0 + IMPOSTOR_COLOR_UNIT);
	shader->SetTexture("pictureShape", impostors->shape, GL_TEXTURE0 + IMPOSTOR_SHAPE_UNIT);
	shader->SetTexture("pictureEdges", impostors->edges, GL_TEXTURE0 + IMPOSTOR_EDGE_UNIT);
	glActiveTexture(GL_TEXTURE0);
}
