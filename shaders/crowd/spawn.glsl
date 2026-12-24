/*
New walkers, at random in the disc of their batch, in the free slots. The oldest free slots first.
What they are only depends on their slot, so the order of the slots freed in the same tick only matters between two batches.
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
	int b = 0;
	while (b < batch_count - 1 && n >= uint(batches[b].end))
		b++;
	const uint	id = free_slots[(uint(spawn_first) + n) % capacity];
	const float	angle = random(id, 3u, 0.0, 2.0 * PI);
	const float	dist = batches[b].radius * sqrt(random(id, 4u, 0.1, 1.0));
	const float	yaw = random(id, 5u, -PI, PI);
	const vec2	pos = batches[b].pos + dist * vec2(cos(angle), sin(angle));
	const vec4	a = vec4(yaw, yaw, wrap_angle(random(id, 6u, 0.0, 6.0)), 0.0);

	const float	dice = random(id, 8u, 0.0, 100.0);
	int			k = 0;
	while (k < KIND_COUNT - 1 && dice >= kinds[k].w)
		k++;
	const vec4	kind = kinds[k];			// radius, speed, health

	const float	climb = rise_time > 0.0 ? rise_time * random(id, 10u, 1.0, 2.0) : 0.0;		// not all together

	position[id] = pos;
	velocity[id] = vec2(0);
	anim[id] = a;
	chase[id] = Chase(kind.y * random(id, 7u, walker_speed.x, walker_speed.y), 0.0, vec2(0), -climb, 0.0, kind.x, 0u);
	health[id] = Health(max(1, hp_units(kind.z * float(walker_hp))), 0.0, 0u, uint(spawn_first) + n);
	pose_last[id] = make_pose(id, pos, a, 0.0, kind.x / WALKER_RADIUS, climb > 0.0 ? rise_raise(climb) : 0.0);
}
