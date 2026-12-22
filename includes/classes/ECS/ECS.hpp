#ifndef ECS_HPP
#define ECS_HPP

#include <atomic>
#include <chrono>
#include <cstdint>
#include <mutex>
#include <glm/glm.hpp>

/*
2D ECS, written C style : plain structs, flat arrays and functions.

- An entity is an index. mask[id] says which components it has, 0 = free slot.
- A component is an array, indexed by the entity id.
- A system is a function + the components it needs (see g_systems in Systems.cpp).

The simulation is a top view : position.x is the world X, position.y is the world Z.
*/

#define ECS_MAX_ENTITIES	4096
#define ECS_MAX_COMMANDS	64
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
	COMP_LIFETIME	= 1 << 8,	// removed when the timer ends
	COMP_RENDER		= 1 << 9
};

enum e_model
{
	MODEL_WALKER,
	MODEL_BOMB,
	MODEL_BLAST,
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
	float	radius;			// half size of the box, 0.5 max
	int		hit_x;			// blocked by the terrain during the last move
	int		hit_y;
}	t_collider;

typedef struct s_chase
{
	float		speed;
	float		detour_time;	// > 0 : walking around an obstacle
	glm::vec2	detour_dir;
}	t_chase;

typedef struct s_health
{
	float	hp;
	float	hurt_time;		// > 0 : flashes red
}	t_health;

typedef struct s_bomb
{
	float	fuse;			// seconds left
	float	radius;
}	t_bomb;

typedef struct s_lifetime
{
	float	left;
	float	total;
}	t_lifetime;

typedef struct s_render
{
	int		model;
	float	scale;
	float	phase;			// walk cycle, radians
	float	swing;			// limb amplitude, 0..1
}	t_render;

/*** Terrain, given by the game (or by the tests) ***/

enum e_tile
{
	TILE_EMPTY,
	TILE_SOLID,
	TILE_UNLOADED
};

typedef struct s_terrain
{
	void	*ctx;
	int		(*tile)(void *ctx, int x, int y);
	void	(*break_tile)(void *ctx, int x, int y);
}	t_terrain;

/*** What the render thread sees ***/

typedef struct s_pose
{
	glm::vec2	pos;
	float		yaw;
	float		phase;
	float		swing;
	float		scale;
	float		tilt;		// falling body, radians
	float		flash;		// 0..1
	float		fade;		// 0 = visible, 1 = dissolved
}	t_pose;

typedef struct s_snapshot
{
	int										count;
	std::chrono::steady_clock::time_point	time;
	int										model[ECS_MAX_ENTITIES];
	t_pose									prev[ECS_MAX_ENTITIES];
	t_pose									curr[ECS_MAX_ENTITIES];
}	t_snapshot;

/*** Orders sent by the main thread ***/

enum e_command
{
	CMD_WALKERS,
	CMD_BOMB,
	CMD_CLEAR
};

typedef struct s_command
{
	int			type;
	int			count;
	glm::vec2	pos;
	glm::vec2	dir;
	float		radius;
}	t_command;

typedef struct s_ecs
{
	/* entities : only the ECS thread touches them */
	int			end;							// every used id is < end
	int			free_count;
	int			free_ids[ECS_MAX_ENTITIES];
	uint32_t	mask[ECS_MAX_ENTITIES];
	bool		dead[ECS_MAX_ENTITIES];			// removed at the end of the tick

	glm::vec2	position[ECS_MAX_ENTITIES];
	t_velocity	velocity[ECS_MAX_ENTITIES];
	t_rotation	rotation[ECS_MAX_ENTITIES];
	t_collider	collider[ECS_MAX_ENTITIES];
	t_chase		chase[ECS_MAX_ENTITIES];
	t_health	health[ECS_MAX_ENTITIES];
	t_bomb		bomb[ECS_MAX_ENTITIES];
	t_lifetime	lifetime[ECS_MAX_ENTITIES];
	t_render	render[ECS_MAX_ENTITIES];
	t_pose		prev_pose[ECS_MAX_ENTITIES];	// pose at the previous tick

	int			ids[ECS_MAX_ENTITIES];			// entities of the running system
	t_terrain	terrain;
	glm::vec2	player;
	uint32_t	random;

	/* shared with the main thread, behind the mutex */
	std::mutex			mutex;
	glm::vec2			input_player;
	int					command_count;
	t_command			commands[ECS_MAX_COMMANDS];
	t_snapshot			snapshot;

	std::atomic<bool>	stop;
}	t_ecs;

/*** Life of the ECS ***/

t_ecs	*ecs_create(t_terrain terrain);
void	ecs_free(t_ecs *ecs);
void	ecs_tick(t_ecs *ecs);
void	ecs_run(t_ecs *ecs);		// thread loop, until ecs_stop
void	ecs_stop(t_ecs *ecs);

/*** Entities, ECS thread only ***/

int		ecs_spawn(t_ecs *ecs, uint32_t mask, glm::vec2 pos);	// -1 if full
int		ecs_spawn_walker(t_ecs *ecs, glm::vec2 pos);
void	ecs_spawn_walkers(t_ecs *ecs, int count, glm::vec2 pos, float radius);
int		ecs_spawn_bomb(t_ecs *ecs, glm::vec2 pos, glm::vec2 velocity);
int		ecs_spawn_blast(t_ecs *ecs, glm::vec2 pos, float radius);
void	ecs_kill(t_ecs *ecs, int id);
bool	ecs_has(const t_ecs *ecs, int id, uint32_t mask);
int		ecs_count(const t_ecs *ecs, uint32_t mask);
float	ecs_random(t_ecs *ecs, float min, float max);
t_pose	ecs_pose(const t_ecs *ecs, int id);

/*** Main thread ***/

void	ecs_set_player(t_ecs *ecs, glm::vec2 pos);
bool	ecs_send(t_ecs *ecs, t_command command);				// false if the queue is full
float	ecs_read_snapshot(t_ecs *ecs, t_snapshot *out);			// returns the 0..1 blend prev -> curr

#endif
