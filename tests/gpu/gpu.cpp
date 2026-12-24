#include "gpu.hpp"
#include "Context.hpp"

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <cstring>

#define NOBODY	(-2147483647)		// as in common.glsl

/*** The card ***/

static bool	open_card()
{
	const char *wanted = getenv("TEST_GPU") ? getenv("TEST_GPU") : "NVIDIA";

	if (!context_open(wanted))
	{
		printf("No OpenGL 4.6 without a window on this machine\n");
		return false;
	}
	printf("%s\n", context_gpu());
	if (strstr(context_gpu(), wanted))
		return true;
	printf("There is no card named %s here. To use another one: make test-gpu GPU=AMD\n", wanted);
	return false;
}

static const bool	g_registered = (g_test_setup = open_card, true);

/*** Scenes ***/

s_scene::~s_scene()
{
	(void)g_registered;
	if (ecs)
		gpu_crowd_free(crowd, ecs);
	if (ecs)
		ecs_free(ecs);
	const GLenum error = glGetError();
	if (error != GL_NO_ERROR)
		test_fail(__FILE__, __LINE__, "OpenGL error " + std::to_string(error));
}

void	scene_make(t_scene *scene, glm::vec2 middle, int radius)
{
	land_make(&scene->land, middle, radius, true);
	scene->ecs = land_ecs(&scene->land, middle);
	scene->ecs->settings.threads = 4;
}

void	scene_start(t_scene *scene, const t_scene_settings &settings)
{
	scene->crowd = gpu_crowd_create(scene->ecs, settings.capacity, settings.window, settings.crowd);
	REQUIRE(scene->crowd != NULL);
}

/*** Reading ***/

/* The bytes of Health and Chase in common.glsl */
typedef struct s_health_bytes
{
	int			hp;
	float		hurt_time;
	uint32_t	fall;
	uint32_t	birth;
}	t_health_bytes;

typedef struct s_chase_bytes
{
	float		speed;
	float		detour[4];
	float		squeeze;
	float		radius;
	uint32_t	hit;
}	t_chase_bytes;

std::vector<t_walker>	gpu_walkers(const t_gpu_crowd *crowd)
{
	const int						room = crowd->tick.capacity;		// all the slots: nobody may be where nobody looks
	const std::vector<glm::vec2>	pos = gpu_crowd_read<glm::vec2>(crowd, BUF_POSITION, room);
	const std::vector<glm::vec2>	v = gpu_crowd_read<glm::vec2>(crowd, BUF_VELOCITY, room);
	const auto						health = gpu_crowd_read<t_health_bytes>(crowd, BUF_HEALTH, room);
	const auto						chase = gpu_crowd_read<t_chase_bytes>(crowd, BUF_CHASE, room);
	std::vector<t_walker>			walkers;

	for (int i = 0; i < room; i++)
		if (health[i].hp != NOBODY)
			walkers.push_back({i, pos[i], v[i], health[i].hp / 1024.0f, chase[i].radius, chase[i].speed, chase[i].squeeze,
				health[i].birth});
	return walkers;
}

int	gpu_count(const t_gpu_crowd *crowd)
{
	const auto health = gpu_crowd_read<t_health_bytes>(crowd, BUF_HEALTH, crowd->tick.capacity);

	return std::count_if(health.begin(), health.end(), [](const t_health_bytes &one) { return one.hp != NOBODY; });
}

std::vector<t_walker>	cpu_walkers(const t_ecs *ecs)
{
	std::vector<t_walker> walkers;

	ECS_EACH(ecs, id, COMP_CHASE)
		walkers.push_back({(int)walkers.size(), ecs->position[id], ecs->velocity[id].v, ecs->health[id].hp, ecs->collider[id].radius,
			ecs->chase[id].speed, ecs->collider[id].squeeze, ecs->birth[id]});
	return walkers;
}

int	gpu_bullets(const t_gpu_crowd *crowd)
{
	const auto bullets = gpu_crowd_read<t_gpu_bullet>(crowd, BUF_BULLETS, GPU_CROWD_MAX_BULLETS);

	return std::count_if(bullets.begin(), bullets.end(), [](const t_gpu_bullet &one) { return one.range >= 0; });
}

const t_snapshot	*snapshot_of(t_ecs *ecs)
{
	float blend;

	return ecs_read_snapshot(ecs, &blend);
}

void	tick_at(t_ecs *ecs, glm::vec2 player)
{
	ecs_set_player(ecs, player);
	ecs_tick(ecs);
}

t_shot	make_shot(glm::vec2 pos, glm::vec2 dir, float damage)
{
	t_shot shot = {};

	shot.pos = pos;
	shot.dir = glm::normalize(dir);
	shot.bullets = 1;
	shot.speed = 800;
	shot.range = 40;
	shot.damage = damage;
	shot.pierce = {0, 0, 100};
	return shot;
}

/*** Checks ***/

int	count_wrong_places(const std::vector<t_walker> &walkers, const t_land *land)
{
	int count = 0;

	for (const t_walker &walker : walkers)
	{
		const float	radius = walker.radius - 0.01f;		// it may touch the stones
		bool		wrong = !std::isfinite(walker.pos.x) || !std::isfinite(walker.pos.y);

		for (int corner = 0; corner < 4 && !wrong; corner++)
		{
			const int x = (int)std::floor(walker.pos.x + (corner & 1 ? radius : -radius));
			const int y = (int)std::floor(walker.pos.y + (corner & 2 ? radius : -radius));
			wrong = land_solid(land, x, y) || !land_loaded(land, x, y);
		}
		count += wrong;
	}
	return count;
}

float	mean_overlap(const std::vector<t_walker> &walkers)
{
	std::vector<t_walker>	sorted = walkers;
	std::vector<float>		deep(walkers.size(), 0);
	double					total = 0;

	std::sort(sorted.begin(), sorted.end(), [](const t_walker &a, const t_walker &b) { return a.pos.x < b.pos.x; });
	for (size_t i = 0; i < sorted.size(); i++)
		for (size_t j = i + 1; j < sorted.size() && sorted[j].pos.x - sorted[i].pos.x < 1; j++)
		{
			const float inside = sorted[i].radius + sorted[j].radius - glm::distance(sorted[i].pos, sorted[j].pos);

			deep[i] = std::max(deep[i], inside);
			deep[j] = std::max(deep[j], inside);
		}
	for (const float one : deep)
		total += one;
	return walkers.empty() ? 0 : total / walkers.size();
}
