#ifndef SHADOW_MAP_HPP
#define SHADOW_MAP_HPP

#include <glad/glad.h>
#include <glm/glm.hpp>
#include <classes/Game/Sun.hpp>
#include <classes/Shader.hpp>

#define SHADOW_MAP_SIZE		4096	// pixels. 4 maps of 4096 take 256 MB on the GPU, of 2048: 64 MB
#define SHADOW_MAP_UNIT		3		// texture unit kept for them: 0 to 2 are used by the models

/*
Each frame:
	shadow_maps_update(&shadows, &sun, &viewer);
	for each map i
		shadow_map_begin(&shadows, i);
		draw everything that casts a shadow, with shadows.maps[i].matrix and .frustum
	shadow_map_end();
	then for each shader that includes sun.glsl: sun_send(&shadows, &sun, shader);
*/
typedef struct s_shadow_maps
{
	GLuint		fbo;
	GLuint		texture;			// one layer per map
	glm::vec3	camera;
	t_sun_map	maps[SUN_MAPS];		// from the closest to the furthest
}	t_shadow_maps;

void	shadow_maps_create(t_shadow_maps *shadows);
void	shadow_maps_free(t_shadow_maps *shadows);
void	shadow_maps_update(t_shadow_maps *shadows, const t_sun *sun, const t_viewer *viewer);
void	shadow_map_begin(t_shadow_maps *shadows, int i);
void	shadow_map_end();

/* Give the sun and its shadows to a shader. It becomes the active one. */
void	sun_send(const t_shadow_maps *shadows, const t_sun *sun, Shader *shader);

#endif
