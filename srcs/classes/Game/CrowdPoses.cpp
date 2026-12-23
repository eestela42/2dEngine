#include <classes/Game/CrowdPoses.hpp>

#include <glm/gtc/packing.hpp>
#include <cmath>
#include <vector>

#define GRAIN			8192		// poses in a task

/*
Heights in pixels. Where the next detail looks the same: see the pictures of docs/draw-crowd.md
The edge of a shadow is blurred, it needs less.
*/
#define CAMERA_FULL		40.0f
#define CAMERA_SIMPLE	14.0f
#define SUN_FULL		60.0f
#define SUN_SIMPLE		24.0f

#define NO_LIMIT		1e30f
#define FOG_LEFT		(1 / 4096.0f)	// what still goes through the fog where nothing is drawn any more

/*** The poses ***/

/* An angle, 1 for half a turn, always between -1 and 1 */
static float	half_turns(float angle)
{
	return remainderf(angle, 2 * (float)M_PI) / (float)M_PI;
}

t_crowd_pose	crowd_pose(const t_pose *prev, const t_pose *curr)
{
	t_crowd_pose pose;

	pose.pos = prev->pos;
	pose.move = glm::packHalf2x16(curr->pos - prev->pos);
	pose.height = glm::packHalf2x16(glm::vec2(prev->height, curr->height));
	pose.yaw = glm::packSnorm2x16(glm::vec2(half_turns(prev->yaw), half_turns(curr->yaw)));
	pose.phase = glm::packSnorm2x16(glm::vec2(half_turns(prev->phase), half_turns(curr->phase)));
	pose.motion = glm::packUnorm4x8(glm::vec4(prev->swing, curr->swing, prev->flash, curr->flash));
	pose.scale = glm::packHalf2x16(glm::vec2(prev->scale, curr->scale));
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
