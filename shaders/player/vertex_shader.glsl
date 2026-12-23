#version 450 core

#include "bones.glsl"

out vec2 TexCoord;
out vec3 position;
out vec3 normal;
flat out vec3 flash;
flat out float clothes;

uniform mat4 matrix;

void main()
{
	position = on_bone(aPos, 1.0);
	normal = on_bone(aNormal, 0.0);
	TexCoord = aTexCoord;
	flash = vec3(0.0);
	clothes = 0.0;
	gl_Position = matrix * vec4(position, 1.0);
}
