#version 450 core

in vec2 TexCoord;
in vec3 position;
in vec3 normal;
flat in vec4 effect;

out vec4 FragColor;

uniform sampler2D entityTexture;
uniform float glow;			// light the entity makes itself

#include "dissolve.glsl"
#include "../sun.glsl"

void main()
{
	if (is_gone(entityTexture, TexCoord, effect.a))
		discard;

	vec3 color = texture(entityTexture, TexCoord).rgb;
	float light = max(glow, sunlight(position, normalize(normal)));
	float flash = max(effect.r, max(effect.g, effect.b));
	vec3 flashColor = flash > 0.0 ? effect.rgb / flash : vec3(0.0);
	FragColor = vec4(mix(color * light, flashColor, flash * 0.6), 1.0);
}
