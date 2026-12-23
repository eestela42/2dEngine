#ifndef GPU_CROWD_HPP
#define GPU_CROWD_HPP

#include <cstdint>
#include <cstddef>
#include <vector>
#include <glad/glad.h>
#include <glm/glm.hpp>
#include <classes/ECS/ECS.hpp>

/*
The walkers and the bullets of the ECS, on the GPU. The walkers never come back to the CPU:
only the events do (deaths, impacts), GPU_CROWD_DELAY ticks later, so nobody waits.

	gpu_crowd_create(crowd, ecs, ...)		copies the walkers of an ECS that has not started
	gpu_crowd_tick(crowd, &orders)			gives a complete tick to the GPU, and returns before it is done

The CPU keeps what is small and what the world needs: orders, bombs, digging, flow field.
*/
#define GPU_CROWD_DELAY			3		// ticks before the events are read. Always the same number, so a run can be done again
#define GPU_CROWD_MAX_BLASTS	8		// in one tick
#define GPU_CROWD_MAX_BULLETS	1024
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
	PASS_EVENTS,
	PASS_COUNT
};
extern const char	*const g_pass_names[PASS_COUNT];

typedef struct s_gpu_crowd_settings
{
	int		push_passes = 8;			// 4 on the CPU. Why twice more: docs/gpu.md
	bool	grid_each_pass = false;		// sort again before each push, as the CPU does
	float	relax = 1;
	float	average = 0;				// 0: pushes are added, 1: their mean
	bool	bullets_in_order = true;
	bool	timers = true;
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

typedef struct s_gpu_tick
{
	glm::vec2	player;
	int			tick;
	int			count;
	int			land_chunks;
	int			land_corner;
	int			cells_side;
	int			flow_side;
	glm::ivec2	flow_corner;
	int			blast_count;
	int			spawn_count;
	int			spawn_first;
	float		spawn_radius;
	float		relax;
	float		average;
	glm::vec2	walker_speed;
	int			walker_hp;
	int			bullet_slots;
	t_gpu_blast	blasts[GPU_CROWD_MAX_BLASTS];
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
	uint32_t	tick;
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

/* What happens in this tick */
typedef struct s_gpu_crowd_orders
{
	glm::vec2					player;
	int							spawn;			// walkers that come back, no more than the dead that were read
	float						spawn_radius;
	std::vector<t_explosion>	blasts;
	float						damage;			// of the blasts
	std::vector<t_gpu_bullet>	bullets;		// new ones
}	t_gpu_crowd_orders;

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

typedef struct s_gpu_crowd
{
	t_gpu_crowd_settings	settings;
	t_gpu_tick			tick;
	int					cells;				// room of the grid
	GLuint				buffers[BUF_COUNT];
	GLuint				uniforms;
	int					tops;				// size of the last level of grid_sum.glsl
	GLuint				sums[2];			// the levels above the cells
	GLuint				walk, clear, count, sum_up, sum_top, sum_down, scatter, push, leave, leave_sort, bullet, finish, spawn;
	int					next_bullet;
	int					spawned;			// since the start: where the queue of free slots begins

	/* the events of the last ticks, on their way back */
	GLuint				back[GPU_CROWD_DELAY];
	const t_gpu_events	*back_map[GPU_CROWD_DELAY];
	GLsync				back_ready[GPU_CROWD_DELAY];
	double				back_wait_us;		// in the last tick
	t_gpu_events		events;				// the last ones that were read

	/* timer queries of the last ticks */
	GLuint				queries[GPU_CROWD_DELAY + 1][PASS_COUNT];
	bool				queried[GPU_CROWD_DELAY + 1];
	double				pass_us[PASS_COUNT];	// GPU_CROWD_DELAY + 1 ticks ago
}	t_gpu_crowd;

void	gpu_crowd_create(t_gpu_crowd *crowd, const t_ecs *ecs, int count, const std::vector<t_tile_rows> &land, int land_half,
			const t_gpu_crowd_settings &settings);
void	gpu_crowd_free(t_gpu_crowd *crowd);
void	gpu_crowd_tick(t_gpu_crowd *crowd, const t_gpu_crowd_orders *orders);
/* When they changed: before the tick */
void	gpu_crowd_send_chunk(t_gpu_crowd *crowd, int index, const t_tile_rows *rows);
void	gpu_crowd_send_flow(t_gpu_crowd *crowd, const t_flow *flow);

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
