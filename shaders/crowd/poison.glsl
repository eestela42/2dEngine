/* sys_poison: what the gas does to who stands in it. The CPU moves the gas, see Poison.hpp */
layout (local_size_x = 128) in;

layout (std430, binding = 0) readonly buffer Positions { vec2 position[]; };
layout (std430, binding = 4) buffer Healths { Health health[]; };

void main()
{
	const uint id = gl_GlobalInvocationID.x;

	if (id >= count || health[id].hp == NOBODY)
		return;
	const int	damage = poison_at(position[id], poison_corner) * poison_power >> 12;
	const int	hp = health[id].hp;

	if (damage == 0)
		return;
	if (hp > 0 && hp <= damage)
		health[id].fall = 0u;
	health[id].hp = hp - damage;
}
