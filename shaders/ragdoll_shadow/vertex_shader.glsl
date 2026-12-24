#version 450 core

#include "../ragdoll/bones.glsl"

out vec2 TexCoord;
flat out float fade;

uniform mat4 matrix;

void main()
{
	TexCoord = aTexCoord;
	fade = bodies[gl_InstanceID].effect.w;
	gl_Position = matrix * vec4(on_bone(aPos, 1.0), 1.0);
}
