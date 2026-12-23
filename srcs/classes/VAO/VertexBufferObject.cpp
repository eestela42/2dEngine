#include <classes/VertexBufferObject.hpp>
#include <iostream>

VertexBufferObject::VertexBufferObject(const t_vbo_data &vertexData){
    glGenBuffers(1, &index);
    glBindBuffer(GL_ARRAY_BUFFER, index);
    glBufferData(GL_ARRAY_BUFFER, vertexData.size, vertexData.data, GL_STATIC_DRAW);
}

void VertexBufferObject::Bind() {
	glBindBuffer(GL_ARRAY_BUFFER, index);
}

void VertexBufferObject::DeleteBuffers() {
	glDeleteBuffers(1, &index);
}

