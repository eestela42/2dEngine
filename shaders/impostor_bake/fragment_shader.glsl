#version 450 core

in vec2 TexCoord;
in vec3 normal;
in float front;

layout (location = 0) out vec4 color;
layout (location = 1) out vec4 surface;

uniform sampler2D entityTexture;

void main()
{
	color = vec4(texture(entityTexture, TexCoord).rgb, 1.0);
	surface = vec4(normalize(normal), front) * 0.5 + 0.5;
}
