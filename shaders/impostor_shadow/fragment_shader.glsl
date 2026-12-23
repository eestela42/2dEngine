#version 450 core

// Only the depth is kept

#include "../impostor/fragment.glsl"

void main()
{
	vec3 color, normal, at;

	if (!read_picture(color, normal, at))
		discard;
}
