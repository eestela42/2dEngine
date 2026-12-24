#version 450 core

// Only the depth is kept, where the body is not gone

in vec2 TexCoord;
flat in float fade;

uniform sampler2D entityTexture;

#include "../ragdoll/dissolve.glsl"

void main()
{
	if (is_gone(entityTexture, TexCoord, fade))
		discard;
}
