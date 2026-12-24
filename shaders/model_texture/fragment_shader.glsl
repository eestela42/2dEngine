#version 330 core

in vec2 TexCoord;
in vec3 position;
out vec4 FragColor;

uniform sampler2D ourTexture;
uniform bool useTexture;

#include "../look.glsl"
#include "../sun.glsl"
#include "../flat_normal.glsl"

void main()
{
	vec4 color = useTexture
		? texture(ourTexture, TexCoord)
		: vec4(0.15, 0.15, 0.20, 1.0);
	vec3 lit = to_linear(color.rgb) * sunlight(position, flat_normal(position));
	FragColor = vec4(add_fog(lit, position), color.a);
}
