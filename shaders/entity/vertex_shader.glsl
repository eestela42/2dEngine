#version 450 core

#include "animation.glsl"

out vec2 TexCoord;
out vec3 position;
out vec3 normal;
flat out vec4 effect;

uniform mat4 proj;
uniform mat4 view;

void main()
{
	position = animate(aPos, 1.0);
	normal = animate(aNormal, 0.0);
	TexCoord = aTexCoord;
	effect = iEffect;
	gl_Position = proj * view * vec4(position, 1.0);
}
