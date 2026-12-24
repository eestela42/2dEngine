/*
One pass of sys_push. The CPU moves one pair after another, each one sees the pairs before it (Gauss-Seidel).
Here everybody looks at where the others were at the end of the last pass, and moves at the same time (Jacobi).
So a push in the middle of a crowd is too strong if the pushes are only added: see relax and average.

The pushes are added as integers: a sum of floats depends on the order, and the order in a cell is never the same.
*/
/* FIRST_PASS of a tick: it already looks at who touches who, so the fire, the fights between the camps and the healers are there */
layout (local_size_x = 128) in;

#define UNIT			1048576.0

layout (std430, binding = 9) readonly buffer Cells { uint cells[]; };
layout (std430, binding = 10) readonly buffer Bodies { Body bodies[]; };
layout (std430, binding = 11) writeonly buffer BodiesOut { Body bodies_out[]; };
layout (std430, binding = 12) buffer BodyVelocities { vec2 body_velocity[]; };
#ifdef FIRST_PASS
layout (std430, binding = 3) buffer Chases { Chase chase[]; };			// only its own ones: nobody looks at them during the pushes
layout (std430, binding = 4) buffer Healths { Health health[]; };

#define FIGHT_REACH		0.08
#endif

vec2	away_from_player(inout vec2 pos, Body me)
{
	const vec2	diff = pos - player;
	const float	dist = length(diff);
	const float	room = PLAYER_RADIUS + body_room(me);

	if (dist >= room)
		return vec2(0);
	const vec2 dir = dist < 0.0001 ? vec2(cos(body_id(me) * 2.4), sin(body_id(me) * 2.4)) : diff / dist;
	move_box(pos, dir * (room - dist), wall_radius(me.radius));
	return dir;
}

/*** What the neighbours do to it, all together ***/

vec2	v;
ivec2	push = ivec2(0);
vec2	stop_low = vec2(0), stop_high = vec2(0);
int		touched = 0;
uint	who;
bool	can_burn = false;
int		enemies = 0;
int		wounds = 0;						// what they do to it
int		healed = 0;

#ifdef FIRST_PASS
/* crowd_fight and crowd_heal in Crowd.cpp. Sums of integers: the order does not matter */
void	meet_camps(Body me, Body other, float room, float dist2)
{
	const float	reach_of_arms = room + FIGHT_REACH, size = other.radius / WALKER_RADIUS;

	if (dist2 >= reach_of_arms * reach_of_arms)
		return;
	if (camp_of(body_id(me)) == camp_of(body_id(other)))
	{
		healed += heals(body_id(other)) ? heal_power : 0;
		return;
	}
	enemies++;
	wounds += hp_units(float(rival_damage) * size * size);
}

int		full_health(float radius)
{
	for (int k = 0; k < KIND_COUNT; k++)
		if (kinds[k].x == radius)
			return max(1, hp_units(kinds[k].z * float(walker_hp)));
	return walker_hp;
}

void	live_with_camps(uint id, float radius)
{
	const uint	state = chase[id].hit;
	int			hp = health[id].hp;

	if (enemies > 0 || (state & FIGHTS) != 0u)
		chase[id].hit = enemies > 0 ? state | FIGHTS : state & ~FIGHTS;
	if (enemies > 0)
	{
		if (hp > 0 && hp <= wounds)
			health[id].fall = 0u;
		hp = max(hp, -int(HP_MOST)) - wounds;
	}
	if (healed > 0 && hp > 0)							// who has just died stays dead
		hp = max(hp, min(full_health(radius), hp + healed));
	if (enemies > 0 || healed > 0)
		health[id].hp = hp;
}
#endif

void	meet(uint i, Body me, float my_room, uint j)
{
	const Body	other = bodies[j];
	const vec2	diff = me.pos - other.pos;
	const float	room = my_room + body_room(other);
	const float	dist2 = dot(diff, diff);

#ifdef FIRST_PASS
	if (rivals + healers > 0 && j != i)
		meet_camps(me, other, room, dist2);
#endif
	if (dist2 >= room * room || j == i)
		return;
	if (can_burn && (other.who & BURNS) != 0u)
		who |= CATCHES_FIRE;
	const float	dist = sqrt(dist2);
	const float	seed = float(body_id(me) + body_id(other)) * 2.4;
	/* same place: any direction, but the opposite of the one of the other */
	const vec2	dir = dist < 0.0001 ? vec2(cos(seed), sin(seed)) * (body_id(me) > body_id(other) ? 1.0 : -1.0) : diff / dist;
	/* the weight of a body is its surface, even when it squeezes: the big ones make their way through the small ones */
	const float	mine = me.radius, its = other.radius;
	push += ivec2(round(dir * (its * its / (mine * mine + its * its) * (room - dist) * UNIT)));
	touched++;
	/* stop walking toward what we touch. The most each neighbour asks on each axis, or it would go back */
	const vec2	stop = dir * max(0.0, -dot(v, dir));
	stop_low = min(stop_low, stop);
	stop_high = max(stop_high, stop);
}

/* Further than the blocks next to it, and not further than reach */
void	meet_giants(uint i, Body me, float my_room, ivec2 cell)
{
	const ivec2	first = max(cell - reach, ivec2(0)) / GIANT_CELL;
	const ivec2	last = min(cell + reach, ivec2(cells_side - 1)) / GIANT_CELL;

	for (int x = first.x; x <= last.x; x++)
	for (int y = first.y; y <= last.y; y++)
		for (uint giant = giants[1 + x * giants_side() + y]; giant != 0u;)
		{
			const uint	place = giant_place(giant);
			const int	its_cell = int(giants[place + 1u]);
			const ivec2	away = abs(ivec2(its_cell / cells_side, its_cell % cells_side) - cell);
			const int	far = max(away.x, away.y);

			if (far > 1 && far <= reach)
				meet(i, me, my_room, giants[place]);
			giant = giants[place + 2u];
		}
}

void main()
{
	const uint i = gl_GlobalInvocationID.x;

	if (i >= cells[cells_side * cells_side])	// after the last one on the ground
	{
		if (i < cells[cells_side * cells_side + 1])
			bodies_out[i] = bodies[i];			// in the air: nobody touches it
		return;
	}
	const Body	me = bodies[i];
	const float	my_room = body_room(me);
	const ivec2	cell = ivec2(floor(me.pos)) - land_corner;
	const bool	is_giant = me.radius > WALL_RADIUS;
	const int	around = is_giant ? reach : 1;

	v = body_velocity[i];
	who = me.who;
#ifdef FIRST_PASS
	can_burn = burn_ticks > 0 && (who & BURNS) == 0u && random(body_id(me), 9u, 0.0, 1.0) < burn_chance;
#endif
	for (int x = max(cell.x - around, 0); x <= min(cell.x + around, cells_side - 1); x++)
	{
		/* the cells of a line are one after the other in memory */
		const uint first = cells[x * cells_side + max(cell.y - around, 0)];
		const uint last = cells[x * cells_side + min(cell.y + around, cells_side - 1) + 1];
		for (uint j = first; j < last; j++)
			meet(i, me, my_room, j);
	}
	if (reach > 1 && !is_giant)
		meet_giants(i, me, my_room, cell);

#ifdef FIRST_PASS
	if (rivals + healers > 0)
		live_with_camps(body_id(me), me.radius);
#endif
	vec2 pos = me.pos;
	if (touched > 0)
	{
		move_box(pos, vec2(push) / UNIT * relax * mix(1.0, 1.0 / float(touched), average), wall_radius(me.radius));
		v += stop_low + stop_high;
	}
	const vec2 dir = away_from_player(pos, me);
	v += dir * max(0.0, -dot(v, dir));
	bodies_out[i] = Body(pos, me.radius, who);
	body_velocity[i] = v;
}
