/*
sys_bullet. A bullet only looks at the cells it crosses.
IN_ORDER: one invocation does all the bullets, one after the other as the CPU. A walker killed by a bullet is not there
for the next one, so the result is always the same. Without it they all fly at once, and who hits first is luck.
*/
#ifdef IN_ORDER
layout (local_size_x = 1) in;
#else
layout (local_size_x = 16) in;
#endif

#define BULLET_RADIUS	0.1
#define BULLET_HEIGHT	0.85
#define BULLET_HITS		32
#define DRIFT			0.3			// how far the pushes can take a walker out of its cell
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

float	tiles_ray(vec2 from, vec2 dir, float dist)
{
	ivec2		tile = ivec2(floor(from)) - land_corner;
	const ivec2	way = ivec2(dir.x < 0.0 ? -1 : 1, dir.y < 0.0 ? -1 : 1);
	const vec2	size = 1.0 / max(abs(dir), vec2(1e-9));
	vec2		next = (vec2(tile + land_corner) + vec2(greaterThan(dir, vec2(0))) - from) * size * vec2(way);
	float		gone = 0.0;

	while (gone < dist)
	{
		uint found = 0u;
		if ((tile_row(tile.x, tile.y >> 4, found) >> (tile.y & 15) & 1u) != 0u || found != 0u)
			return gone;
		const int axis = next.x < next.y ? 0 : 1;
		gone = next[axis];
		next[axis] += size[axis];
		tile[axis] += way[axis];
	}
	return dist;
}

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

/*
The first living walker between after and dist, which becomes how far it is. -1: nobody.
At after itself, only the ids bigger than after_id: so each one comes once.
*/
int		first_target(uint b, vec2 from, vec2 dir, float after, int after_id, inout float dist)
{
	const float	around = 0.5 + BULLET_RADIUS + DRIFT;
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
			const vec2	to = body.pos - from;
			const float	along = dot(to, dir);
			const float	side = to.x * dir.y - to.y * dir.x;
			const float	radius = body.radius + BULLET_RADIUS;

			if (along < -radius || abs(side) >= radius)
				continue;
			const uint	id = body_id(body);
			const float entry = max(0.0, along - sqrt(radius * radius - side * side));
			/* same distance: the smallest id, not the first one in the cell */
			if (entry < after || (entry == after && int(id) <= after_id) || entry > dist || (entry == dist && (target < 0 || int(id) > target))
				|| (along < 0.0 && length(to) >= radius) || health[id].hp <= 0 || was_hit(b, health[id].birth))
				continue;
			dist = entry;
			target = int(id);
		}
	}
	return target;
}

void	add_impact(vec2 pos, uint wall)
{
	impacts[atomicAdd(impact_count, 1u) % MAX_IMPACTS] = Impact(pos, wall, uint(tick));
}

/* false: another bullet killed it just before */
bool	hit_target(uint b, uint target, vec2 pos, vec2 dir)
{
	const float	damage = bullets[b].damage;
	const int	before = atomicAdd(health[target].hp, -int(damage * HP_UNIT));

	if (before <= 0)
		return false;
	bullets[b].hits[bullets[b].hit_count++ % BULLET_HITS] = health[target].birth;
	add_impact(pos, 0u);
	health[target].hurt_time = 0.15;
	health[target].fall = packHalf2x16(vec2(1.5, BULLET_HEIGHT));
	if (before - int(damage * HP_UNIT) > 0)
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
	float		end = tiles_ray(from, dir, way);
	const bool	wall = end < way;
	float		last = 0.0;
	int			last_id = -1;
	bool		stopped = false;

	while (!stopped)
	{
		float		dist = end;
		const int	target = first_target(b, from, dir, last, last_id, dist);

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
	if (clear != 0)
		bullets[b].range = FREE;
	if (bullets[b].range != FREE)
		fly(b);
	draw(b);
}

void main()
{
#ifdef IN_ORDER
	for (uint b = 0u; b < bullet_slots; b++)
		tick_bullet(b);
#else
	if (gl_GlobalInvocationID.x < bullet_slots)
		tick_bullet(gl_GlobalInvocationID.x);
#endif
}
