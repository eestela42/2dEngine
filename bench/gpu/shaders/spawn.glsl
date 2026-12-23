/*
New walkers, at random in a disc, in the slots of the dead. The oldest free slots first.
All the dead of a tick come back together, and what they are only depends on their slot: the order of the queue does not matter.
*/
layout (local_size_x = 64) in;

layout (std430, binding = 0) writeonly buffer Positions { vec2 position[]; };
layout (std430, binding = 1) writeonly buffer Velocities { vec2 velocity[]; };
layout (std430, binding = 2) writeonly buffer Anims { vec4 anim[]; };
layout (std430, binding = 3) writeonly buffer Chases { Chase chase[]; };
layout (std430, binding = 4) writeonly buffer Healths { Health health[]; };
layout (std430, binding = 6) writeonly buffer PosesLast { Pose pose_last[]; };
layout (std430, binding = 15) readonly buffer FreeSlots { uint free_slots[]; };

void main()
{
	const uint n = gl_GlobalInvocationID.x;

	if (n >= spawn_count)
		return;
	const uint	id = free_slots[(uint(spawn_first) + n) % count];
	const float	angle = random(id, 3u, 0.0, 2.0 * PI);
	const float	dist = spawn_radius * sqrt(random(id, 4u, 0.1, 1.0));
	const float	yaw = random(id, 5u, -PI, PI);
	const vec2	pos = dist * vec2(cos(angle), sin(angle));
	const vec4	a = vec4(yaw, yaw, wrap_angle(random(id, 6u, 0.0, 6.0)), 0.0);

	position[id] = pos;
	velocity[id] = vec2(0);
	anim[id] = a;
	chase[id] = Chase(random(id, 7u, walker_speed.x, walker_speed.y), 0.0, vec2(0), 0.0, 0.0, 0.35, 0u);
	health[id] = Health(walker_hp, 0.0, 0u, uint(count) + uint(spawn_first) + n);
	pose_last[id] = make_pose(pos, a, 0.0);
}
