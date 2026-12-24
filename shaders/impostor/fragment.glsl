/*
A pixel of a picture: where the model was there. Shared with shaders/impostor_shadow.
*/
in vec2 texel;
in vec3 position;
flat in vec4 cell;
flat in vec4 towards;
flat in vec3 flash;
flat in float clothes;
flat in vec4 leaning;

// the real depth: the models go through each other and into the ground like the full ones
layout (depth_greater) out float gl_FragDepth;

uniform sampler2D pictureColor;		// a: 0 where there is nothing
uniform sampler2D pictureShape;		// normal, then how far in front of the square
uniform mat4 matrix;

#include "size.glsl"
#include "lean.glsl"

// false when there is nothing to draw. color, normal: of the material. at: the point in the world
bool read_picture(out vec3 color, out vec3 normal, out vec3 at)
{
	ivec2 inside = clamp(ivec2(texel), ivec2(0), ivec2(IMPOSTOR_CELL - 1));
	ivec2 place = ivec2(cell.xy) + inside;
	vec4 read = texelFetch(pictureColor, place, 0);

	if (read.a < 0.5)
		return false;
	vec4 surface = texelFetch(pictureShape, place, 0) * 2.0 - 1.0;
	color = read.rgb;
	normal = vec3(cell.z * surface.x + cell.w * surface.z, surface.y, cell.z * surface.z - cell.w * surface.x);
	normal = turn_around(normal, leaning.xy, leaning.z, leaning.w);
	at = position + towards.xyz * surface.w;
	vec4 clip = matrix * vec4(at, 1.0);
	gl_FragDepth = max(clip.z / clip.w * 0.5 + 0.5, gl_FragCoord.z);
	return true;
}
