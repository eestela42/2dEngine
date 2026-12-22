#version 450 core

#include "../player/bones.glsl"

out vec2 TexCoord;
flat out float fade;

uniform mat4 matrix;

void main()
{
	TexCoord = aTexCoord;
	fade = 0.0;
	gl_Position = matrix * vec4(on_bone(aPos, 1.0), 1.0);
}
