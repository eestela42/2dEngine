#pragma once

#include <iostream>
#include <glad/glad.h>
#include <vector>
#include <glm/glm.hpp>
#include <glm/gtc/matrix_transform.hpp>
#include <glm/gtc/type_ptr.hpp>

#include <classes/ElementBufferObject.hpp>
#include <classes/VertexBufferObject.hpp>
#include <classes/Shader.hpp>
#include <classes/types.hpp>

class VertexArrayObject {
public:
    VertexArrayObject(VertexBufferObject *VBO, ElementBufferObject *EBO, Shader *shader);
	
    void Bind();
    void Unbind();
	unsigned int GetVAO();
	size_t GetIndicesSize();
	t_bounds bounds;	// not drawn when the camera does not see this box

	~VertexArrayObject();
private:
    unsigned int VAO;
    VertexBufferObject *VBO;
    ElementBufferObject *EBO;
	Shader *shader;
	size_t indicesSize;
    int totalStride = 0;

	void AddVertexAttributes(std::vector<t_vertexAttribute> &vertexAttributes);
};