#ifndef GPU_CROWD_HPP
#define GPU_CROWD_HPP

#include <cstdint>
#include <cstddef>
#include <deque>
#include <vector>
#include <glad/glad.h>
#include <glm/glm.hpp>
#include <classes/ECS/ECS.hpp>

/*
The walkers and the bullets of the ECS, on the GPU: docs/gpu.md.

	crowd = gpu_crowd_create(ecs, 1000000, 43, settings);		takes the walkers of the ECS, and becomes its driver
	ecs_tick(ecs);												as before: orders, bombs, digging and snapshot too

ecs_tick must be called by the thread that has the OpenGL context: no ecs_run. It returns before the GPU is done.
The walkers never come back to the CPU, only the events do (deaths, impacts), some ticks later: nobody waits.
To draw them: the two last poses are in buffers[BUF_POSE_LAST] and buffers[BUF_POSE].
*/
#define GPU_CROWD_MAX_DELAY		3
#define GPU_CROWD_MAX_WALKERS	(1 << 21)	// ID_BITS of common.glsl
#define GPU_CROWD_MAX_BATCHES	16		// groups of new walkers in one tick, the others wait
#define GPU_CROWD_MAX_BLASTS	8		// in one tick
#define GPU_CROWD_MAX_BULLETS	16384		// that fly at once. A power of 2, MAX_BULLETS in common.glsl
#define GPU_CROWD_MAX_SPITS		262144		// a ring: a spit disappears if this many others start while it flies, or lies
#define GPU_CROWD_MAX_DEATHS	512
#define GPU_CROWD_MAX_IMPACTS	128

/* The passes, in the order they run */
enum e_pass
{
	PASS_SPAWN,
	PASS_WALK,
	PASS_COUNT_CELLS,
	PASS_SUM_CELLS,
	PASS_SCATTER,
	PASS_PUSH,
	PASS_LEAVE,
	PASS_BULLET,
	PASS_FINISH,
	PASS_BODY,
	PASS_SPIT,
	PASS_EVENTS,
	PASS_COUNT
};
extern const char	*const g_pass_names[PASS_COUNT];

typedef struct s_gpu_crowd_settings
{
	int		delay = 1;					// ticks before the events are read. Always the same, so a run can be done again
	int		push_passes = 8;			// 4 on the CPU. Why twice more: docs/gpu.md
	bool	grid_each_pass = false;		// sort again before each push, as the CPU does
	float	relax = 1;
	float	average = 0;				// 0: pushes are added, 1: their mean
	bool	bullets_in_order = true;
	bool	timers = true;
	int		bodies = 0;					// of the dead, at once. The oldest one leaves its place. See bodies_time
}	t_gpu_crowd_settings;

/*** The same bytes as in the shaders ***/

typedef struct s_gpu_blast
{
	glm::vec2	pos;
	float		radius;
	float		reach;
	float		half_width;
	float		push;
	float		damage;
	float		unused;
}	t_gpu_blast;

typedef struct s_gpu_batch
{
	glm::vec2	pos;
	float		radius;
	int			end;
}	t_gpu_batch;

typedef struct s_gpu_tick
{
	glm::vec2	player;
	int			tick;
	int			count;
	int			land_chunks;
	int			cells_side;
	int			flow_side;
	int			blast_count;
	glm::ivec2	land_corner;
	glm::ivec2	land_first;
	glm::ivec2	flow_corner;
	int			batch_count;
	int			spawn_count;
	int			spawn_first;
	int			capacity;
	float		relax;
	float		average;
	glm::vec2	walker_speed;
	int			walker_hp;
	int			bullet_slots;
	glm::vec4	kinds[KIND_COUNT];
	int			squeeze_end;
	int			attacks;
	int			far_side;
	int			far_first;
	glm::ivec2	far_corner;
	int			burn_ticks;
	int			burn_damage;
	float		burn_chance;
	int			spitters;
	int			spit_period;
	int			ecs_tick;
	float		spit_range;
	int			first_spit;
	int			max_spits;
	int			reach;
	int			puddle_ticks;
	int			exploders;
	float		burst_damage;
	int			bursts_on;
	int			body_ticks;
	int			max_bodies;
	int			first_body;
	int			first_bullet;
	int			rivals;
	int			rival_damage;
	int			healers;
	int			heal_power;
	float		rise_time;
	float		stagger_time;
	float		hunt_range;
	int			poison_power;
	glm::ivec2	poison_corner;
	glm::ivec2	poison_felt_corner;
	int			wary;
	int			leapers;
	int			unused[2];
	t_gpu_blast	blasts[GPU_CROWD_MAX_BLASTS];
	t_gpu_batch	batches[GPU_CROWD_MAX_BATCHES];
}	t_gpu_tick;

typedef struct s_gpu_bullet
{
	glm::vec2		pos;
	glm::vec2		v;
	float			range;
	float			damage;
	t_pierce_odds	pierce;
	int				hit_count;
	uint32_t		seed;
	uint32_t		hits[BULLET_HITS];
}	t_gpu_bullet;

#define HAS_BODY	(1u << 31)		// in the id

typedef struct s_gpu_death
{
	glm::vec2	pos;
	float		yaw;
	float		phase;
	glm::vec3	velocity;
	float		swing;
	float		hit;
	float		scale;
	uint32_t	id;
	float		raise;
}	t_gpu_death;

typedef struct s_gpu_impact
{
	glm::vec2	pos;
	uint32_t	wall;
	uint32_t	tick;
}	t_gpu_impact;

/* glsl puts a vec3 every 16 bytes: velocity is at 16, so swing fits behind it */
static_assert(offsetof(t_gpu_death, velocity) == 16 && sizeof(t_gpu_death) == 48, "t_gpu_death");

typedef struct s_gpu_events
{
	uint32_t		death_count;
	uint32_t		impact_count;
	uint32_t		free_count;
	uint32_t		blows;
	uint32_t		spit_hits;
	uint32_t		deaths_before;
	uint32_t		puddle_hits;
	uint32_t		puddle_last;
	uint32_t		burst_hits;
	uint32_t		body_count;
	uint32_t		unused[2];
	t_gpu_death		deaths[GPU_CROWD_MAX_DEATHS];
	t_gpu_impact	impacts[GPU_CROWD_MAX_IMPACTS];
}	t_gpu_events;

typedef struct s_gpu_pose
{
	glm::vec2	pos;
	uint32_t	angles;
	uint32_t	looks;
}	t_gpu_pose;

/*** ***/

/* A chunk as it was sent. The slot of a chunk only depends on its place in the world, modulo the window */
typedef struct s_gpu_chunk
{
	t_tile_rows	rows;
	uint32_t	loaded;
}	t_gpu_chunk;

enum e_crowd_buffer
{
	BUF_POSITION,
	BUF_VELOCITY,
	BUF_ANIM,
	BUF_CHASE,
	BUF_HEALTH,
	BUF_POSE,			// this one and the next one change places at each tick
	BUF_POSE_LAST,
	BUF_TILES,
	BUF_FLOW,
	BUF_CELLS,
	BUF_BODIES,			// the same for each push
	BUF_BODIES_OUT,
	BUF_BODY_VELOCITY,
	BUF_BULLETS,
	BUF_EVENTS,
	BUF_FREE,
	BUF_COUNT			// 16: all what an OpenGL shader can have here
};

typedef struct s_bullet_group
{
	int		count;
	int		end;				// the last tick with something to do for them
}	t_bullet_group;

typedef struct s_gpu_crowd
{
	t_gpu_crowd_settings	settings;
	t_gpu_tick			tick;
	t_driver			driver;
	bool				ok;					// every shader works
	int					cells;				// room of the grid

	/* the orders of this tick */
	std::vector<t_gpu_batch>	batches;		// end is a number of walkers there
	std::vector<t_gpu_blast>	blasts;
	std::vector<t_gpu_bullet>	bullets;
	std::vector<t_gpu_pose>		muzzles;	// where each of them is first seen
	std::vector<int>			ends;		// the last tick of each of them

	/* what the GPU has */
	std::vector<t_gpu_chunk>	land;
	uint32_t			land_stamp;			// of the tiles, 0: nothing was sent
	glm::ivec2			land_center;		// chunk of the player
	int					flow_builds;
	int					far_builds;
	bool				flow_on;
	double				send_us;			// chunks and flow field, in the last tick
	uint32_t			deaths_seen;
	uint32_t			impacts_seen;
	uint32_t			blows_seen;
	uint32_t			spit_hits_seen;
	uint32_t			puddle_hits_seen;
	uint32_t			burst_hits_seen;
	bool				spits_on;			// somebody could spit since the start
	/* not in buffers: all the places are used, so each one takes the place of a buffer that its shaders do not need */
	GLuint				giants;				// see common.glsl
	GLuint				bursts;				// the same
	GLuint				spits;
	GLuint				dead;
	GLuint				freed;
	GLuint				poison;
	GLuint				buffers[BUF_COUNT];
	GLuint				uniforms;
	int					tops;				// size of the last level of grid_sum.glsl
	GLuint				sums[2];			// the levels above the cells
	GLuint				hunt, poison_hurt, walk, clear, count, count_ground, scatter_ground, sum_up, sum_top, sum_down, scatter, push, push_first, giants_clear, giants_list, burst_clear, spit_fly, spit_start, leave, leave_sort, bullet, bullet_find, finish, free_count, free_sum, free_list, body, spawn, empty;
	/* the bullets that fly, from tick.first_bullet: groups of them that end in the same tick */
	std::deque<t_bullet_group>	flying;
	bool				clearing;			// everybody leaves in the next tick
	int					chases_seen;		// see chase_changes in t_ecs
	int					spawned;			// since the start: where the queue of free slots begins
	int					left;				// at least this many left: a clear is known before its events

	/* the events of the last ticks, on their way back */
	GLuint				back[GPU_CROWD_MAX_DELAY];
	const t_gpu_events	*back_map[GPU_CROWD_MAX_DELAY];
	GLsync				back_ready[GPU_CROWD_MAX_DELAY];
	double				back_wait_us;		// in the last tick
	t_gpu_events		events;				// the last ones that were read

	/* timer queries of the last ticks */
	GLuint				queries[GPU_CROWD_MAX_DELAY + 1][PASS_COUNT];
	bool				queried[GPU_CROWD_MAX_DELAY + 1];
	double				pass_us[PASS_COUNT];	// GPU_CROWD_MAX_DELAY + 1 ticks ago
}	t_gpu_crowd;

/*
capacity: walkers at once. window: chunks known around the player, in each direction, 63 at most. The walkers further than
this wait, as the ones of the ECS in chunks that are not loaded.
NULL when this GPU cannot do it: the ECS is not changed, and does everything as before.
*/
t_gpu_crowd	*gpu_crowd_create(t_ecs *ecs, int capacity, int window, const t_gpu_crowd_settings &settings);
void	gpu_crowd_free(t_gpu_crowd *crowd, t_ecs *ecs);
int		gpu_crowd_bodies(const t_gpu_crowd *crowd);		// places that can have one: its poses are from tick.first_body
int		gpu_crowd_alive(const t_gpu_crowd *crowd);		// as far as the CPU knows: the deaths are settings.delay ticks late, a clear is not

/* Waits for the GPU and copies a buffer: for the checks, much too slow for a game */
template <typename T>
std::vector<T>	gpu_crowd_read(const t_gpu_crowd *crowd, int buffer, int count)
{
	std::vector<T> data(count);

	glMemoryBarrier(GL_BUFFER_UPDATE_BARRIER_BIT);
	glGetNamedBufferSubData(crowd->buffers[buffer], 0, count * sizeof(T), data.data());
	return data;
}

#endif
