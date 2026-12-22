#include <classes/Game/Frustum.hpp>

/*
A point is on the screen when -w <= x, y, z <= w once multiplied by the matrix.
Each of these 6 comparisons is a plane, made of two rows of the matrix.
*/
t_frustum	frustum_from_matrix(const glm::mat4 &matrix)
{
	const glm::mat4	rows = glm::transpose(matrix);
	t_frustum		frustum;

	for (int i = 0; i < 3; i++)
	{
		frustum.planes[2 * i] = rows[3] + rows[i];
		frustum.planes[2 * i + 1] = rows[3] - rows[i];
	}
	/* a normal of length 1: w is then in blocks, to compare with a radius */
	for (glm::vec4 &plane : frustum.planes)
		plane /= glm::length(glm::vec3(plane));
	return frustum;
}
