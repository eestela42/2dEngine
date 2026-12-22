#version 450 core

in vec2 TexCoord;
in float light;
flat in vec4 effect;

out vec4 FragColor;

uniform sampler2D entityTexture;

// same value for a whole texel, so things dissolve pixel by pixel
float noise(vec2 texel)
{
	return fract(sin(dot(texel, vec2(12.9898, 78.233))) * 43758.5453);
}

void main()
{
	vec4 color = texture(entityTexture, TexCoord);
	vec2 texel = floor(TexCoord * vec2(textureSize(entityTexture, 0)));

	if (color.a < 0.5 || noise(texel) < effect.a)
		discard;

	float flash = max(effect.r, max(effect.g, effect.b));
	vec3 flashColor = flash > 0.0 ? effect.rgb / flash : vec3(0.0);
	FragColor = vec4(mix(color.rgb * light, flashColor, flash * 0.6), 1.0);
}
