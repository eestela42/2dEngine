#version 450 core

in vec2 TexCoord;
in vec3 position;
in vec3 normal;
flat in vec3 flash;
flat in float clothes;

out vec4 FragColor;

uniform sampler2D entityTexture;

#include "shade.glsl"
#include "clothes.glsl"

// No discard: it would slow everything down, and only the dead dissolve (shaders/ragdoll)
void main()
{
	FragColor = vec4(shade(dress(texture(entityTexture, TexCoord).rgb, clothes), position, normal, flash), 1.0);
}
