#include <classes/Game/Sun.hpp>

#include <glm/gtc/matrix_transform.hpp>
#include <algorithm>
#include <cmath>

static float	sun_elevation(const t_sun *sun)
{
	return glm::radians(glm::clamp(sun->elevation, SUN_MIN_ELEVATION, 90.0f));
}

glm::vec3	sun_direction(const t_sun *sun)
{
	const float	azimuth = glm::radians(sun->azimuth);
	const float	elevation = sun_elevation(sun);

	return glm::vec3(std::cos(azimuth) * std::cos(elevation), std::sin(elevation),
		std::sin(azimuth) * std::cos(elevation));
}

float	viewer_spread(const glm::mat4 &projection)
{
	return glm::length(glm::vec2(1 / projection[0][0], 1 / projection[1][1]));
}

/*
The map of everything in a sphere, and of what can shade it.
The view moves by whole pixels, or the edges of the shadows would tremble when the camera moves.
*/
static t_sun_map	sphere_map(const t_sun *sun, glm::vec3 center, float radius, int map_size)
{
	const glm::vec3	direction = sun_direction(sun);
	/* any vector works, unless the sun is right along it */
	const glm::vec3	up = direction.y > 0.99f ? glm::vec3(0, 0, 1) : glm::vec3(0, 1, 0);
	const glm::mat4	view = glm::lookAt(glm::vec3(0), -direction, up);
	/* how far towards the sun the highest block can be and still shade the sphere */
	const float		reach = SUN_HIGHEST_BLOCK / std::sin(sun_elevation(sun));
	t_sun_map		map;

	map.pixel = 2 * radius / map_size;
	const glm::vec3	middle = glm::vec3(view * glm::vec4(center, 1));
	const float		x = std::floor(middle.x / map.pixel) * map.pixel;
	const float		y = std::floor(middle.y / map.pixel) * map.pixel;
	const float		depth = -middle.z;

	map.matrix = glm::ortho(x - radius, x + radius, y - radius, y + radius,
		depth - radius - reach, depth + radius) * view;
	map.frustum = frustum_from_matrix(map.matrix);
	return map;
}

/*
Up or down to the next power of sqrt(2). The size of the maps depends on near and far:
it changes once in a while instead of at each frame, for the same reason as above.
*/
static float	round_distance(float distance, float (*round)(float))
{
	return std::exp2(round(std::log2(distance) * 2) / 2);
}

void	sun_maps(const t_sun *sun, const t_viewer *viewer, int map_size, t_sun_map maps[SUN_MAPS])
{
	const float	limit = sun->shadow_distance > 0 ? sun->shadow_distance : viewer->far;
	const float	first = round_distance(std::max(viewer->near, SUN_FIRST_SLICE), std::floor);
	const float	last = round_distance(std::max(std::min(viewer->far, limit), first * 1.1f), std::ceil);
	const float	k = viewer->spread;
	/* what is closer than the first distance belongs to the first slice */
	float		near = viewer->near < SUN_FIRST_SLICE ? 0 : first;

	for (int i = 0; i < SUN_MAPS; i++)
	{
		/* each slice is as many times longer than the one before: things look smaller at the same pace */
		const float	far = first * std::pow(last / first, (i + 1) / (float)SUN_MAPS);
		/* the smallest sphere around the slice: at the same distance from its front and back corners */
		const float	center = std::min((near + far) * (1 + k * k) / 2, far);
		const float	radius = std::sqrt((far - center) * (far - center) + k * k * far * far);

		/* 8 pixels more on each side: the view moves by a pixel, and sun.glsl reads around the point */
		maps[i] = sphere_map(sun, viewer->position + viewer->direction * center,
			radius / (1 - 16.0f / map_size), map_size);
		near = far;
	}
}
