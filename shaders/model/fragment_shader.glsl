#version 330 core

in vec3 position;
out vec4 FragColor;

#include "../look.glsl"
#include "../sun.glsl"
#include "../flat_normal.glsl"

void main()
{
	vec3 color = to_linear(vec3(0.15, 0.15, 0.20)) * sunlight(position, flat_normal(position));
	FragColor = vec4(add_fog(color, position), 1.0);
}
