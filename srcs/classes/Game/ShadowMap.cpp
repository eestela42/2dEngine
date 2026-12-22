#include <classes/Game/ShadowMap.hpp>

#include <iostream>

void	shadow_map_create(t_shadow_map *map)
{
	const float	border[4] = {1, 1, 1, 1};	// outside of the map: nothing in front of the sun

	*map = t_shadow_map();
	glGenTextures(1, &map->depth);
	glBindTexture(GL_TEXTURE_2D, map->depth);
	glTexImage2D(GL_TEXTURE_2D, 0, GL_DEPTH_COMPONENT32F, SHADOW_MAP_SIZE, SHADOW_MAP_SIZE, 0,
		GL_DEPTH_COMPONENT, GL_FLOAT, nullptr);
	/* the texture answers "is it lit" (sampler2DShadow) instead of the depth, smoothed over 4 pixels */
	glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_COMPARE_MODE, GL_COMPARE_REF_TO_TEXTURE);
	glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_COMPARE_FUNC, GL_LEQUAL);
	glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
	glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
	glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_BORDER);
	glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_BORDER);
	glTexParameterfv(GL_TEXTURE_2D, GL_TEXTURE_BORDER_COLOR, border);
	glBindTexture(GL_TEXTURE_2D, 0);

	glGenFramebuffers(1, &map->fbo);
	glBindFramebuffer(GL_FRAMEBUFFER, map->fbo);
	glFramebufferTexture2D(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_TEXTURE_2D, map->depth, 0);
	glDrawBuffer(GL_NONE);
	glReadBuffer(GL_NONE);
	if (glCheckFramebufferStatus(GL_FRAMEBUFFER) != GL_FRAMEBUFFER_COMPLETE)
		std::cerr << "shadow map: incomplete framebuffer" << std::endl;
	glBindFramebuffer(GL_FRAMEBUFFER, 0);
}

void	shadow_map_free(t_shadow_map *map)
{
	glDeleteFramebuffers(1, &map->fbo);
	glDeleteTextures(1, &map->depth);
}

void	shadow_map_begin(t_shadow_map *map, const t_sun *sun, glm::vec3 center)
{
	map->center = center;
	map->matrix = sun_matrix(sun, center, SHADOW_MAP_SIZE);
	map->frustum = frustum_from_matrix(map->matrix);

	/* a texture must not be read while it is drawn */
	glActiveTexture(GL_TEXTURE0 + SHADOW_MAP_UNIT);
	glBindTexture(GL_TEXTURE_2D, 0);
	glActiveTexture(GL_TEXTURE0);

	glBindFramebuffer(GL_FRAMEBUFFER, map->fbo);
	glViewport(0, 0, SHADOW_MAP_SIZE, SHADOW_MAP_SIZE);
	glDepthMask(GL_TRUE);
	glDepthFunc(GL_LESS);
	glClear(GL_DEPTH_BUFFER_BIT);
}

void	shadow_map_end()
{
	glBindFramebuffer(GL_FRAMEBUFFER, 0);
}

void	sun_send(const t_shadow_map *map, const t_sun *sun, Shader *shader)
{
	const glm::vec3	direction = sun_direction(sun);

	shader->Use();
	shader->SetFloat4("sunLight", direction.x, direction.y, direction.z, sun->strength);
	shader->SetFloat("ambientLight", sun->ambient);
	shader->SetFloat4("shadowArea", map->center.x, map->center.y, map->center.z,
		sun->shadows ? sun->shadow_distance : 0);
	shader->Setmat4("shadowMatrix", map->matrix);
	shader->SetTexture("shadowMap", map->depth, GL_TEXTURE0 + SHADOW_MAP_UNIT);
	glActiveTexture(GL_TEXTURE0);
}
