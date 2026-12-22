#version 330 core

in vec3 position;
out vec4 FragColor;

#include "../sun.glsl"
#include "../flat_normal.glsl"

void main()
{
	FragColor = vec4(vec3(0.15, 0.15, 0.20) * sunlight(position, flat_normal(position)), 1.0);
}
