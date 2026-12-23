/* sys_poison: what the gas does to who stands in it. The CPU moves the gas, see Poison.hpp */
layout (local_size_x = 128) in;

#define POISON_SIDE	256

layout (std430, binding = 0) readonly buffer Positions { vec2 position[]; };
layout (std430, binding = 4) buffer Healths { Health health[]; };
layout (std430, binding = 9) readonly buffer Poison { uint poison[]; };		// 16 bits for each block

void main()
{
	const uint id = gl_GlobalInvocationID.x;

	if (id >= count || health[id].hp == NOBODY)
		return;
	const ivec2 cell = ivec2(floor(position[id])) - poison_corner;
	if (any(lessThan(cell, ivec2(0))) || any(greaterThanEqual(cell, ivec2(POISON_SIDE))))
		return;
	const int	place = cell.x * POISON_SIDE + cell.y;
	const int	amount = int(poison[place >> 1] >> ((place & 1) * 16) & 0xffffu);
	const int	damage = amount * poison_power >> 12;
	const int	hp = health[id].hp;

	if (damage == 0)
		return;
	if (hp > 0 && hp <= damage)
		health[id].fall = 0u;
	health[id].hp = hp - damage;
}
