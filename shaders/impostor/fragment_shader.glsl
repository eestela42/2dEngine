#version 450 core

out vec4 FragColor;

#include "fragment.glsl"
#include "../entity/shade.glsl"
#include "../entity/camp.glsl"

void main()
{
	vec3 color, normal, at;

	if (!read_picture(color, normal, at))
		discard;
	FragColor = vec4(shade(camp_color(color, camp), at, normal, flash), 1.0);
}
