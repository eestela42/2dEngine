#version 450 core

// The model in one cell of the grid of pictures, seen from far away

vec4 iPlace = vec4(0.0);
vec4 iAnim;
float iRaise = 0.0;
float iLean = 0.0;

#include "../impostor/grid.glsl"

out vec2 TexCoord;
out vec3 normal;
out float front;		// of the middle, 1 for the radius

uniform vec4 from;		// where it is seen from. w: how far the limbs are in their step, -1 to 1

void main()
{
	iAnim = vec4(QUARTER_TURN, from.w, 1.0, 0.0);
	vec3 right, up;
	picture_sides(from.xyz, right, up);
	vec3 place = (animate(aPos, 1.0) - vec3(0.0, shape.x, 0.0)) / shape.y;

	front = dot(place, from.xyz);
	normal = animate(aNormal, 0.0);
	TexCoord = aTexCoord;
	gl_Position = vec4(dot(place, right), dot(place, up), -front, 1.0);
}
