/*
Everybody leaves, before the new ones of this tick come: no death. All the slots are free again, so the queue of free slots
starts again too, and the CPU knows at once that there is room.
*/
layout (local_size_x = 128) in;

layout (std430, binding = 4) writeonly buffer Healths { Health health[]; };
layout (std430, binding = 15) writeonly buffer FreeSlots { uint free_slots[]; };

void main()
{
	const uint id = gl_GlobalInvocationID.x;

	if (id >= capacity)
		return;
	health[id].hp = NOBODY;
	free_slots[id] = id;
	if (id == 0u)
		free_count = uint(spawn_first);		// as many as came
}
