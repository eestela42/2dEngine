#include <classes/Game/CrowdPoses.hpp>

#include <algorithm>
#include <cmath>
#include <cstring>
#include <vector>

#define GRAIN			8192		// poses in a task

/*
Heights in pixels. Where the next detail looks the same: see the pictures of docs/draw-crowd.md
The edge of a shadow is blurred, it needs less.
*/
#define CAMERA_FULL		40.0f
#define CAMERA_SIMPLE	14.0f
#define SUN_FULL		120.0f
#define SUN_SIMPLE		40.0f

#define NO_LIMIT		1e30f
#define FOG_LEFT		(1 / 4096.0f)	// what still goes through the fog where nothing is drawn any more

/*** The poses ***/

/*
A million poses are packed at each tick: no function of the standard library, no branch on the numbers.
round_to_int: the closest integer, for what is far from the limits of an int.
*/
static inline int	round_to_int(float value)
{
	return (int)(value + (value < 0 ? -0.5f : 0.5f));
}

/* An angle, 32768 for half a turn. The turns that are too many disappear with the high bits */
static inline uint32_t	pack_angle(float angle)
{
	return (uint32_t)round_to_int(angle * (32768 / (float)M_PI)) & 0xFFFF;
}

/* 0..1 in 8 bits */
static inline uint32_t	pack_part(float value)
{
	return (uint32_t)(std::min(std::max(value, 0.0f), 1.0f) * 255 + 0.5f);
}

/*
A half float: 1 bit of sign, 5 of exponent, 10 of fraction. Multiplying by 2^-112 moves the exponent of the float
where the one of the half has to be, the tiny numbers too. 65504 at most.
*/
static inline uint32_t	pack_half(float value)
{
	uint32_t	bits;
	float		size = std::min(std::abs(value), 65504.0f) * 0x1p-112f;

	memcpy(&bits, &size, sizeof(bits));
	return (bits + 0x1000) >> 13 | (value < 0 ? 0x8000 : 0);
}

static inline uint32_t	pack_halves(float x, float y)
{
	return pack_half(x) | pack_half(y) << 16;
}

t_crowd_pose	crowd_pose(const t_pose *prev, const t_pose *curr)
{
	t_crowd_pose pose;

	pose.pos = prev->pos;
	pose.move = pack_halves(curr->pos.x - prev->pos.x, curr->pos.y - prev->pos.y);
	pose.height = pack_halves(prev->height, curr->height);
	pose.yaw = pack_angle(prev->yaw) | pack_angle(curr->yaw) << 16;
	pose.phase = pack_angle(prev->phase) | pack_angle(curr->phase) << 16;
	pose.motion = pack_part(prev->swing) | pack_part(curr->swing) << 8
		| pack_part(prev->flash) << 16 | pack_part(curr->flash) << 24;
	pose.scale = pack_halves(prev->scale, curr->scale);
	return pose;
}

/* First how many of each model a task has, so each one knows where to write: like write_poses (ECS.cpp) */
void	crowd_poses(t_workers *workers, const t_snapshot *snapshot, t_crowd_pose *out, int first[MODEL_COUNT + 1])
{
	struct s_counts { int of[MODEL_COUNT]; };
	std::vector<s_counts>	starts(snapshot->count / GRAIN + 1, s_counts());
	int						total = 0;

	workers_for(workers, snapshot->count, GRAIN, [&](int begin, int end) {
		s_counts counts = {};

		for (int i = begin; i < end; i++)
			counts.of[snapshot->model[i]]++;
		starts[begin / GRAIN] = counts;
	});
	for (int m = 0; m < MODEL_COUNT; m++)
	{
		first[m] = total;
		for (s_counts &start : starts)
		{
			const int count = start.of[m];
			start.of[m] = total;
			total += count;
		}
	}
	first[MODEL_COUNT] = total;
	workers_for(workers, snapshot->count, GRAIN, [&](int begin, int end) {
		s_counts next = starts[begin / GRAIN];

		for (int i = begin; i < end; i++)
			out[next.of[snapshot->model[i]]++] = crowd_pose(&snapshot->prev[i], &snapshot->curr[i]);
	});
}

/*** The views ***/

static t_entity_view	create_view(const glm::mat4 &matrix, const t_frustum *frustum, const t_entity_fog *fog, float shadow)
{
	t_entity_view view = {};

	view.matrix = matrix;
	for (int i = 0; i < 6; i++)
		view.planes[i] = frustum->planes[i];
	view.camera = glm::vec4(fog->camera, 1);
	/*
	The camera must be in the clear part too: then all that is behind something hidden is hidden as well,
	and we can not see that it is not drawn. shadow: how far a shadow goes, it could end in the clear part.
	*/
	const float clear = fog->density > 0 ? std::sqrt(-std::log(FOG_LEFT)) / fog->density : NO_LIMIT;
	view.clear = glm::vec4(fog->player, glm::distance(fog->camera, fog->player) < clear ? clear + shadow : NO_LIMIT);
	return view;
}

t_entity_view	entity_view_camera(const glm::mat4 &view, const glm::mat4 &proj, const t_frustum *frustum,
					const t_entity_fog *fog, int screen_height)
{
	t_entity_view result = create_view(proj * view, frustum, fog, 0);

	result.eye = glm::vec4(fog->camera, 1);
	result.pixels = proj[1][1] * screen_height / 2;
	result.full = CAMERA_FULL;
	result.simple = CAMERA_SIMPLE;
	return result;
}

t_entity_view	entity_view_sun(const glm::mat4 &matrix, const t_frustum *frustum,
					const t_entity_fog *fog, glm::vec3 sun, float pixel)
{
	const float		highest = 3;		// blocks: no entity is taller
	t_entity_view	result = create_view(matrix, frustum, fog, highest / std::max(sun.y, 0.01f));

	result.eye = glm::vec4(sun, 0);
	result.pixels = 1 / pixel;
	result.full = SUN_FULL;
	result.simple = SUN_SIMPLE;
	return result;
}
