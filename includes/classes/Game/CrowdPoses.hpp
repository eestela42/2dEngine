#ifndef CROWD_POSES_HPP
#define CROWD_POSES_HPP

#include <cstdint>
#include <glm/glm.hpp>
#include <classes/ECS/ECS.hpp>
#include <classes/Frustum.hpp>

/*
What the GPU receives to draw the entities. No OpenGL here, CrowdRenderer sends it.

- once per tick: where everybody was in the tick before, and where they are now. 2 x 16 bytes instead of 68
- once per frame: the views (the camera, and each shadow map), and where we are between the two ticks

The GPU does the rest: shaders/entity_cull blends the poses, finds who is seen by each view, and with which detail.
The structs are the same in shaders/entity/pose.glsl and shaders/entity_cull/view.glsl.

A simulation that runs on the GPU writes the same t_crowd_pose, see crowd_renderer_use. A scale of 0: nobody is there.
*/
typedef struct s_crowd_pose
{
	glm::vec2	pos;
	uint32_t	angles;		// 2 x 16 bits, 32767: half a turn. Yaw, phase of the walk. Their last bits: a healer, its camp
	uint32_t	looks;		// 4 x 8 bits. Swing, flash (0..1), scale, height (0..CROWD_POSE_MAX). Of a walker, raise (-1..2) and no height
}	t_crowd_pose;

#define CROWD_POSE_MAX	4.0f	// blocks, the highest scale and height. POSE_MAX in shaders/entity/pose.glsl

t_crowd_pose	crowd_pose(const t_pose *pose, bool is_walker = false);

/*
The poses of a snapshot, sorted by model: the ones of the model m go from first[m] to first[m + 1].
before, now: room for snapshot->count each. They are only written, in order: they can be memory of the GPU.
*/
void			crowd_poses(t_workers *workers, const t_snapshot *snapshot,
					t_crowd_pose *before, t_crowd_pose *now, int first[MODEL_COUNT + 1]);

/* How an entity is drawn, chosen by its height on the screen */
enum e_detail
{
	DETAIL_FULL,		// the model
	DETAIL_SIMPLE,		// each part is a box
	DETAIL_IMPOSTOR,	// one square with a picture of the model (Impostors.hpp)
	DETAIL_COUNT
};

/* The pictures of DETAIL_IMPOSTOR. The same in shaders/impostor/size.glsl */
#define IMPOSTOR_CELL		32		// pixels on the side of a picture
#define IMPOSTOR_TURNS		16
#define IMPOSTOR_HEIGHTS	7
#define IMPOSTOR_SWINGS		9

/* The camera or a shadow map */
typedef struct s_entity_view
{
	glm::mat4	matrix;
	glm::vec4	planes[6];	// of its frustum
	glm::vec4	eye;		// w 1: where it is. w 0: it is infinitely far, in this direction
	glm::vec4	clear;		// xyz: the player. w: the fog hides everything further than this from it and from the camera
	glm::vec4	camera;		// xyz: the camera, even for a shadow map
	float		pixels;		// height in pixels of 1 block, at a distance of 1 (or anywhere when it is infinitely far)
	float		full;		// lower than this many pixels: DETAIL_SIMPLE
	float		simple;		// lower: DETAIL_IMPOSTOR
	float		unused;
}	t_entity_view;

/* What the fog hides, the same for all the views of a frame */
typedef struct s_entity_fog
{
	glm::vec3	camera;
	glm::vec3	player;
	float		density;	// of t_look
}	t_entity_fog;

/* The camera, on a screen of this height in pixels */
t_entity_view	entity_view_camera(const glm::mat4 &view, const glm::mat4 &proj, const t_frustum *frustum,
					const t_entity_fog *fog, int screen_height);
/* A shadow map. sun: towards it. pixel: the size of one in blocks */
t_entity_view	entity_view_sun(const glm::mat4 &matrix, const t_frustum *frustum,
					const t_entity_fog *fog, glm::vec3 sun, float pixel);

#endif
