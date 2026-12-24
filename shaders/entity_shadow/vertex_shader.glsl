#version 450 core

#include "../entity/instance.glsl"
#include "../entity/animation.glsl"

uniform mat4 matrix;

void main()
{
	load_instance();
	gl_Position = matrix * vec4(animate(splat(aPos), 1.0), 1.0);
}
