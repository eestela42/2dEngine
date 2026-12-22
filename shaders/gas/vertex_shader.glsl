#version 450 core

layout (location = 0) in vec4 iBall;
layout (location = 1) in vec4 iColor;
layout (location = 2) in vec4 iShape;

/* A cube around each ball, see s_gas_look in Gas.hpp */

out vec3 position;
flat out vec4 ball;
flat out vec4 color;
flat out vec4 shape;
flat out float sunHere;

uniform mat4 matrix;

#include "../sun.glsl"

void main()
{
	// the 14 corners of a strip of triangles that makes a cube
	int corner = 1 << gl_VertexID;
	vec3 cube = vec3((0x287a & corner) != 0, (0x02af & corner) != 0, (0x31e3 & corner) != 0) * 2.0 - 1.0;

	position = iBall.xyz + cube * iBall.w;
	ball = iBall;
	color = iColor;
	shape = iShape;
	// one shadow for the whole ball: it is soft anyway
	sunHere = sunLight.w * sun_visible(iBall.xyz, sunLight.xyz, 1.0);
	gl_Position = matrix * vec4(position, 1.0);
}
