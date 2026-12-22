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

glm::mat4	sun_matrix(const t_sun *sun, glm::vec3 center, int map_size)
{
	const glm::vec3	direction = sun_direction(sun);
	/* any vector works, unless the sun is right along it */
	const glm::vec3	up = direction.y > 0.99f ? glm::vec3(0, 0, 1) : glm::vec3(0, 1, 0);
	const glm::mat4	view = glm::lookAt(glm::vec3(0), -direction, up);
	const float		radius = sun->shadow_distance;
	const float		pixel = 2 * radius / map_size;
	/* how far towards the sun the highest block can be and still shade the area */
	const float		reach = SUN_HIGHEST_BLOCK / std::sin(sun_elevation(sun));

	const glm::vec3	middle = glm::vec3(view * glm::vec4(center, 1));
	const float		x = std::floor(middle.x / pixel) * pixel;
	const float		y = std::floor(middle.y / pixel) * pixel;
	const float		depth = -middle.z;

	return glm::ortho(x - radius, x + radius, y - radius, y + radius,
		depth - radius - reach, depth + radius) * view;
}
