#version 330 core

in vec2 TexCoord;
in vec3 position;
out vec4 FragColor;

uniform sampler2D ourTexture;
uniform bool useTexture;

#include "../sun.glsl"
#include "../flat_normal.glsl"

void main()
{
	vec4 color = useTexture
		? texture(ourTexture, TexCoord)
		: vec4(0.15, 0.15, 0.20, 1.0);
	FragColor = vec4(color.rgb * sunlight(position, flat_normal(position)), color.a);
}
