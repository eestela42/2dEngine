#version 450 core

#include "bones.glsl"

out vec2 TexCoord;
out vec3 position;
out vec3 normal;
flat out vec4 effect;

uniform mat4 matrix;

void main()
{
	position = on_bone(aPos, 1.0);
	normal = on_bone(aNormal, 0.0);
	TexCoord = aTexCoord;
	effect = bodies[gl_InstanceID].effect;
	gl_Position = matrix * vec4(position, 1.0);
}
