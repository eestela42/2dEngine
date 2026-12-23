#version 450 core

in vec2 TexCoord;
in vec3 position;
in vec3 normal;
flat in vec4 effect;

out vec4 FragColor;

uniform sampler2D entityTexture;

#include "dissolve.glsl"
#include "../entity/shade.glsl"

void main()
{
	if (is_gone(entityTexture, TexCoord, effect.a))
		discard;
	FragColor = vec4(shade(texture(entityTexture, TexCoord).rgb, position, normal, effect.rgb), 1.0);
}
