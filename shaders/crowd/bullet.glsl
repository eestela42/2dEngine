/*
sys_bullet. A bullet only looks at the cells it crosses.
IN_ORDER: one invocation does all the bullets, one after the other as the CPU. A walker killed by a bullet is not there
for the next one, so the result is always the same. Without it they all fly at once, and who hits first is luck.
FIND: before IN_ORDER, all the bullets at once: who is on the way of each, the closest first. This is nearly all the work, and
it does not depend on the order. The ones that meet nobody also fly there: they change nothing for the others.
*/
#ifdef IN_ORDER
layout (local_size_x = 1) in;
#else
layout (local_size_x = 16) in;
#endif

#define BULLET_RADIUS	0.1
#define BULLET_HEIGHT	0.85
#define BULLET_HITS		32
#define FREE			(-1.0)		// range of a free slot

struct Bullet
{
	vec2	pos;
	vec2	v;
	float	range;
	float	damage;
	float	pierce_size;
	float	pierce_power;
	int		pierce_sure;
	int		pierce_last;
	int		hit_count;
	uint	seed;
	uint	hits[BULLET_HITS];
};

layout (std430, binding = 1) buffer Velocities { vec2 velocity[]; };
layout (std430, binding = 4) buffer Healths { Health health[]; };
layout (std430, binding = 5) writeonly buffer Poses { Pose pose[]; };			// theirs are after the ones of the walkers
layout (std430, binding = 9) readonly buffer Cells { uint cells[]; };
layout (std430, binding = 10) readonly buffer Bodies { Body bodies[]; };
layout (std430, binding = 13) buffer Bullets { Bullet bullets[]; };

#define FOUND_MOST		16			// for one bullet. If it needs more, it looks for the next ones itself

struct Found
{
	float	end;					// where a wall stops it
	uint	count;
	uint	more;					// 1: there were others, further
	uint	done;					// 1: it met nobody, there is nothing left to do
	uvec2	list[FOUND_MOST];		// how far (the bits of a float), id
};

/* In the memory of the bodies: nobody uses the second array of them after the pushes */
layout (std430, binding = 11) buffer Founds { Found founds[]; };

float	pierce_chance(uint b, int hit)
{
	if (hit <= bullets[b].pierce_sure)
		return 1.0;
	if (hit > bullets[b].pierce_last)
		return 0.0;
	const float less = pow(float(hit - 1) / float(hit), bullets[b].pierce_power);
	return exp(-pow(float(hit) / bullets[b].pierce_size, bullets[b].pierce_power) * (1.0 - less));
}

bool	was_hit(uint b, uint birth)
{
	for (int i = 0; i < min(bullets[b].hit_count, BULLET_HITS); i++)
		if (bullets[b].hits[i] == birth)
			return true;
	return false;
}

/* How far on the line the bullet touches it. -1: never */
float	way_to(Body body, vec2 from, vec2 dir)
{
	const vec2	to = body.pos - from;
	const float	along = dot(to, dir);
	const float	side = to.x * dir.y - to.y * dir.x;
	const float	radius = body.radius + BULLET_RADIUS;

	if (along < -radius || abs(side) >= radius || (along < 0.0 && length(to) >= radius))
		return -1.0;
	return max(0.0, along - sqrt(radius * radius - side * side));
}

/*
The first living walker between after and dist, which becomes how far it is. -1: nobody.
At after itself, only the ids bigger than after_id: so each one comes once.
*/
int		first_target(uint b, vec2 from, vec2 dir, float after, int after_id, inout float dist)
{
	const float	around = WALL_RADIUS * float(reach) + BULLET_RADIUS + 0.01;		// the biggest body: 0.45, 0.9 with giants
	const vec2	end = from + dir * dist;
	const ivec2	low = clamp(ivec2(floor(min(from, end) - around)) - land_corner, ivec2(0), ivec2(cells_side - 1));
	const ivec2	high = clamp(ivec2(floor(max(from, end) + around)) - land_corner, ivec2(0), ivec2(cells_side - 1));
	int			target = -1;

	for (int x = low.x; x <= high.x; x++)
	{
		const uint last = cells[x * cells_side + high.y + 1];
		for (uint j = cells[x * cells_side + low.y]; j < last; j++)
		{
			const Body	body = bodies[j];
			const uint	id = body_id(body);
			const float	entry = way_to(body, from, dir);
			/* same distance: the smallest id, not the first one in the cell */
			if (entry < 0.0 || entry < after || (entry == after && int(id) <= after_id) || entry > dist || (entry == dist && (target < 0 || int(id) > target))
				|| health[id].hp <= 0 || was_hit(b, health[id].birth))
				continue;
			dist = entry;
			target = int(id);
		}
	}
	return target;
}

#ifdef FIND
bool	is_before(uvec2 a, uvec2 b)
{
	const float	at = uintBitsToFloat(a.x), other = uintBitsToFloat(b.x);

	return at < other || (at == other && a.y < b.y);
}

/* The same tests as first_target, and it keeps the FOUND_MOST first ones, in order */
void	find_all(uint b)
{
	const float	range = bullets[b].range;
	uvec2		list[FOUND_MOST];
	uint		count = 0u, more = 0u;

	if (range <= 0.0)
	{
		founds[b].count = founds[b].more = 0u;
		return;
	}
	const float	speed = length(bullets[b].v);
	const vec2	dir = bullets[b].v / speed;
	const vec2	from = bullets[b].pos;
	const float	dist = tiles_ray(from, dir, min(speed * DT, range));
	const float	around = WALL_RADIUS * float(reach) + BULLET_RADIUS + 0.01;
	const vec2	end = from + dir * dist;
	const ivec2	low = clamp(ivec2(floor(min(from, end) - around)) - land_corner, ivec2(0), ivec2(cells_side - 1));
	const ivec2	high = clamp(ivec2(floor(max(from, end) + around)) - land_corner, ivec2(0), ivec2(cells_side - 1));

	for (int x = low.x; x <= high.x; x++)
	{
		const uint last = cells[x * cells_side + high.y + 1];
		for (uint j = cells[x * cells_side + low.y]; j < last; j++)
		{
			const Body	body = bodies[j];
			const float	entry = way_to(body, from, dir);

			if (entry < 0.0 || entry > dist)
				continue;
			const uint	id = body_id(body);
			uvec2		one = uvec2(floatBitsToUint(entry), id);
			if (health[id].hp <= 0 || was_hit(b, health[id].birth))
				continue;
			if (count == FOUND_MOST)
			{
				more = 1u;
				if (!is_before(one, list[count - 1u]))
					continue;
				count--;
			}
			uint i = count++;
			for (; i > 0u && is_before(one, list[i - 1u]); i--)
				list[i] = list[i - 1u];
			list[i] = one;
		}
	}
	founds[b].end = dist;
	founds[b].count = count;
	founds[b].more = more;
	for (uint i = 0u; i < count; i++)
		founds[b].list[i] = list[i];
}
#endif

void	add_impact(vec2 pos, uint wall)
{
	impacts[atomicAdd(impact_count, 1u) % MAX_IMPACTS] = Impact(pos, wall, uint(tick));
}

/* false: another bullet killed it just before */
bool	hit_target(uint b, uint target, vec2 pos, vec2 dir)
{
	const float	damage = bullets[b].damage;
	const int	lost = hp_units(damage * HP_UNIT);
	const int	before = atomicAdd(health[target].hp, -lost);

	if (before <= 0)
		return false;
	bullets[b].hits[bullets[b].hit_count++ % BULLET_HITS] = health[target].birth;
	add_impact(pos, 0u);
	health[target].hurt_time = hurt_for(0.15);
	health[target].fall = packHalf2x16(vec2(1.5, BULLET_HEIGHT));
	if (before - lost > 0)
		velocity[target] += dir * damage * 0.08;
	else
		velocity[target] = dir * (4.0 + damage * 0.03);
	return true;
}

void	fly(uint b)
{
	const float	range = bullets[b].range;

	if (range <= 0.0)			// it stopped in the last tick, and was drawn there
	{
		bullets[b].range = FREE;
		return;
	}
	const float	speed = length(bullets[b].v);
	const vec2	dir = bullets[b].v / speed;
	const vec2	from = bullets[b].pos;
	const float	way = min(speed * DT, range);
#if defined(IN_ORDER) || defined(FIND)
	float		end = founds[b].end;
	uint		next = 0u;
#else
	float		end = tiles_ray(from, dir, way);
#endif
	const bool	wall = end < way;
	float		last = 0.0;
	int			last_id = -1;
	bool		stopped = false;

	while (!stopped)
	{
		float		dist = end;
		int			target = -1;

#ifdef IN_ORDER
		if (next < founds[b].count)
		{
			const uvec2 one = founds[b].list[next++];

			dist = uintBitsToFloat(one.x);
			target = int(one.y);
			last = dist;
			last_id = target;
			if (health[target].hp <= 0)		// a bullet before this one killed it
				continue;
		}
		else if (founds[b].more != 0u)
#endif
			target = first_target(b, from, dir, last, last_id, dist);
		if (target < 0)
			break;
		if (!hit_target(b, uint(target), from + dir * dist, dir))
			continue;
		last = dist;
		last_id = target;
		stopped = random(bullets[b].seed + uint(bullets[b].hit_count), 2u, 0.0, 1.0) >= pierce_chance(b, bullets[b].hit_count);
		if (stopped)
			end = dist;
	}
	bullets[b].pos = from + dir * end;
	bullets[b].range = wall || stopped ? 0.0 : range - way;
	if (wall && !stopped)
		add_impact(bullets[b].pos, 1u);
}

/* It glows in the shadows. A free slot has a scale of 0 */
void	draw(uint b)
{
	const vec2 v = bullets[b].v;

	if (bullets[b].range == FREE)
		pose[capacity + b] = Pose(vec2(0), 0u, 0u);
	else
		pose[capacity + b] = Pose(bullets[b].pos, packSnorm2x16(vec2(atan(v.x, v.y) / PI, 0.0)),
			packUnorm4x8(vec4(0.0, 0.5, 0.25, BULLET_HEIGHT / 4.0)));
}

void	tick_bullet(uint b)
{
	if (bullets[b].range != FREE)
		fly(b);
	draw(b);
}

/* The oldest one first */
uint	bullet_of(uint n)
{
	return (uint(first_bullet) + n) & (MAX_BULLETS - 1u);
}

void main()
{
#ifdef FIND
	if (gl_GlobalInvocationID.x >= bullet_slots)
		return;
	const uint b = bullet_of(gl_GlobalInvocationID.x);
	find_all(b);
	founds[b].done = founds[b].count + founds[b].more == 0u ? 1u : 0u;
	if (founds[b].done != 0u)
		tick_bullet(b);
#elif defined(IN_ORDER)
	for (uint n = 0u; n < bullet_slots; n++)
		if (founds[bullet_of(n)].done == 0u)
			tick_bullet(bullet_of(n));
#else
	if (gl_GlobalInvocationID.x < bullet_slots)
		tick_bullet(bullet_of(gl_GlobalInvocationID.x));
#endif
}
