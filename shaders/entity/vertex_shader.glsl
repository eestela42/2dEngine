#version 450 core

#include "instance.glsl"
#include "animation.glsl"

out vec2 TexCoord;
out vec3 position;
out vec3 normal;
flat out vec3 flash;
flat out float clothes;

uniform mat4 matrix;

void main()
{
	load_instance();
	position = animate(splat(aPos), 1.0);
	normal = animate(aNormal, 0.0);
	TexCoord = aTexCoord;
	flash = iFlash;
	clothes = iClothes;
	gl_Position = matrix * vec4(position, 1.0);
}
