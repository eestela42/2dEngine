#ifndef CROWD_RENDERER_HPP
#define CROWD_RENDERER_HPP

#include <glad/glad.h>
#include <classes/ECS/Workers.hpp>
#include <classes/Game/CrowdPoses.hpp>
#include <classes/Game/Impostors.hpp>
#include <classes/ShaderHandler.hpp>

/*
Draws all the entities of the ECS, up to a million. See docs/draw-crowd.md

Each frame:
	views[0] = entity_view_camera(...);		then one entity_view_sun(...) for each shadow map
	crowd_renderer_update(&crowd, snapshot, blend, views, count);
	for each view: crowd_renderer_draw(&crowd, i, i > 0);

The CPU only copies the poses of a new tick. The GPU moves the entities, and finds who each view draws and how.

The simulation is on the GPU ? Then nothing is copied:
	crowd_renderer_use(&crowd, MODEL_WALKER, poses_before, poses_now, first, slots);	at each tick
*/
#define CROWD_MAX_VIEWS		5				// the camera and the shadow maps
#define CROWD_COMMANDS		(MODEL_COUNT * DETAIL_COUNT)
#define CROWD_READ_BACK		4				// frames before we ask the GPU how many it drew: it is never waited for

/* The format of OpenGL */
typedef struct s_draw_command
{
	GLuint	indices;
	GLuint	instances;
	GLuint	first_index;
	GLint	first_vertex;
	GLuint	first_instance;
}	t_draw_command;

typedef struct s_crowd_shape
{
	float	middle;			// height of the center of a sphere that holds the model, whatever its animation
	float	radius;
	float	height;
	int		details;		// how many of e_detail it has
}	t_crowd_shape;

/* What the CPU did, in microseconds, since somebody put them back to 0 (bench/draw) */
typedef struct s_crowd_times
{
	double	fill;			// write the poses
	double	upload;			// ask OpenGL for the memory, and give it back
}	t_crowd_times;

/* Where the poses of a model are: two buffers of t_crowd_pose, the same entity at the same place in both */
typedef struct s_crowd_source
{
	GLuint	before;
	GLuint	now;
	int		first;
	int		count;
	bool	outside;		// given by crowd_renderer_use, the snapshot is not used
}	t_crowd_source;

typedef struct s_crowd_renderer
{
	Shader				*cull_shader;
	Shader				*shaders[2];			// the entity, its shadow
	Shader				*impostor_shaders[2];
	GLuint				atlas;

	/* the models, one after the other */
	GLuint				vao;
	GLuint				vertices;
	GLuint				indices;
	t_draw_command		commands[CROWD_COMMANDS];	// of one view, nobody is seen yet
	t_crowd_shape		shapes[MODEL_COUNT];
	t_impostors			impostors;				// of the walker, the only one that is numerous

	/* on the GPU, see shaders/entity_cull */
	GLuint				poses[2];				// of the snapshot: before, now
	GLuint				views;
	GLuint				draws;					// a t_draw_command for each view, model and detail
	GLuint				lists;					// the numbers of the entities they draw
	int					poses_room;				// entities
	size_t				lists_room;

	/* the last snapshot that was sent */
	const t_snapshot						*snapshot;
	std::chrono::steady_clock::time_point	time;
	t_crowd_source		sources[MODEL_COUNT];
	t_workers			workers;

	/* this frame */
	t_entity_view		seen[CROWD_MAX_VIEWS];
	float				blend;
	bool				staggering;		// a hit stops the walkers: they lean

	GLuint				read_back[CROWD_READ_BACK];
	GLsync				read_ready[CROWD_READ_BACK];
	int					frame;
	int					total;					// entities, or slots of a simulation on the GPU
	int					drawn;					// by the camera, some frames ago
	t_crowd_times		times;
}	t_crowd_renderer;

void	crowd_renderer_create(t_crowd_renderer *crowd, ShaderHandler *shaders, GLuint atlas);
void	crowd_renderer_free(t_crowd_renderer *crowd);
/*
The poses of a model are already on the GPU, `slots` of them from `first`: draw these, and not the ones of the snapshot.
before 0: the snapshot again. The buffers can change at each call, and must live until the next one.
*/
void	crowd_renderer_use(t_crowd_renderer *crowd, int model, GLuint before, GLuint now, int first, int slots);
void	crowd_renderer_update(t_crowd_renderer *crowd, const t_snapshot *snapshot, float blend,
			const t_entity_view *views, int count);
/* What the view i of the last update sees. shadow: only the depth */
void	crowd_renderer_draw(t_crowd_renderer *crowd, int i, bool shadow);

#endif
