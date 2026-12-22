#ifndef SUN_HPP
#define SUN_HPP

#include <glm/glm.hpp>

/*
The sun: a light so far away that it comes from the same direction everywhere.
Its shadows come from a shadow map: the depth of the scene seen from the sun.
A point with something closer to the sun in front of it is in the shadow.

Only the maths are here (no OpenGL), the map is in ShadowMap.hpp
and the light of a pixel in shaders/sun.glsl.
*/
#define SUN_MIN_ELEVATION	5.0f	// degrees: lower, the shadows would never end
#define SUN_HIGHEST_BLOCK	256.0f	// what is up to this height casts a shadow

typedef struct s_sun
{
	float	azimuth = 35;			// degrees, around the vertical axis
	float	elevation = 50;			// degrees above the horizon, 90: noon
	float	strength = 0.8f;
	float	ambient = 0.4f;			// what the shadows still receive
	bool	shadows = true;
	float	shadow_distance = 60;	// blocks around the player: smaller is sharper
}	t_sun;

/* from the ground towards the sun, length 1 */
glm::vec3	sun_direction(const t_sun *sun);

/*
The view of the sun: everything at less than shadow_distance from the center, and what can shade it.
map_size is the size of the shadow map in pixels: the view moves by whole pixels,
or the edges of the shadows would tremble when the player walks.
*/
glm::mat4	sun_matrix(const t_sun *sun, glm::vec3 center, int map_size);

#endif
