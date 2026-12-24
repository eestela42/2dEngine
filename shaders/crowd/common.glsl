/*
What every pass knows: the numbers of the tick, and the ground.
The C++ side of these structs is in GpuCrowd.cpp, in the same order.
*/
#define PI			3.14159265358979
#define DT			0.05			// ECS_DT
#define NOBODY		(-2147483647)	// hp of a free slot
#define HP_UNIT		1024.0			// hp is an integer, so two bullets can hurt the same walker at once

#define MAX_BLASTS	8
#define MAX_BULLETS	16384

#define MAX_BATCHES	16
#define KIND_COUNT	4
#define WALKER_RADIUS	0.35		// at a scale of 1
#define WALL_RADIUS		0.45		// the most against the blocks, see ECS.hpp

struct Blast
{
	vec2	pos;
	float	radius;
	float	reach;					// of the arms of the cross, 0: no cross
	float	half_width;
	float	push;
	float	damage;
	float	unused;
};

/* New walkers in a disc */
struct Batch
{
	vec2	pos;
	float	radius;
	int		end;					// the first one that is not in it, in the walkers of the tick
};

layout (std140, binding = 0) uniform Tick
{
	vec2	player;
	int		tick;
	int		count;					// slots that were used once: the other ones are not looked at

	int		land_chunks;			// on the side of the window that is known around the player
	int		cells_side;				// the same in blocks
	int		flow_side;				// 0: no flow field
	int		blast_count;

	ivec2	land_corner;			// the first block of the window
	ivec2	land_first;				// where its first chunk is: the chunks stay in place when the window moves

	ivec2	flow_corner;
	int		batch_count;
	int		spawn_count;

	int		spawn_first;			// walkers that came before: the place in the queue of the free slots too
	int		capacity;				// slots, used or not
	float	relax;					// how much of a push is done in one pass
	float	average;				// 0: the pushes are added, 1: their mean

	vec2	walker_speed;
	int		walker_hp;
	int		bullet_slots;			// that can have one, from first_bullet: they are used in turn

	vec4	kinds[KIND_COUNT];		// t_walker_kind, and the dice under which it is this kind

	int		squeeze_end;			// 1: the way to chase just changed, nobody is thinner any more
	int		attacks;				// 0: they never attack
	int		far_side;				// the same as flow_side, for the big field
	int		far_first;				// where it is in the buffer

	ivec2	far_corner;
	int		burn_ticks;				// of a fire that starts, 0: there is no fire
	int		burn_damage;			// in a tick, HP_UNIT

	float	burn_chance;			// to catch it from who burns, in a tick
	int		spitters;				// %
	int		spit_period;			// ticks
	int		ecs_tick;				// of the ECS: the same walkers spit in the same ticks

	float	spit_range;
	int		first_spit;				// of their poses
	int		max_spits;
	int		reach;					// blocks around it where a body looks for others: 2 with giants

	int		puddle_ticks;			// that a spit stays on the ground
	int		exploders;				// %
	float	burst_damage;
	int		bursts_on;				// somebody could explode since the start

	int		body_ticks;				// that the dead stay
	int		max_bodies;				// 0: they do not
	int		first_body;				// of their poses
	int		first_bullet;

	int		rivals;					// % in the second camp
	int		rival_damage;			// in a tick, HP_UNIT
	int		healers;				// %
	int		heal_power;				// of each one in a tick, HP_UNIT

	float	rise_time;				// seconds
	float	stagger_time;
	float	hunt_range;				// blocks, 0: they do not hunt
	int		poison_power;			// of the gas of the bombs in a tick, HP_UNIT. 0: there is none

	ivec2	poison_corner;			// its first block
	ivec2	poison_felt_corner;		// the same in the last tick: the walkers only know that one

	int		wary;					// %, 0 when there was no poison in the last tick
	int		leapers;				// %
	int		unused_1;
	int		unused_2;

	Blast	blasts[MAX_BLASTS];
	Batch	batches[MAX_BATCHES];
};

/*** Random: there is no order between the invocations, so it only depends on who asks, when and why ***/

uint	mix_bits(uint h)
{
	h = (h ^ (h >> 16)) * 0x7feb352du;
	h = (h ^ (h >> 15)) * 0x846ca68bu;
	return h ^ (h >> 16);
}

float	random(uint id, uint why, float low, float high)
{
	const uint h = mix_bits(id + mix_bits(uint(tick) * 16u + why));

	return low + (high - low) * float(h >> 8) / 16777216.0;
}

/* To [-PI, PI] */
float	wrap_angle(float angle)
{
	return angle - roundEven(angle / (2.0 * PI)) * 2.0 * PI;
}

/* As in ECS.hpp */
#define LEAP_PERIOD	60u
#define LEAP_TICKS	12u
#define LEAP_SPEED	2.0

uint	leap_tick(uint id)
{
	const uint phase = (uint(ecs_tick) + id * 13u) % LEAP_PERIOD;

	return phase < LEAP_TICKS && int(id * 7u % 100u) < leapers ? phase : 0u;
}

float	leap_height(uint leap)
{
	const float part = float(leap) / float(LEAP_TICKS);

	return 4.0 * part * (1.0 - part);
}

/* -1: out of the window. Nothing is loaded there, so this walker does not move, and nobody meets it */
int		cell_of(vec2 pos, uint id)
{
	const ivec2 cell = ivec2(floor(pos)) - land_corner;

	if (cell.x < 0 || cell.y < 0 || cell.x >= cells_side || cell.y >= cells_side)
		return -1;
#ifdef FLIES_APART
	/* the ones in the air have a cell for them, after the others: the pushes stop before it. For the bullets they are where they are */
	if (leapers > 0 && leap_tick(id) > 0u)
		return cells_side * cells_side;
#endif
	return cell.x * cells_side + cell.y;
}

#ifdef USE_TILES

/*** The ground, as in Tiles.cpp. A chunk is 16 rows of 16 bits: the bytes of t_tile_rows ***/

#define EPS			0.002
#define MAX_STEP	0.4
#define SOLID		1u
#define UNLOADED	2u

/* 8 numbers for each chunk, then one more for each: is it loaded */
layout (std430, binding = 7) readonly buffer Tiles { uint tile_rows[]; };

/* 16 tiles of a line. Out of the window it is not loaded: a wall */
uint	tile_row(int x, int chunk_y, inout uint found)
{
	const int chunk_x = x >> 4;

	if (chunk_x < 0 || chunk_y < 0 || chunk_x >= land_chunks || chunk_y >= land_chunks)
	{
		found |= UNLOADED;
		return 0u;
	}
	const int slot = (chunk_x + land_first.x) % land_chunks * land_chunks + (chunk_y + land_first.y) % land_chunks;
	if (tile_rows[land_chunks * land_chunks * 8 + slot] == 0u)
	{
		found |= UNLOADED;
		return 0u;
	}
	return tile_rows[slot * 8 + ((x & 15) >> 1)] >> ((x & 1) * 16) & 0xffffu;
}

/*
precise: without it the compiler does pos + (EPS - radius) in one operation. Far from the middle of the world the last bit
is not the same any more, and the CPU finds the walkers that touch a wall inside of it.
*/
uint	tiles_in_area(vec2 low, vec2 high)
{
	precise const vec2	low_in = low + EPS;
	precise const vec2	high_in = high - EPS;
	const ivec2	first = ivec2(floor(low_in)) - land_corner;
	const ivec2	last = ivec2(floor(high_in)) - land_corner;
	const int	shift = first.y & 15;
	const uint	column = (2u << (last.y - first.y)) - 1u;
	uint		found = 0u;

	if (last.x < first.x || last.y < first.y)
		return 0u;
	for (int x = first.x; x <= last.x; x++)
	{
		uint row = tile_row(x, first.y >> 4, found);
		if ((last.y >> 4) != (first.y >> 4))
			row |= tile_row(x, last.y >> 4, found) << 16;
		if ((row >> shift & column) != 0u)
			found |= SOLID;
	}
	return found;
}

uint	tiles_under_box(vec2 pos, float radius)
{
	precise const vec2 low = pos - radius;
	precise const vec2 high = pos + radius;

	return tiles_in_area(low, high);
}

bool	move_axis(inout vec2 pos, int axis, float delta, float radius)
{
	vec2 next = pos;

	if (delta == 0.0)
		return false;
	next[axis] += delta;
	if (tiles_under_box(next, radius) == 0u)
	{
		pos = next;
		return false;
	}
	if (delta > 0.0)
		pos[axis] = floor(next[axis] + radius - EPS) - radius;
	else
		pos[axis] = floor(next[axis] - radius + EPS) + 1.0 + radius;
	return true;
}

/* Returns the blocked axes */
bvec2	move_box(inout vec2 pos, vec2 delta, float radius)
{
	const vec2	end = pos + delta;
	const float	longest = max(abs(delta.x), abs(delta.y));
	bvec2		hit = bvec2(false);

	if (longest <= MAX_STEP && tiles_in_area(min(pos, end) - radius, max(pos, end) + radius) == 0u)
	{
		pos = end;
		return hit;
	}
	if (tiles_under_box(pos, radius) != 0u)
		return bvec2(true);
	const int	steps = max(1, int(ceil(longest / MAX_STEP)));
	const vec2	delta_step = delta / float(steps);
	for (int i = 0; i < steps; i++)
	{
		if (!hit.x)
			hit.x = move_axis(pos, 0, delta_step.x, radius);
		if (!hit.y)
			hit.y = move_axis(pos, 1, delta_step.y, radius);
	}
	return hit;
}
/* How far a line goes before a wall */
float	tiles_ray(vec2 from, vec2 dir, float dist)
{
	ivec2		tile = ivec2(floor(from)) - land_corner;
	const ivec2	way = ivec2(dir.x < 0.0 ? -1 : 1, dir.y < 0.0 ? -1 : 1);
	const vec2	size = 1.0 / max(abs(dir), vec2(1e-9));
	vec2		next = (vec2(tile + land_corner) + vec2(greaterThan(dir, vec2(0))) - from) * size * vec2(way);
	float		gone = 0.0;

	/* it never crosses the sides of an axis that it does not follow */
	next = mix(next, vec2(1e30), equal(dir, vec2(0)));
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
#endif

/*** The walkers ***/

struct Chase
{
	float	speed;
	float	detour_time;
	vec2	detour_dir;
	float	stuck_time;				// under 0: it climbs out of the ground
	float	squeeze;
	float	radius;
	uint	hit;					// blocked axes in the last move: 1 x, 2 y. Then the ticks of its attack, then the ones before its fire goes out
};

#define HIT_MASK		3u
#define ATTACK_BITS		2
#define ATTACK_MASK		(31u << ATTACK_BITS)
#define FIGHTS			(1u << 7)	// it touches somebody of the other camp
#define BURN_BITS		8			// all that is above
#define BURN_MASK		(~0u << BURN_BITS)

/* As in ECS.hpp */
#define PLAYER_RADIUS	0.3
#define ATTACK_UP		10
#define ATTACK_BLOW		13
#define ATTACK_END		20
#define ATTACK_REACH	0.4
#define BLOW_UNIT		1024.0

float	attack_raise(int attack)
{
	if (attack <= ATTACK_UP)
		return float(attack) / float(ATTACK_UP);
	return max(0.0, 1.0 - float(attack - ATTACK_UP) / float(ATTACK_BLOW - ATTACK_UP));
}

#define HP_MOST		1000000000.0		// two of them are still an int

/* A number of HP_UNIT that is an int, whatever the parameters are */
int		hp_units(float hp)
{
	return int(min(hp, HP_MOST));
}

struct Health
{
	int		hp;						// in HP_UNIT, NOBODY for a free slot
	float	hurt_time;
	uint	fall;					// packHalf2x16(up, hit), see t_health
	uint	birth;					// its number since the start: a slot is used again, this is not
};

/* What the display needs, in 16 bytes. How to read it: docs/gpu.md */
struct Pose
{
	vec2	pos;
	uint	angles;					// yaw, phase: divided by PI
	uint	looks;					// swing, flash, scale / 4, height / 4 (of a walker: how high its arms are)
};

/* 1: in the second camp. As in ECS.hpp */
uint	camp_of(uint id)
{
	return int(id * 73u % 100u) < rivals ? 1u : 0u;
}

bool	heals(uint id)
{
	return int(id * 83u % 100u) < healers;
}

/* The camp takes the last bit of the phase, and the healers the one of the yaw */
uint	pack_angles(vec4 anim, uint id)
{
	return (packSnorm2x16(anim.xz / PI) & ~(1u << 16 | 1u)) | camp_of(id) << 16 | uint(heals(id));
}

/* These three as in ECS.hpp */
float	hurt_for(float flash)
{
	return max(flash, stagger_time);
}

bool	staggers(float hurt_time)
{
	return stagger_time > 0.0 && hurt_time > 0.0;
}

#define FLASH_STAGGER	0.72

float	hurt_light(float hurt_time)
{
	return stagger_time <= 0.0 ? 1.0 : mix(FLASH_STAGGER, 1.0, min(1.0, hurt_time / stagger_time));
}

#define RISE_ARMS		0.3

/* As in ECS.hpp */
float	rise_raise(float left)
{
	if (left <= RISE_ARMS)
		return left / RISE_ARMS;
	return min(2.0, 1.0 + (left - RISE_ARMS) / max(rise_time - RISE_ARMS, 0.1));
}

/* raise: see t_pose */
Pose	make_pose(uint id, vec2 pos, vec4 anim, float flash, float scale, float raise)
{
	return Pose(pos, pack_angles(anim, id), packUnorm4x8(vec4(anim.w, flash, scale / 4.0, (raise + 1.0) / 3.0)));
}

/*
A walker in the grid: sorted by cell, so the neighbours are next to each other in memory.
All that a push asks about a neighbour is here: looking for it with its id costs 0.6 ms for a million walkers.
*/
#define ID_BITS			21			// 2 million walkers, GPU_CROWD_MAX_WALKERS
#define SQUEEZE_STEPS	2500.0		// in a block
#define SQUEEZE_MOST	511u
#define BURNS			(1u << 30)	// in who: when it was sorted. Who catches fire gives it in the next tick only
#define CATCHES_FIRE	(1u << 31)

float	wall_radius(float radius)
{
	return min(radius, WALL_RADIUS);
}

struct Body
{
	vec2	pos;
	float	radius;					// against the walls, and its weight
	uint	who;					// its id, then how much it squeezes between the others, then its fire
};

Body	make_body(vec2 pos, Chase chase, uint id)
{
	return Body(pos, chase.radius, id | min(uint(round(chase.squeeze * SQUEEZE_STEPS)), SQUEEZE_MOST) << ID_BITS
		| ((chase.hit >> BURN_BITS) != 0u ? BURNS : 0u));
}

uint	body_id(Body body)
{
	return body.who & ((1u << ID_BITS) - 1u);
}

/* Its radius for the other bodies */
float	body_room(Body body)
{
	return body.radius - float(body.who >> ID_BITS & SQUEEZE_MOST) / SQUEEZE_STEPS;
}

#ifdef USE_BURSTS

/*
Who exploded in the last tick, see ECS.hpp. bursts: how many, then the first one of each cell of the world (they are used again
every BURST_SIDE cells), then 3 numbers for each burst: its place, the next one. Numbered from 1, 0 ends a list.
finish.glsl adds, leave_grid.glsl reads in the next tick, then it is cleared. The order is luck: only sums of integers and a max.
*/
#define BURST_RADIUS	2.0
#define BURST_PUSH		6.0
#define BURST_FASTEST	20.0
#define BURST_CELL		4.0
#define BURST_SIDE		256

layout (std430, binding = 8) buffer Bursts { uint bursts[]; };		// not the flow field: see tick in GpuCrowd.cpp

uint	burst_cell(ivec2 cell)
{
	return uint((cell.x & (BURST_SIDE - 1)) * BURST_SIDE + (cell.y & (BURST_SIDE - 1))) + 1u;
}

uint	burst_place(uint burst)
{
	return uint(BURST_SIDE * BURST_SIDE) + 1u + (burst - 1u) * 3u;
}

bool	explodes(uint id)
{
	return int(id * 59u % 100u) < exploders;
}

float	burst_power(float dist)
{
	return max(0.0, 1.0 - dist / BURST_RADIUS);
}
#endif

#ifdef USE_BLASTS

#define ARM_END_POWER	0.3

float	arm_power(Blast blast, float along, float across)
{
	if (blast.reach <= 0.0 || abs(along) > blast.reach || abs(across) > blast.half_width)
		return 0.0;
	return mix(1.0, ARM_END_POWER, abs(along) / blast.reach);
}

/* As in Blast.cpp */
float	blast_power(Blast blast, vec2 at, out vec2 way)
{
	const vec2	from_bomb = at - blast.pos, from_middle = at - floor(blast.pos) - 0.5;
	const float	dist = length(from_bomb);
	const float	disc = max(0.0, 1.0 - dist / blast.radius);
	const float	on_x = arm_power(blast, from_middle.x, from_middle.y);
	const float	on_y = arm_power(blast, from_middle.y, from_middle.x);

	way = dist > 0.001 ? from_bomb / dist : vec2(0);
	if (disc == 0.0 && on_x > on_y)
		way = vec2(sign(from_middle.x), 0);
	else if (disc == 0.0 && on_y > 0.0)
		way = vec2(0, sign(from_middle.y));
	return max(disc, max(on_x, on_y));
}

#endif

#ifdef USE_BODIES

/*
The dead. They do not touch anybody: they fly, slide against the walls, fall on their back or on their face, then sink in the ground.
finish.glsl adds one, body.glsl does the rest.
*/
struct Dead
{
	vec2	pos;
	vec2	v;
	float	height;
	float	up;						// speed
	float	way;					// 1: on its face, -1: on its back
	float	scale;
	uint	angles;					// as in Pose
	float	swing;
	int		age;					// ticks, 0: a free place
	int		unused_dead;
};

layout (std430, binding = 9) buffer DeadWalkers { Dead dead[]; };		// not the cells: see tick in GpuCrowd.cpp

#define BODY_LOWEST		(-1.0)		// what a pose can say of its height: from here to 3

/* The same bytes as a walker, but the light is the height, and the arms are how much it leans: 0.5 is standing */
Pose	body_pose(vec2 pos, uint angles, float swing, float scale, float height, float lean)
{
	return Pose(pos, angles, packUnorm4x8(vec4(swing, (height - BODY_LOWEST) / 4.0, scale / 4.0, (lean + 2.0) / 3.0)));
}
#endif

#ifdef USE_FREED

/* One bit for each slot whose walker died in this tick, then numbers for free_slots.glsl */
layout (std430, binding = 10) buffer Freed { uint freed[]; };		// not the bodies of the grid: see tick in GpuCrowd.cpp
#endif

#ifdef USE_GIANTS

/*
Where the giants are, in cells of 4 blocks: only they touch somebody from 2 blocks away, so all the others look at the blocks
next to them, then here. A list for each cell, made again in each tick. In whose order is luck: nothing may depend on it.
giants: how many, then the first one of each cell, then 3 numbers for each giant: its body, its block, the next one.
0 ends a list, so they are numbered from 1.
*/
#define GIANT_CELL	4

layout (std430, binding = 13) buffer Giants { uint giants[]; };		// not the bullets: see push_all

int		giants_side()
{
	return (cells_side + GIANT_CELL - 1) / GIANT_CELL;
}

uint	giant_place(uint giant)
{
	return uint(giants_side() * giants_side()) + 1u + (giant - 1u) * 3u;
}
#endif

#ifdef USE_EVENTS

/* What the CPU must know, sent back some ticks later. Numbered from the start, as in t_snapshot */
#define MAX_DEATHS		512
#define MAX_IMPACTS		128
#define HAS_BODY		(1u << 31)	// in the id of a death

struct Death
{
	vec2	pos;
	float	yaw;
	float	phase;
	vec3	velocity;
	float	swing;
	float	hit;
	float	scale;
	uint	id;
	float	raise;
};

struct Impact
{
	vec2	pos;
	uint	wall;
	uint	tick;
};

layout (std430, binding = 14) buffer Events
{
	uint	death_count;
	uint	impact_count;
	uint	free_count;				// slots given back: the end of their queue
	uint	blows;					// that the player received, BLOW_UNIT for a walker
	uint	spit_hits;				// the same, one for each
	uint	deaths_before;			// death_count at the start of the tick
	uint	puddle_hits;			// ticks when the player stood in a puddle
	uint	puddle_last;			// the last one of them, + 1: many puddles count for one
	uint	burst_hits;				// the power of the bursts on the player, BLOW_UNIT
	uint	body_count;				// bodies since the start: they take their places in turn
	uint	unused_event[2];
	Death	deaths[MAX_DEATHS];
	Impact	impacts[MAX_IMPACTS];
};
#endif

#ifdef USE_HUNT

/*
Where each camp is, see ECS.hpp. In the cells of the grid: nobody needs them before the walkers have moved.
3 numbers for each camp of each cell: how many, and the sum of their places. The cells are the ones of the world, from the window.
*/
#define HUNT_CELL		4
#define HUNT_UNIT		256.0

ivec2	hunt_corner()
{
	return land_corner >> 2;
}

/* -1: out of the window */
int		hunt_place(ivec2 cell, uint camp)
{
	const int side = cells_side / HUNT_CELL + 1;

	cell -= hunt_corner();
	if (cell.x < 0 || cell.y < 0 || cell.x >= side || cell.y >= side)
		return -1;
	return ((cell.x * side + cell.y) * 2 + int(camp)) * 3;
}
#endif

#ifdef USE_POISON

/* How much gas in each block, 16 bits for each. See Poison.hpp */
#define POISON_SIDE	256
#define POISON_FELT	128.0		// see ECS.hpp

layout (std430, binding = 10) readonly buffer Poison { uint poison[]; };

int		poison_at(vec2 pos, ivec2 corner)
{
	const ivec2 cell = ivec2(floor(pos)) - corner;

	if (any(lessThan(cell, ivec2(0))) || any(greaterThanEqual(cell, ivec2(POISON_SIDE))))
		return 0;
	const int place = cell.x * POISON_SIDE + cell.y;
	return int(poison[place >> 1] >> ((place & 1) * 16) & 0xffffu);
}
#endif
