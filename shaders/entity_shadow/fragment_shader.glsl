#version 450 core

// Only the depth is kept

in vec2 TexCoord;
flat in float fade;

uniform sampler2D entityTexture;

#include "../entity/dissolve.glsl"

void main()
{
	if (is_gone(entityTexture, TexCoord, fade))
		discard;
}
