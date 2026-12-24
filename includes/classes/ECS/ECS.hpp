#ifndef ECS_HPP
#define ECS_HPP

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cstdint>
#include <mutex>
#include <vector>
#include <glm/glm.hpp>
#include <classes/ECS/Blast.hpp>
#include <classes/ECS/Crowd.hpp>
#include <classes/ECS/Flow.hpp>
#include <classes/ECS/Pierce.hpp>
#include <classes/ECS/Tiles.hpp>
#include <classes/ECS/Poison.hpp>
#include <classes/ECS/Workers.hpp>

/*
2D ECS, written C style : plain structs, flat arrays and functions.

- An entity is an index. mask[id] says which components it has, 0 = free slot.
- A component is an array, indexed by the entity id.
- A system is a function that loops on the entities having some components :

	static void	sys_fall(t_ecs *ecs)
	{
		ECS_EACH(ecs, id, COMP_POSITION | COMP_VELOCITY)
			ecs->position[id] += ecs->velocity[id].v * ECS_DT;
	}

To add a component : a COMP_ bit, a struct, an array in t_ecs, its reset in ecs_spawn.
To add a system    : a function and its line in g_systems (Systems.cpp), in the order they run.
To add an entity   : an ecs_spawn_xxx function that calls ecs_spawn, then fills the components.

The simulation is a top view : position.x is the world X, position.y is the world Z.
The ground is read through ecs->tiles (Tiles.hpp), never from the chunks directly.
*/

#ifndef ECS_MAX_ENTITIES				// bench/chase_bench.cpp needs more
# define ECS_MAX_ENTITIES	65536
#endif
#define ECS_MAX_COMMANDS	64
#define ECS_MAX_SYSTEMS	32
#define ECS_TICK_RATE		20
#define ECS_DT				(1.0f / ECS_TICK_RATE)

enum e_component
{
	COMP_POSITION	= 1 << 0,
	COMP_VELOCITY	= 1 << 1,
	COMP_ROTATION	= 1 << 2,
	COMP_COLLIDER	= 1 << 3,	// blocked by the terrain
	COMP_PUSH		= 1 << 4,	// pushed by the other entities
	COMP_CHASE		= 1 << 5,
	COMP_HEALTH		= 1 << 6,
	COMP_BOMB		= 1 << 7,
	COMP_NEW		= 1 << 8,	// set by ecs_spawn, until sys_unstick has seen it
	COMP_RENDER		= 1 << 9,
	COMP_BULLET		= 1 << 11,
	COMP_SPIT		= 1 << 12,	// flies to the player, uses v and range of t_bullet
	COMP_DEAD		= 1 << 10	// set by ecs_kill, removed at the end of the tick
};

enum e_model
{
	MODEL_WALKER,
	MODEL_BOMB,
	MODEL_BULLET,
	MODEL_SPIT,
	MODEL_BODY,			// a dead walker: only the GPU has some, see bodies_time
	MODEL_COUNT
};

/*** Components ***/

typedef struct s_velocity
{
	glm::vec2	v;			// blocks per second
	float		drag;		// part of the speed lost per second
}	t_velocity;

typedef struct s_rotation
{
	float	yaw;			// radians, 0 looks at +y
	float	target;
	float	turn_speed;		// radians per second
}	t_rotation;

typedef struct s_collider
{
	float		radius;		// half size of the box, 0.5 max
	glm::bvec2	hit;		// axis blocked by the terrain during the last move
	float		squeeze;	// it takes less room for the other entities, not for the walls. 0: normal
}	t_collider;

typedef struct s_chase
{
	float		speed;
	float		detour_time;	// > 0 : walking around an obstacle
	glm::vec2	detour_dir;
	float		stuck_time;		// how long it has been against a wall without moving (CHASE_FLOW). Under 0: it climbs out of the ground
	int			attack;			// ticks since it started one, 0: it does not attack
	bool		fights;			// it touches somebody of the other camp
	uint8_t		healers;		// of its camp, that it touches
}	t_chase;

/*
An attack: the arms go up, come down on the player, then it waits. In ticks since the start.
The blow only counts if the player is still there when the arms are down.
*/
#define ATTACK_UP		10
#define ATTACK_BLOW		13
#define ATTACK_END		20
#define ATTACK_REACH	0.4f		// blocks between the two bodies
#define BLOW_UNIT		1024		// the blow of a walker. The other kinds: by their weight

/* How high the arms are, 0..1 */
inline float	attack_raise(int attack)
{
	if (attack <= ATTACK_UP)
		return (float)attack / ATTACK_UP;
	return glm::max(0.0f, 1 - (float)(attack - ATTACK_UP) / (ATTACK_BLOW - ATTACK_UP));
}

typedef struct s_health
{
	float	hp;
	float	hurt_time;		// > 0 : flashes red
	/* what the last hit does to the body if it kills, see t_death */
	float	up;
	float	hit;
	int		burn;			// ticks before the fire goes out, 0: it does not burn
}	t_health;

typedef struct s_bomb
{
	float	fuse;			// seconds left
	t_blast	blast;
}	t_bomb;

#define BULLET_HITS	32			// a bullet is never inside of more entities than this at once

#define BULLET_HEIGHT	0.85f		// in blocks: lower than the walls that stop them

typedef struct s_bullet
{
	glm::vec2	v;			// blocks per second. No COMP_VELOCITY : nothing pushes or slows a bullet
	float		range;		// blocks left
	float		damage;		// of a spit: the length of its way
	t_pierce_odds	pierce;	// its chance to go through each entity
	int			hit_count;
	uint32_t	hits[BULLET_HITS];	// the birth of the last entities it hit : one is hurt once, even over several ticks
}	t_bullet;

typedef struct s_render
{
	int		model;
	float	scale;
	float	phase;			// walk cycle, radians
	float	swing;			// limb amplitude, 0..1
}	t_render;

/* How the walkers find the player, see docs/pathfinding.md */
enum e_chase
{
	CHASE_LINE,			// straight, and around what blocks them for a moment
	CHASE_FLOW,			// follow the flow field (Flow.hpp), straight where it does not know
	CHASE_COUNT
};

/*
The kinds of enemies. Their size on the screen and the rhythm of their legs come from the radius, their weight too.
radius: 0.45 at most, but for the giants. The grid looks one block around, and two as soon as there was a giant: two bodies
must not touch from further (Crowd.cpp).
*/
#define PLAYER_RADIUS	0.3f		// for the entities. Against the blocks it is player.collision_radius, smaller
#define WALKER_RADIUS	0.35f		// the model has this size at a scale of 1
#define WALL_RADIUS		0.45f		// the most against the blocks: a giant goes where the others go, its sides enter the walls

enum e_walker_kind
{
	KIND_RUNNER,
	KIND_BRUTE,
	KIND_GIANT,
	KIND_WALKER,		// the last one: all the others
	KIND_COUNT
};

typedef struct s_walker_kind
{
	float	radius;
	float	speed;			// times walker_speed
	float	health;			// times walker_health
}	t_walker_kind;

extern const t_walker_kind	g_walker_kinds[KIND_COUNT];

inline float	wall_radius(float radius)
{
	return glm::min(radius, WALL_RADIUS);
}

/*** What can be changed, before the ECS starts (see Params.hpp) ***/

typedef struct s_ecs_settings
{
	int			walker_runners = 0;					// %, small and fast
	int			walker_brutes = 0;					// %, big, slow and hard to kill
	int			walker_giants = 0;					// %, wider than a block. They make the pushes of everybody slower
	float		walker_health = 1;					// less than the damage of any gun: one hit kills
	glm::vec2	walker_speed = glm::vec2(2.5f, 4);	// slowest, fastest. Blocks per second
	float		walker_damage = 0;					// of a blow to the player, 0: they do not attack
	int			chase = CHASE_FLOW;					// e_chase
	int			flow_radius = 128;					// blocks around the player, FLOW_MAX_RADIUS at most
	int			flow_far = 0;						// the same for the field of a t_far_flow, FLOW_FAR_RADIUS at most. 0: none
	float		bomb_fuse = 2;						// seconds
	t_blast		bomb_blast = {3.5f, 8, 3};			// disc, length and width of the cross
	float		bomb_damage = 200;					// at its center, less further
	float		poison_damage = 0;					// of the gas that a bomb leaves, hp per second. 0: no gas
	int			leapers = 0;						// %, they leap over the others now and then
	int			wary = 0;							// %, they go around the poison. The other ones do not care
	float		poison_time = 6;					// seconds, until a third of it is left
	float		bomb_push = 12;						// blocks per second, at its center
	/* fire: a bomb starts it, then a walker that burns gives it to who it touches */
	float		burn_time = 0;						// seconds, 0: nobody burns
	float		burn_damage = 0.5f;					// per second
	float		burn_spread = 2;					// how many times per second it is given to somebody who stays close
	/* some of them spit from far, where the player is: it can walk away, or hide behind a block */
	int			spitters = 0;						// %
	float		spit_damage = 5;
	float		spit_range = 20;					// blocks
	float		spit_every = 3;						// seconds
	float		puddle_time = 0;					// seconds that a spit stays on the ground, 0: it does not
	float		puddle_damage = 10;					// per second to a player that stands in one, or in many
	/* some of them explode when they die, and kill others that explode too */
	int			exploders = 0;						// %
	float		burst_damage = 50;					// at its center, less further. To the player too
	float		rise_time = 0;						// seconds to climb out of the ground when they appear, 0: they are just there
	float		stagger_time = 0;					// seconds that a hit stops a walker, 0: it only flashes
	/* two camps: they all want the player, and hurt each other when they meet */
	int			rivals = 0;							// % in the second camp
	float		rival_damage = 10;					// per second, to each enemy that it touches. More for the brutes
	float		hunt_range = 0;						// blocks, they go to enemies that are closer than this and than the player. HUNT_CELL to be sure to see them
	int			healers = 0;						// %, they give life to the ones of their camp that they touch
	float		heal_power = 10;					// per second, from each healer
	/* the GPU only: the dead that are too far, or too many, for a ragdoll also stay on the ground */
	float		bodies_time = 0;					// seconds, 0: they disappear at once
	int			threads = 0;						// that share a tick. 0: as many as the CPU has. Changes nothing else
}	t_ecs_settings;

/* The light of a walker that burns: never more than FLASH_FIRE, and more than this is the red of a hit */
#define FLASH_FIRE	0.7f

inline float	burn_light(int tick, int id)
{
	return 0.45f + 0.2f * sinf((tick + id % 64) * 1.9f);
}

#define SPIT_SPEED		12.0f		// blocks per second
#define SPIT_RADIUS		0.15f
#define SPIT_CLOSE		2.0f		// blocks: closer than this it uses its arms

#define PUDDLE_RADIUS	0.5f
#define PUDDLE_SCALE	4.0f		// of the pose of a spit, for this radius: see splat in shaders/entity/instance.glsl
#define PUDDLE_FLASH	0.1f

/* A spit on the ground has a way left under 0: minus the ticks before it is gone */
inline int		puddle_ticks(const t_ecs_settings *settings)
{
	return (int)(settings->puddle_time * ECS_TICK_RATE + 0.5f);
}

/* It gets smaller in its last second */
inline float	puddle_scale(float ticks)
{
	return PUDDLE_SCALE * glm::min(1.0f, ticks / ECS_TICK_RATE);
}

inline int		spit_period(const t_ecs_settings *settings)
{
	return glm::max(1, (int)(settings->spit_every * ECS_TICK_RATE + 0.5f));
}

/* Is it a spitter, and is it its turn ? They do not all spit in the same tick */
inline bool		spits_now(const t_ecs_settings *settings, uint32_t tick, uint32_t id)
{
	return (int)(id * 37 % 100) < settings->spitters && (tick + id + id / 100) % spit_period(settings) == 0;
}

/* It goes up, then falls on the ground. left: of its way */
inline float	spit_height(float left, float way)
{
	const float done = 1 - left / way;

	return 1.3f * (1 - done) + 4 * done * (1 - done) * glm::min(1.5f, way * 0.08f);
}

/*
Who dies in a tick hurts the ones around in the next one: a chain goes one step further per tick, whatever the order of the work.
The bursts are kept in lists by cells of the world, as in shaders/crowd/common.glsl.
*/
#define BURST_RADIUS	2.0f		// blocks
#define BURST_PUSH		6.0f		// blocks per second, at its center
#define BURST_FASTEST	20.0f		// many bursts at once do not throw a walker faster than this
#define BURST_CELL		4			// blocks: the ones that touch somebody are in 2 x 2 cells at most
#define BURST_SIDE		256			// cells. Further than that the same ones are used again: the distance says who is close

inline bool		explodes(const t_ecs_settings *settings, uint32_t id)
{
	return (int)(id * 59 % 100) < settings->exploders;
}

/* 1 at its center, 0 at its end */
inline float	burst_power(float dist)
{
	return glm::max(0.0f, 1 - dist / BURST_RADIUS);
}

#define FIGHT_REACH		0.08f		// blocks between two bodies: less than PAIR_MARGIN in Crowd.cpp

/* t_health.hurt_time after a bullet or an explosion. flash: how long it is red anyway */
inline float	hurt_for(const t_ecs_settings *settings, float flash)
{
	return glm::max(flash, settings->stagger_time);
}

/* A hit stopped it: it does not walk, attack or spit */
inline bool		staggers(const t_ecs_settings *settings, float hurt_time)
{
	return settings->stagger_time > 0 && hurt_time > 0;
}

/* t_pose.flash of who was hit. It goes down to FLASH_STAGGER while it stands up again: the display knows how much it leans */
#define FLASH_STAGGER	0.72f		// more than FLASH_FIRE

inline float	hurt_light(const t_ecs_settings *settings, float hurt_time)
{
	if (settings->stagger_time <= 0)
		return 1;
	return glm::mix(FLASH_STAGGER, 1.0f, glm::min(1.0f, hurt_time / settings->stagger_time));
}

#define RISE_ARMS		0.3f		// seconds, at the end: it is out, and its arms go down

/* t_pose.raise of who still climbs for this time: the arms come first */
inline float	rise_raise(const t_ecs_settings *settings, float left)
{
	if (left <= RISE_ARMS)
		return left / RISE_ARMS;
	return glm::min(2.0f, 1 + (left - RISE_ARMS) / glm::max(settings->rise_time - RISE_ARMS, 0.1f));
}

/* 1: in the second camp */
inline int		camp_of(const t_ecs_settings *settings, uint32_t id)
{
	return (int)(id * 73 % 100) < settings->rivals;
}

/*
A leap only depends on the number of the walker and on the tick: there is nothing to remember, and the GPU finds the same.
In the air it is faster and touches nobody. The walls still stop it
*/
#define LEAP_PERIOD		60			// ticks
#define LEAP_TICKS		12			// in the air
#define LEAP_SPEED		2.0f		// times its own

/* 0: on the ground, else since when it is in the air */
inline int		leap_tick(const t_ecs_settings *settings, uint32_t tick, uint32_t id)
{
	const int phase = (tick + id * 13) % LEAP_PERIOD;

	return phase < LEAP_TICKS && (int)(id * 7 % 100) < settings->leapers ? phase : 0;
}

/* 0..1, 1 at the top. What it is in blocks: LEAP_HEIGHT in pose.glsl */
inline float	leap_height(int leap)
{
	const float part = (float)leap / LEAP_TICKS;

	return 4 * part * (1 - part);
}

inline bool		is_wary(const t_ecs_settings *settings, uint32_t id)
{
	return (int)(id * 47 % 100) < settings->wary;
}

/* Less poison than this between the two sides of a walker: it does not feel it */
#define POISON_FELT		(POISON_FULL / 32)

/* What the poison does in a tick to who stands in this much of it. In 1/1024 of a hp, as on the GPU: the same for both */
inline int		poison_power(const t_ecs_settings *settings)
{
	return (int)(glm::min(settings->poison_damage, 1000.0f) * ECS_DT * 1024 + 0.5f);
}

/*
Where each camp is, for the ones that hunt: how many and the sum of their places, in cells of HUNT_CELL blocks. A walker looks at
its cell and the 8 around. Sums of integers: the threads and the GPU find the same.
*/
#define HUNT_CELL		4
#define HUNT_SIDE		256			// cells, then they are used again: 1024 blocks
#define HUNT_UNIT		256.0f		// of a block, in the sums
#define HUNT_MOST		8			// blocks, what the cells around can show

typedef struct s_hunt_cell
{
	int	count;
	int	x;							// from the corner of the cell, HUNT_UNIT
	int	y;
}	t_hunt_cell;

inline bool		heals(const t_ecs_settings *settings, uint32_t id)
{
	return (int)(id * 83 % 100) < settings->healers;
}

/* For the display. 1: the second camp, 2: a healer */
inline int		clothes_of(const t_ecs_settings *settings, uint32_t id)
{
	return camp_of(settings, id) | (heals(settings, id) ? 2 : 0);
}

/* It swells and shrinks: this is how the player knows */
inline float	exploder_swell(int tick, int id)
{
	return 1.08f + 0.08f * sinf((tick + id % 64) * 0.9f);
}

typedef struct s_burst
{
	glm::vec2	pos;
	int			next;				// in the same cell, -1: the last one
}	t_burst;

inline int		burn_ticks(const t_ecs_settings *settings)
{
	return (int)(settings->burn_time * ECS_TICK_RATE + 0.5f);
}

/* In one tick, for somebody who touches a fire */
inline float	burn_chance(const t_ecs_settings *settings)
{
	return settings->burn_spread * ECS_DT;
}

/*** What the render thread sees ***/

typedef struct s_pose
{
	float		height;			// above the ground, in blocks
	glm::vec2	pos;
	float		yaw;
	float		phase;
	float		swing;
	float		scale;
	float		flash;		// 0..1
	float		raise;		// of the arms of a walker that attacks, 0..1. To 2: it is in the ground, the arms up. Under 0: in the air, see leap_height
	int			clothes;	// see clothes_of
}	t_pose;

/* A bomb that blew up, for the smoke and the sounds */
#define ECS_MAX_EXPLOSIONS	64

typedef struct s_explosion
{
	glm::vec2	pos;
	t_blast		blast;
	float		push;			// blocks per second, at its center
}	t_explosion;

/* A walker that just died: its body is not an entity any more, see Ragdoll.hpp */
#define ECS_MAX_DEATHS		512

typedef struct s_death
{
	glm::vec2	pos;
	float		yaw;
	float		phase;			// of its walk
	float		swing;
	float		scale;
	glm::vec3	velocity;		// blocks per second, y up
	float		hit;			// height of the bullet, 0: its whole body was thrown
	float		raise;			// of its arms, see t_pose
	bool		burst;			// it exploded
	bool		has_body;		// the GPU draws it: no ragdoll
	int			clothes;		// see clothes_of
}	t_death;

/* A bullet that touched something, for the dust and the sounds */
#define ECS_MAX_IMPACTS		128

typedef struct s_impact
{
	glm::vec2	pos;
	bool		wall;			// or an entity
}	t_impact;

typedef struct s_snapshot
{
	int										count;
	std::chrono::steady_clock::time_point	time;
	int										model[ECS_MAX_ENTITIES];
	t_pose									prev[ECS_MAX_ENTITIES];
	t_pose									curr[ECS_MAX_ENTITIES];
	/* since the start. The explosion n is in explosions[n % ECS_MAX_EXPLOSIONS], for the last ones */
	int										explosion_count;
	t_explosion								explosions[ECS_MAX_EXPLOSIONS];
	int										impact_count;		// the same
	t_impact								impacts[ECS_MAX_IMPACTS];
	uint32_t								blows;				// that the player received, in BLOW_UNIT
	uint32_t								spit_hits;
	uint32_t								puddle_hits;
	uint32_t								burst_hits;			// the power of all of them on the player, in BLOW_UNIT
	int										death_count;
	t_death									deaths[ECS_MAX_DEATHS];
	std::vector<t_poison_cloud>				poison;
}	t_snapshot;

/*** Orders sent by the main thread ***/

enum e_command
{
	CMD_WALKERS,
	CMD_BOMB,
	CMD_SHOT,
	CMD_CHASE,
	CMD_SETTINGS,
	CMD_CLEAR
};

/* What comes out of a gun, once */
typedef struct s_shot
{
	glm::vec2	pos;
	glm::vec2	dir;			// length of 1
	int			bullets;
	float		spread;			// radians, on each side
	float		speed;			// blocks per second
	float		range;			// blocks
	float		damage;			// of each bullet
	glm::vec3	muzzle;			// from pos, y up: where the bullets are first drawn
	t_pierce	pierce;			// how many entities a bullet goes through
}	t_shot;

typedef struct s_command
{
	int			type;
	int			count;
	glm::vec2	pos;
	float		radius;
	t_shot		shot;
	t_ecs_settings	settings;
}	t_command;

/*
Who moves the walkers and the bullets in place of the ECS: the GPU (GpuCrowd.hpp). The ECS keeps the orders, the bombs,
the digging and the flow field, and does not know who the driver is. NULL: the ECS does everything.
*/
typedef struct s_driver
{
	void	*ctx;
	void	(*add_walkers)(void *ctx, int count, glm::vec2 pos, float radius);
	void	(*add_bullets)(void *ctx, struct s_ecs *ecs, const t_shot *shot);
	void	(*add_blast)(void *ctx, const t_explosion *explosion);
	void	(*clear)(void *ctx);
	/* after the systems. It adds the deaths and the impacts to the ones of the ECS, for the snapshot */
	void	(*tick)(void *ctx, struct s_ecs *ecs);
}	t_driver;

typedef struct s_ecs
{
	/*** only the ECS thread touches these ***/

	t_ecs_settings	settings;

	int			end;							// every used id is < end
	int			free_count;
	int			free_ids[ECS_MAX_ENTITIES];
	uint32_t	mask[ECS_MAX_ENTITIES];
	uint32_t	birth[ECS_MAX_ENTITIES];		// its number since the start: an id is used again, this is not
	uint32_t	births;

	glm::vec2	position[ECS_MAX_ENTITIES];
	t_velocity	velocity[ECS_MAX_ENTITIES];
	t_rotation	rotation[ECS_MAX_ENTITIES];
	t_collider	collider[ECS_MAX_ENTITIES];
	t_chase		chase[ECS_MAX_ENTITIES];
	t_health	health[ECS_MAX_ENTITIES];
	t_bomb		bomb[ECS_MAX_ENTITIES];
	t_bullet	bullet[ECS_MAX_ENTITIES];
	t_render	render[ECS_MAX_ENTITIES];
	t_pose		last_pose[ECS_MAX_ENTITIES];	// in the last snapshot

	const t_driver	*driver;
	glm::vec2	player;
	uint32_t	random;
	t_tiles		tiles;
	t_flow		flow;
	t_far_flow	far_flow;
	t_poison	poison;
	t_crowd		crowd;
	int			chase_changes;		// CMD_CHASE received
	t_workers	workers;
	uint32_t	unstick_stamp;					// of the tiles, when sys_unstick looked at everybody
	uint32_t	tick;							// how many were done
	int			explosion_count;
	t_explosion	explosions[ECS_MAX_EXPLOSIONS];
	int			impact_count;
	t_impact	impacts[ECS_MAX_IMPACTS];
	uint32_t	blows;							// that the player received since the start, in BLOW_UNIT
	uint32_t	spit_hits;						// the same, one for each
	uint32_t	puddle_hits;					// ticks when the player stood in a puddle
	uint32_t	burst_hits;						// the power of all the bursts on the player, in BLOW_UNIT
	std::vector<t_hunt_cell>	hunt_cells;		// 2 for each cell, one for each camp. Empty until somebody hunts
	std::vector<t_burst>	bursts;				// of the last tick
	std::vector<int>		burst_cells;		// the first one of each cell, -1: none. Empty until the first burst
	int			death_count;
	t_death		deaths[ECS_MAX_DEATHS];
	float		system_us[ECS_MAX_SYSTEMS + 1];		// how long each one took in the last tick, then the snapshot

	/*** shared with the main thread, behind the mutex ***/

	std::mutex	mutex;
	glm::vec2	input_player;
	int			command_count;
	t_command	commands[ECS_MAX_COMMANDS];

	/*
	Three snapshots : one being written, one ready, one being read.
	Only these numbers are swapped behind the mutex, nobody waits for a copy.
	*/
	int			write_slot;
	int			ready_slot;
	int			read_slot;
	bool		ready_is_new;
	t_snapshot	snapshots[3];

	std::atomic<bool>	stop;
}	t_ecs;

/*** Life of the ECS ***/

t_ecs	*ecs_create(t_terrain terrain);
void	ecs_free(t_ecs *ecs);
void	ecs_tick(t_ecs *ecs);
void	ecs_run(t_ecs *ecs);		// thread loop, until ecs_stop
void	ecs_stop(t_ecs *ecs);
/* The walkers and the bullets of the ECS leave it: the driver must have copied them */
void	ecs_set_driver(t_ecs *ecs, const t_driver *driver);

/*** Entities : ECS thread only, or before it starts ***/

int		ecs_spawn(t_ecs *ecs, uint32_t mask, glm::vec2 pos);	// -1 if full
int		ecs_spawn_walker(t_ecs *ecs, glm::vec2 pos);
/* A dice from 0 to 100 gives this kind when it is under this number, and not under the one of the kind before */
float	walker_kind_dice(const t_ecs_settings *settings, int kind);
float	walker_full_health(const t_ecs_settings *settings, float radius);		// its kind is known by its radius
void	ecs_spawn_walkers(t_ecs *ecs, int count, glm::vec2 pos, float radius);
int		ecs_spawn_bomb(t_ecs *ecs, glm::vec2 pos);
void	ecs_spawn_bullets(t_ecs *ecs, const t_shot *shot);
/* way: how far it goes, blocks */
void	ecs_spawn_spit(t_ecs *ecs, glm::vec2 from, glm::vec2 dir, float way);
void	ecs_kill(t_ecs *ecs, int id);
inline int	burst_cell(glm::ivec2 cell)
{
	return (cell.x & (BURST_SIDE - 1)) * BURST_SIDE + (cell.y & (BURST_SIDE - 1));
}
void	bursts_forget(t_ecs *ecs);
int		ecs_count(const t_ecs *ecs, uint32_t mask);
float	ecs_random(t_ecs *ecs, float min, float max);
/* The same for a system that runs on several threads: only depends on the entity and the tick. salt: when one needs several */
float	ecs_random_of(const t_ecs *ecs, int id, int salt, float min, float max);

/* Alive, with all these components */
static inline bool	ecs_has(const t_ecs *ecs, int id, uint32_t mask)
{
	return (ecs->mask[id] & (mask | COMP_DEAD)) == mask;
}

/* for each id with these components : ECS_EACH(ecs, id, COMP_POSITION | COMP_BOMB) { ... } */
#define ECS_EACH(ecs, id, components) \
	for (int id = 0; id < (ecs)->end; id++) \
		if (ecs_has(ecs, id, components))

/*
The same on all the threads, for the systems where an entity only writes its own components:

	ecs_each_parallel(ecs, COMP_POSITION | COMP_BOMB, [=](int id) { ... });
*/
#define ECS_GRAIN	8192		// entities in a task, power of 2

template <typename F>
void	ecs_each_parallel(t_ecs *ecs, uint32_t components, F work)
{
	workers_for(&ecs->workers, ecs->end, ECS_GRAIN, [&](int begin, int end) {
		for (int id = begin; id < end; id++)
			if (ecs_has(ecs, id, components))
				work(id);
	});
}

/*** Main thread ***/

void	ecs_set_player(t_ecs *ecs, glm::vec2 pos);

/* Orders for the next tick, false if there are already too many */
bool	ecs_send_walkers(t_ecs *ecs, int count, glm::vec2 pos, float radius);
bool	ecs_send_bomb(t_ecs *ecs, glm::vec2 pos);
bool	ecs_send_shot(t_ecs *ecs, const t_shot *shot);
bool	ecs_send_chase(t_ecs *ecs, int chase, int flow_radius);		// e_chase
/* All of them, in the middle of a game. The threads and what a walker is born with only count for what comes later */
bool	ecs_send_settings(t_ecs *ecs, const t_ecs_settings &settings);
bool	ecs_send_clear(t_ecs *ecs);

/*
The last snapshot, valid until the next call. Only one thread may read them.
blend is where we are between prev (0) and curr (1).
*/
const t_snapshot	*ecs_read_snapshot(t_ecs *ecs, float *blend);

/*
For each explosion, impact or death that was not seen yet. Some snapshots are never read,
so they are numbered: none is missed, and each one is seen once.

	ECS_EACH_NEW(snapshot, explosion, ECS_MAX_EXPLOSIONS, seen, i)
		do_something(&snapshot->explosions[i]);
	seen = snapshot->explosion_count;
*/
#define ECS_EACH_NEW(snapshot, event, room, seen, i) \
	for (int n_ = std::max((seen), (snapshot)->event##_count - (room)), i = n_ % (room); \
		n_ < (snapshot)->event##_count; n_++, i = n_ % (room))

#endif
