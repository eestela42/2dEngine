#pragma once

#include <classes/VAO/VertexArrayObject.hpp>
#include <classes/Game/Frustum.hpp>
#include <unordered_map>

#include <glm/gtc/matrix_transform.hpp>
#include <glm/gtc/type_ptr.hpp>
#include <glm/gtc/quaternion.hpp>
#include <glm/gtx/quaternion.hpp>

class VertexArrayObjectHandler {
public:
	VertexArrayObjectHandler();
	~VertexArrayObjectHandler();

	void Draw(u_int type);
	void DrawElements();
	void DrawArray();
	
	/* The distances of the closest and the furthest parts of what the frustum sees, (0, 0) for nothing */
	glm::vec2 SeenDepths(const t_frustum &frustum, glm::vec3 position, glm::vec3 direction) const;

	/* Only what the frustum sees, with the active shader. Return how many were drawn. */
	int DrawAll(u_int type, const t_frustum &frustum);
	int DrawAllElements(const t_frustum &frustum);
	int DrawAllArray(const t_frustum &frustum);

	VertexArrayObject *GetVAO(u_int VAO);
	
	u_int AddVAO(VertexArrayObject*);
	void RemoveVAO(u_int VAO);
	void Bind(u_int VAO);
	void Unbind();
private:
	std::unordered_map<u_int, VertexArrayObject*> vaoMap;
	u_int activeVAO = 0;
	u_int indexCount = 0;
};