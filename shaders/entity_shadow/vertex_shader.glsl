#version 450 core

#include "../entity/instance.glsl"
#include "../entity/animation.glsl"

out vec2 TexCoord;
flat out float fade;

uniform mat4 matrix;

void main()
{
	load_instance();
	TexCoord = aTexCoord;
	fade = iEffect.a;
	gl_Position = matrix * vec4(animate(aPos, 1.0), 1.0);
}
