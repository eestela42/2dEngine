#version 330 core

layout (location = 0) in vec3 aPos;
layout (location = 1) in vec2 aTexCoord;

out vec2 TexCoord;

out vec3 position;

uniform mat4 model;
uniform mat4 view;
uniform mat4 proj;

void main()
{
	position = (model * vec4(aPos, 1.0)).xyz;
	gl_Position = proj * view * vec4(position, 1.0);
	TexCoord = aTexCoord;
}
