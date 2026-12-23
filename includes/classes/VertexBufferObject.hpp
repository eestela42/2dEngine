#pragma once

#include <vector>
#include <glad/glad.h>
#include <classes/types.hpp>

class VertexBufferObject {
public:
    VertexBufferObject(const t_vbo_data &vertexData);

	void Bind();
	void DeleteBuffers();
private:
    unsigned int index;
};