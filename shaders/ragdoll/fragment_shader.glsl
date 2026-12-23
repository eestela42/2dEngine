#version 450 core

in vec2 TexCoord;
in vec3 position;
in vec3 normal;
flat in vec4 effect;

out vec4 FragColor;

uniform sampler2D entityTexture;

#include "dissolve.glsl"
#include "../entity/shade.glsl"
#include "../entity/camp.glsl"

void main()
{
	if (is_gone(entityTexture, TexCoord, effect.a))
		discard;
	FragColor = vec4(shade(camp_color(texture(entityTexture, TexCoord).rgb, effect.x), position, normal, vec3(0.0)), 1.0);
}
