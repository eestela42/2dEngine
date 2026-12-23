#pragma once

#include <classes/VAO/VertexArrayObject.hpp>
#include <classes/Frustum.hpp>
#include <unordered_map>


class VertexArrayObjectHandler {
public:
	VertexArrayObjectHandler();
	~VertexArrayObjectHandler();

	
	/* The distances of the closest and the furthest parts of what the frustum sees, (0, 0) for nothing */
	glm::vec2 SeenDepths(const t_frustum &frustum, glm::vec3 position, glm::vec3 direction) const;

	/* Only what the frustum sees, with the active shader. Return how many were drawn. */
	int DrawAllElements(const t_frustum &frustum);	// triangles
	int DrawAllArray(const t_frustum &frustum);		// points, for the geometry shader of ChunkRLE

	
	u_int AddVAO(VertexArrayObject*);
	void RemoveVAO(u_int VAO);
private:
	std::unordered_map<u_int, VertexArrayObject*> vaoMap;
	u_int indexCount = 0;
};