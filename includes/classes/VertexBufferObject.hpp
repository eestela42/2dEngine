#pragma once

#include <vector>
#include <glad/glad.h>
#include <classes/types.hpp>

class VertexBufferObject {
public:
    VertexBufferObject(t_vbo_data& vertexData);

	void Bind();
	void DeleteBuffers();
    int GetSize() const;
private:
    unsigned int index;
    int verticesSize;
};