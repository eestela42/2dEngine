#ifndef SHADOW_MAP_HPP
#define SHADOW_MAP_HPP

#include <glad/glad.h>
#include <glm/glm.hpp>
#include <classes/Game/Frustum.hpp>
#include <classes/Game/Sun.hpp>
#include <classes/Shader.hpp>

#define SHADOW_MAP_SIZE		4096
#define SHADOW_MAP_UNIT		3		// texture unit kept for it: 0 to 2 are used by the models

/*
Each frame:
	shadow_map_begin(&map, &sun, center);
	draw everything that casts a shadow, with map.matrix and map.frustum
	shadow_map_end();
	then for each shader that includes sun.glsl: sun_send(&map, &sun, shader);
*/
typedef struct s_shadow_map
{
	GLuint		fbo;
	GLuint		depth;
	glm::vec3	center;
	glm::mat4	matrix;			// from the world to the map
	t_frustum	frustum;		// what the sun sees
}	t_shadow_map;

void	shadow_map_create(t_shadow_map *map);
void	shadow_map_free(t_shadow_map *map);
void	shadow_map_begin(t_shadow_map *map, const t_sun *sun, glm::vec3 center);
void	shadow_map_end();

/* Give the sun and its shadows to a shader. It becomes the active one. */
void	sun_send(const t_shadow_map *map, const t_sun *sun, Shader *shader);

#endif
