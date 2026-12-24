#include <classes/Game/ShadowMap.hpp>

#include <iostream>

void	shadow_maps_create(t_shadow_maps *shadows, int size)
{
	*shadows = t_shadow_maps();
	shadows->size = size;
	glGenTextures(1, &shadows->texture);
	glBindTexture(GL_TEXTURE_2D_ARRAY, shadows->texture);
	glTexImage3D(GL_TEXTURE_2D_ARRAY, 0, GL_DEPTH_COMPONENT32F, size, size, SUN_MAPS, 0,
		GL_DEPTH_COMPONENT, GL_FLOAT, nullptr);
	/* the texture answers "is it lit" (sampler2DArrayShadow) instead of the depth, smoothed over 4 pixels */
	glTexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_COMPARE_MODE, GL_COMPARE_REF_TO_TEXTURE);
	glTexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_COMPARE_FUNC, GL_LEQUAL);
	glTexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
	glTexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
	glTexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
	glTexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
	glBindTexture(GL_TEXTURE_2D_ARRAY, 0);

	glGenFramebuffers(1, &shadows->fbo);
	glBindFramebuffer(GL_FRAMEBUFFER, shadows->fbo);
	glFramebufferTextureLayer(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, shadows->texture, 0, 0);
	glDrawBuffer(GL_NONE);
	glReadBuffer(GL_NONE);
	if (glCheckFramebufferStatus(GL_FRAMEBUFFER) != GL_FRAMEBUFFER_COMPLETE)
		std::cerr << "shadow maps: incomplete framebuffer" << std::endl;
	glBindFramebuffer(GL_FRAMEBUFFER, 0);
}

void	shadow_maps_free(t_shadow_maps *shadows)
{
	glDeleteFramebuffers(1, &shadows->fbo);
	glDeleteTextures(1, &shadows->texture);
}

void	shadow_maps_update(t_shadow_maps *shadows, const t_sun *sun, const t_viewer *viewer)
{
	shadows->camera = viewer->position;
	sun_maps(sun, viewer, shadows->size, shadows->maps);
}

void	shadow_map_begin(t_shadow_maps *shadows, int i)
{
	/* a texture must not be read while it is drawn */
	glActiveTexture(GL_TEXTURE0 + SHADOW_MAP_UNIT);
	glBindTexture(GL_TEXTURE_2D_ARRAY, 0);
	glActiveTexture(GL_TEXTURE0);

	glBindFramebuffer(GL_FRAMEBUFFER, shadows->fbo);
	glFramebufferTextureLayer(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, shadows->texture, 0, i);
	glViewport(0, 0, shadows->size, shadows->size);
	glDepthMask(GL_TRUE);
	glDepthFunc(GL_LESS);
	glClear(GL_DEPTH_BUFFER_BIT);
}

void	shadow_map_end()
{
	glBindFramebuffer(GL_FRAMEBUFFER, 0);
}

void	sun_send(const t_shadow_maps *shadows, const t_sun *sun, Shader *shader)
{
	const glm::vec3	direction = sun_direction(sun);

	shader->Use();
	shader->SetFloat4("sunLight", direction.x, direction.y, direction.z, sun->strength);
	shader->SetFloat("ambientLight", sun->ambient);
	shader->SetFloat4("sunColor", sun->color.r, sun->color.g, sun->color.b, 0);
	shader->SetFloat4("skyColor", sun->sky_color.r, sun->sky_color.g, sun->sky_color.b, 0);
	shader->SetBool("shadowsOn", sun->shadows);
	shader->SetFloat4("shadowLimit", shadows->camera.x, shadows->camera.y, shadows->camera.z, sun->shadow_distance);
	for (int i = 0; i < SUN_MAPS; i++)
	{
		const std::string index = "[" + std::to_string(i) + "]";

		shader->Setmat4("shadowMatrix" + index, shadows->maps[i].matrix);
		shader->SetFloat("shadowPixel" + index, shadows->maps[i].pixel);
	}
	shader->SetInt("shadowMaps", SHADOW_MAP_UNIT);
	glActiveTexture(GL_TEXTURE0 + SHADOW_MAP_UNIT);
	glBindTexture(GL_TEXTURE_2D_ARRAY, shadows->texture);
	glActiveTexture(GL_TEXTURE0);
}
