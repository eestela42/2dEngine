/*
The pictures of a model are in a grid, with a different angle, height of the view or step of the walk in each cell.
See includes/classes/Game/Impostors.hpp
*/
#include "../entity/animation.glsl"
#include "size.glsl"

const float QUARTER_TURN = 1.5707963;

uniform vec4 shape;					// height of the middle of the model, radius around it

// the sides of a picture seen from there
void picture_sides(vec3 from, out vec3 right, out vec3 up)
{
	right = abs(from.y) > 0.9999 ? vec3(1.0, 0.0, 0.0) : normalize(cross(vec3(0.0, 1.0, 0.0), from));
	up = cross(from, right);
}
