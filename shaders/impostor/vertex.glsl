/*
A square that faces the view, with the closest picture of the model. Shared with shaders/impostor_shadow.
Its 4 corners have no buffer: gl_VertexID says which one it is.
*/
#include "../entity/instance.glsl"
#include "grid.glsl"
#include "lean.glsl"

out vec2 texel;					// in the pictures
out vec3 position;				// on the square, which goes through the middle of the model
flat out vec4 cell;				// first texel, then cosinus and sinus of what turns a normal of the picture
flat out vec4 towards;			// the view, as long as the radius
flat out vec3 flash;
flat out float clothes;
flat out vec4 leaning;			// the axis that a body falls around (x, z), then cosinus and sinus. See lean.glsl

uniform usampler2D pictureEdges;	// the part of each picture that is not empty
uniform mat4 matrix;
uniform vec4 eye;				// w 1: where the view is. w 0: it is infinitely far in this direction

void main()
{
	load_instance();
	leaning = vec4(cos(iPlace.w), -sin(iPlace.w), cos(iLean), sin(iLean));
	vec3 feet = iPlace.xyz + vec3(0.0, LYING_HEIGHT * iAnim.z * abs(leaning.w), 0.0);
	vec3 seen = feet * eye.w + turn_around(eye.xyz - feet * eye.w, leaning.xy, leaning.z, -leaning.w);
	vec3 middle = feet + vec3(0.0, shape.x * iAnim.z, 0.0);
	float radius = shape.y * iAnim.z;
	vec3 from = normalize(seen - middle * eye.w);
	vec3 right, up;
	picture_sides(from, right, up);

	float turn = atan(-right.z, right.x);
	float step = 4.0 * QUARTER_TURN / float(IMPOSTOR_TURNS);
	float nearest = round((turn - iPlace.w) / step);
	float height = round(clamp(asin(clamp(from.y, 0.0, 1.0)) / QUARTER_TURN, 0.0, 1.0) * float(IMPOSTOR_HEIGHTS - 1));
	float swing = round((sin(iAnim.x) * iAnim.y * 0.5 + 0.5) * float(IMPOSTOR_SWINGS - 1));
	float turned = turn - nearest * step;

	vec2 picture = vec2(mod(nearest, float(IMPOSTOR_TURNS)), height * float(IMPOSTOR_SWINGS) + swing);

	cell = vec4(picture * float(IMPOSTOR_CELL), cos(turned), sin(turned));
	towards = vec4(turn_around(from * radius, leaning.xy, leaning.z, leaning.w), 0.0);
	flash = iFlash;
	clothes = iClothes;

	vec4 edges = vec4(texelFetch(pictureEdges, ivec2(picture), 0));
	texel = mix(edges.xy, edges.zw, vec2(gl_VertexID & 1, gl_VertexID >> 1));
	vec2 corner = texel * 2.0 / float(IMPOSTOR_CELL) - 1.0;
	position = middle + (right * corner.x + up * corner.y) * radius;
	position = feet + turn_around(position - feet, leaning.xy, leaning.z, leaning.w);
	gl_Position = matrix * vec4(position, 1.0);
	// the depth of the front of the model: the fragment shader can only push it further (depth_greater)
	vec4 front = matrix * vec4(position + towards.xyz, 1.0);
	gl_Position.z = front.z / front.w * gl_Position.w;
}
