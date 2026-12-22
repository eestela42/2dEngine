#version 450 core

in vec2 TexCoord;
in vec3 position;
in vec3 normal;
flat in vec4 effect;

out vec4 FragColor;

uniform sampler2D entityTexture;

#include "dissolve.glsl"
#include "../look.glsl"
#include "../sun.glsl"

void main()
{
	if (is_gone(entityTexture, TexCoord, effect.a))
		discard;

	vec3 color = to_linear(texture(entityTexture, TexCoord).rgb) * sunlight(position, normalize(normal));
	// the flash hides a part of it, and gives its own light
	float flash = min(1.0, max(effect.r, max(effect.g, effect.b)));
	color = color * (1.0 - 0.6 * flash) + 0.6 * effect.rgb;
	FragColor = vec4(add_fog(color, position), 1.0);
}
