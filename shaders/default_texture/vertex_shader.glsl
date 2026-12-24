#version 450 core

layout (location = 0) in vec3 aPos;
layout (location = 1) in int light;
layout (location = 2) in vec2 aTexCoord;
layout (location = 3) in int type;


out vec3 position;

uniform mat4 matrix;

void main()
{
	// Chunk data stores height in Z; render it as Y-up.
	position = aPos.xzy;
    gl_Position = matrix * vec4(position, 1.0);
}
