#ifndef TESTS_GPU_HPP
#define TESTS_GPU_HPP

#include "framework/stress.hpp"

#include <classes/Gpu/GpuCrowd.hpp>
#include <vector>

/*
What the gpu_ tests share. A scene is a land, an ECS and its crowd on the GPU. The orders go through the ECS,
as in the game. What happened is read from the snapshot, and from the buffers with gpu_crowd_read.
The answers come from the ECS of the CPU, or from simple loops that share no code with the shaders.
*/

/* A walker as the GPU has it */
typedef struct s_walker
{
	int			slot;
	glm::vec2	pos;
	glm::vec2	v;
	float		hp;
	float		radius;
	float		speed;
	float		squeeze;
	uint32_t	birth;
}	t_walker;

typedef struct s_scene
{
	t_land		land;
	t_ecs		*ecs = NULL;
	t_gpu_crowd	*crowd = NULL;

	~s_scene();						// also when a REQUIRE stops the test. Says if OpenGL had an error
}	t_scene;

typedef struct s_scene_settings
{
	int						capacity = 1000;
	int						window = 8;			// chunks
	t_gpu_crowd_settings	crowd;
}	t_scene_settings;

/* An open land without stones, and an ECS on the CPU. scene_start gives its walkers to the GPU. */
void	scene_make(t_scene *scene, glm::vec2 middle, int radius);
void	scene_start(t_scene *scene, const t_scene_settings &settings = t_scene_settings());

std::vector<t_walker>	gpu_walkers(const t_gpu_crowd *crowd);
int						gpu_count(const t_gpu_crowd *crowd);		// the ones that are really there
std::vector<t_walker>	cpu_walkers(const t_ecs *ecs);				// the same for the ECS. slot: how many are before it
int						gpu_bullets(const t_gpu_crowd *crowd);		// that fly, or were just stopped

const t_snapshot		*snapshot_of(t_ecs *ecs);
void					tick_at(t_ecs *ecs, glm::vec2 player);
t_shot					make_shot(glm::vec2 pos, glm::vec2 dir, float damage);		// one bullet, 40 blocks in one tick, stops in the first

/* In a stone, not loaded, or NaN */
int			count_wrong_places(const std::vector<t_walker> &walkers, const t_land *land);

/* How much of each walker is in its worst neighbour, mean. Blocks */
float		mean_overlap(const std::vector<t_walker> &walkers);

#endif
