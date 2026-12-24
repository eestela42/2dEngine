#version 450 core

#include "../player/bones.glsl"

uniform mat4 matrix;

void main()
{
	gl_Position = matrix * vec4(on_bone(aPos, 1.0), 1.0);
}
