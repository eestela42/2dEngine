/*
A square that faces the view, with the closest picture of the model. Shared with shaders/impostor_shadow.
Its 4 corners have no buffer: gl_VertexID says which one it is.
*/
#include "../entity/instance.glsl"
#include "grid.glsl"

out vec2 texel;					// in the pictures
out vec3 position;				// on the square, which goes through the middle of the model
flat out vec4 cell;				// first texel, then cosinus and sinus of what turns a normal of the picture
flat out vec4 towards;			// the view, as long as the radius
flat out vec4 effect;

uniform mat4 matrix;
uniform vec4 eye;				// w 1: where the view is. w 0: it is infinitely far in this direction

void main()
{
	load_instance();
	vec3 middle = iPlace.xyz + vec3(0.0, shape.x * iAnim.z, 0.0);
	float radius = shape.y * iAnim.z;
	vec3 from = normalize(eye.xyz - middle * eye.w);
	vec3 right, up;
	picture_sides(from, right, up);

	float turn = atan(-right.z, right.x);
	float step = 4.0 * QUARTER_TURN / float(IMPOSTOR_TURNS);
	float nearest = round((turn - iPlace.w) / step);
	float height = round(clamp(asin(clamp(from.y, 0.0, 1.0)) / QUARTER_TURN, 0.0, 1.0) * float(IMPOSTOR_HEIGHTS - 1));
	float swing = round((sin(iAnim.x) * iAnim.y * 0.5 + 0.5) * float(IMPOSTOR_SWINGS - 1));
	float turned = turn - nearest * step;

	cell = vec4(vec2(mod(nearest, float(IMPOSTOR_TURNS)), height * float(IMPOSTOR_SWINGS) + swing) * float(IMPOSTOR_CELL),
		cos(turned), sin(turned));
	towards = vec4(from * radius, 0.0);
	effect = iEffect;

	vec2 corner = vec2(gl_VertexID & 1, gl_VertexID >> 1);
	texel = corner * float(IMPOSTOR_CELL);
	corner = corner * 2.0 - 1.0;
	position = middle + (right * corner.x + up * corner.y) * radius;
	gl_Position = matrix * vec4(position, 1.0);
	// the depth of the front of the model: the fragment shader can only push it further (depth_greater)
	vec4 front = matrix * vec4(position + towards.xyz, 1.0);
	gl_Position.z = front.z / front.w * gl_Position.w;
}
