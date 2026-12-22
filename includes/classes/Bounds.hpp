#ifndef BOUNDS_HPP
#define BOUNDS_HPP

#include <glm/glm.hpp>
#include <cfloat>
#include <vector>

/* A box around something, in the world (y up). By default it holds everything: always drawn. */
struct t_bounds
{
	glm::vec3	min = glm::vec3(-FLT_MAX);
	glm::vec3	max = glm::vec3(FLT_MAX);
};

/*
The chunks store the height in z, their shaders put it in y (aPos.xzy).
*/
inline glm::vec3	chunk_to_world(glm::vec3 p)
{
	return glm::vec3(p.x, p.z, p.y);
}

/* The box around the vertices of a chunk. Any vertex with a Position will do. */
template <class T>
t_bounds	mesh_bounds(const std::vector<T> &vertices)
{
	t_bounds bounds;

	if (vertices.empty())
		return bounds;
	bounds.min = vertices[0].Position;
	bounds.max = vertices[0].Position;
	for (const T &vertex : vertices)
	{
		bounds.min = glm::min(bounds.min, vertex.Position);
		bounds.max = glm::max(bounds.max, vertex.Position);
	}
	bounds.min = chunk_to_world(bounds.min);
	bounds.max = chunk_to_world(bounds.max);
	return bounds;
}

#endif
