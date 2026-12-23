#version 450 core

out vec4 FragColor;

#include "fragment.glsl"
#include "../entity/shade.glsl"

void main()
{
	vec3 color, normal, at;

	if (!read_picture(color, normal, at))
		discard;
	FragColor = vec4(shade(color, at, normal, effect.rgb), 1.0);
}
