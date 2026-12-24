#ifndef SKELETON_HPP
#define SKELETON_HPP

#include <glm/glm.hpp>

/*
The bones of the player.

A t_stance says where the hands, the feet and the gun are. skeleton_pose finds the rest: the elbows and the
knees bend alone, as much as needed to reach them. So an animation never deals with the angle of an arm.

All in pixels (Parts.hpp), from the feet of the player: +z is its front, its right side is -x.
*/
enum e_bone
{
	BONE_HIPS,
	BONE_CHEST,
	BONE_HEAD,
	BONE_RIGHT_ARM,			// shoulder to elbow
	BONE_RIGHT_FOREARM,		// elbow to hand
	BONE_LEFT_ARM,
	BONE_LEFT_FOREARM,
	BONE_RIGHT_LEG,			// hip to knee
	BONE_RIGHT_SHIN,		// knee to ankle
	BONE_RIGHT_FOOT,
	BONE_LEFT_LEG,
	BONE_LEFT_SHIN,
	BONE_LEFT_FOOT,
	BONE_GUN,				// what is in the hands
	BONE_COUNT				// the same in shaders/player/bones.glsl
};

enum e_side
{
	SIDE_RIGHT,
	SIDE_LEFT,
	SIDE_COUNT
};

#define PLAYER_PIXEL	(0.85f / 16)	// in blocks: the player is 1.7 blocks high
#define ARM_LENGTH		5.6f			// shoulder to elbow, and elbow to hand
#define LEG_LENGTH		5.5f			// hip to knee, and knee to ankle

/* Where each bone starts when the player stands with its arms down. The parts are drawn around it */
extern const glm::vec3	g_joints[BONE_COUNT];

/* Angles in radians */
typedef struct s_stance
{
	glm::vec3	position;				// of the feet, in blocks
	float		yaw;
	float		drop;					// how much the hips go down
	float		lean;					// chest, forwards
	float		twist;					// chest, the left shoulder in front
	glm::vec3	head;					// down, to the left, tilted to the right
	glm::vec3	hand[SIDE_COUNT];		// e_side. Too far: the arm is straight towards it
	glm::vec3	elbow[SIDE_COUNT];		// the direction they go to when the arm bends
	glm::vec3	foot[SIDE_COUNT];		// ankles
	float		heel[SIDE_COUNT];		// foot turned, heel up
	glm::mat4	gun;					// places the gun
}	t_stance;

/* A bone drawn going down from rest, moved between two points. front: where its +z looks */
glm::mat4	bone_between(glm::vec3 rest, glm::vec3 start, glm::vec3 end, glm::vec3 front);
/* Where the shoulder is, once the chest is turned */
glm::vec3	skeleton_shoulder(const t_stance *stance, int side);
/* bones: BONE_COUNT. From a point of a part (pixels) to the world (blocks) */
void		skeleton_pose(const t_stance *stance, glm::mat4 *bones);

#endif
