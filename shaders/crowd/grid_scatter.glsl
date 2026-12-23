/*
The grid, 3/3: each walker goes to its place. A cell is where it ends, and goes down by one for each walker:
at the end it is where the cell starts, and the next cell is where it stops.
The order inside of a cell changes from one run to another: nothing after this may depend on it.
*/
layout (local_size_x = 128) in;

layout (std430, binding = 0) readonly buffer Positions { vec2 position[]; };
layout (std430, binding = 1) readonly buffer Velocities { vec2 velocity[]; };
layout (std430, binding = 3) readonly buffer Chases { Chase chase[]; };
layout (std430, binding = 4) readonly buffer Healths { Health health[]; };
layout (std430, binding = 9) buffer Cells { uint cells[]; };
layout (std430, binding = 11) writeonly buffer BodiesOut { Body bodies_out[]; };
layout (std430, binding = 12) writeonly buffer BodyVelocities { vec2 body_velocity[]; };

void main()
{
	const uint id = gl_GlobalInvocationID.x;

	if (id >= count || health[id].hp == NOBODY)
		return;
	const int cell = cell_of(position[id]);
	if (cell < 0)
		return;
	const uint place = atomicAdd(cells[cell], uint(-1)) - 1u;
	bodies_out[place] = make_body(position[id], chase[id].radius, chase[id].squeeze, id);
	body_velocity[place] = velocity[id];
}
