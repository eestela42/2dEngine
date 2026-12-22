#ifndef FRUSTUM_HPP
#define FRUSTUM_HPP

#include <glm/glm.hpp>

#include <classes/Bounds.hpp>

/*
What the camera sees: the space between 6 planes.
Something entirely behind one of them is not on the screen, there is no need to draw it.

	const t_frustum frustum = frustum_from_matrix(proj * view);
	if (frustum_sees_box(&frustum, &vao->bounds))
		draw it

The answer can be "yes" for something just outside of a corner of the screen,
it is never "no" for something visible.
*/
typedef struct s_frustum
{
	glm::vec4	planes[6];		// xyz: normal, towards the inside. w: distance
}	t_frustum;

t_frustum	frustum_from_matrix(const glm::mat4 &matrix);

inline bool	frustum_sees_box(const t_frustum *frustum, const t_bounds *box)
{
	for (const glm::vec4 &plane : frustum->planes)
	{
		/* the corner the furthest inside: if it is behind the plane, they all are */
		const glm::vec3 corner(
			plane.x > 0 ? box->max.x : box->min.x,
			plane.y > 0 ? box->max.y : box->min.y,
			plane.z > 0 ? box->max.z : box->min.z);
		if (glm::dot(glm::vec3(plane), corner) + plane.w < 0)
			return false;
	}
	return true;
}

/* The closest and the furthest parts of a box, along a direction (of length 1) */
inline glm::vec2	box_depths(const t_bounds *box, glm::vec3 position, glm::vec3 direction)
{
	const float	center = glm::dot((box->min + box->max) * 0.5f - position, direction);
	const float	half = glm::dot((box->max - box->min) * 0.5f, glm::abs(direction));

	return glm::vec2(center - half, center + half);
}

inline bool	frustum_sees_sphere(const t_frustum *frustum, glm::vec3 center, float radius)
{
	for (const glm::vec4 &plane : frustum->planes)
		if (glm::dot(glm::vec3(plane), center) + plane.w < -radius)
			return false;
	return true;
}

#endif
