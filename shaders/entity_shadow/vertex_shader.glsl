#version 450 core

#include "../entity/animation.glsl"

out vec2 TexCoord;
flat out float fade;

uniform mat4 proj;
uniform mat4 view;

void main()
{
	TexCoord = aTexCoord;
	fade = iEffect.a;
	gl_Position = proj * view * vec4(animate(aPos, 1.0), 1.0);
}
