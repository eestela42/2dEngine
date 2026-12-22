#ifndef SUN_HPP
#define SUN_HPP

#include <glm/glm.hpp>
#include <classes/Game/Frustum.hpp>

/*
The sun: a light so far away that it comes from the same direction everywhere.
Its shadows come from shadow maps: the depth of the scene seen from the sun.
A point with something closer to the sun in front of it is in the shadow.

What the camera sees is cut in SUN_MAPS slices, from the closest to the furthest, with one map each:
the same number of pixels for the few blocks in front of the camera and for the whole horizon.

Only the maths are here (no OpenGL), the maps are drawn with ShadowMap.hpp
and the light of a pixel is in shaders/sun.glsl.
*/
#define SUN_MAPS			4		// the same in shaders/sun.glsl
#define SUN_MIN_ELEVATION	5.0f	// degrees: lower, the shadows would never end
#define SUN_HIGHEST_BLOCK	256.0f	// what is up to this height casts a shadow
#define SUN_FIRST_SLICE		4.0f	// blocks: closer, the first map is always sharp enough

typedef struct s_sun
{
	float	azimuth = 215;			// degrees, around the vertical axis
	float	elevation = 34;			// degrees above the horizon, 90: noon
	float	strength = 1.9f;
	float	ambient = 0.75f;		// what the shadows still receive, from the sky
	glm::vec3	color = glm::vec3(1.0f, 0.90f, 0.78f);
	glm::vec3	sky_color = glm::vec3(0.55f, 0.66f, 0.80f);
	bool	shadows = true;
	float	shadow_distance = 0;	// blocks from the camera, 0: everything it sees
}	t_sun;

/* The camera, and how far from it are the things it sees */
typedef struct s_viewer
{
	glm::vec3	position;
	glm::vec3	direction;		// length 1
	float		spread;			// half diagonal of the screen, at a distance of 1
	float		near;			// along the direction
	float		far;
}	t_viewer;

typedef struct s_sun_map
{
	glm::mat4	matrix;			// from the world to the map
	t_frustum	frustum;		// what can cast a shadow in it
	float		pixel;			// size of one of its pixels, in blocks
}	t_sun_map;

/* from the ground towards the sun, length 1 */
glm::vec3	sun_direction(const t_sun *sun);

/* spread of a camera, from its projection matrix */
float		viewer_spread(const glm::mat4 &projection);

/* The maps for what the viewer sees. map_size: their size in pixels */
void		sun_maps(const t_sun *sun, const t_viewer *viewer, int map_size, t_sun_map maps[SUN_MAPS]);

#endif
