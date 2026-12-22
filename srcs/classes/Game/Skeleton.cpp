#include <classes/Game/Skeleton.hpp>

#include <algorithm>
#include <cmath>
#include <glm/gtc/matrix_transform.hpp>

const glm::vec3	g_joints[BONE_COUNT] = {
	{0, 12, 0},				// BONE_HIPS
	{0, 13, 0},				// BONE_CHEST
	{0, 24, 0},				// BONE_HEAD
	{-6, 22, 0},			// BONE_RIGHT_ARM
	{-6, 16.4f, 0},			// BONE_RIGHT_FOREARM
	{6, 22, 0},				// BONE_LEFT_ARM
	{6, 16.4f, 0},			// BONE_LEFT_FOREARM
	{-2, 12, 0},			// BONE_RIGHT_LEG
	{-2, 6.5f, 0},			// BONE_RIGHT_SHIN
	{-2, 1, 0},				// BONE_RIGHT_FOOT
	{2, 12, 0},				// BONE_LEFT_LEG
	{2, 6.5f, 0},			// BONE_LEFT_SHIN
	{2, 1, 0},				// BONE_LEFT_FOOT
	{0, 0, 0},				// BONE_GUN
};

static const glm::vec3	g_x(1, 0, 0), g_y(0, 1, 0), g_z(0, 0, 1);

static glm::mat4	move(glm::vec3 by)
{
	return glm::translate(glm::mat4(1), by);
}

static glm::mat4	turn(float angle, glm::vec3 axis)
{
	return glm::rotate(glm::mat4(1), angle, axis);
}

static glm::vec3	apply(const glm::mat4 &matrix, glm::vec3 point)
{
	return glm::vec3(matrix * glm::vec4(point, 1));
}

/* What is left of v at a right angle of way */
static glm::vec3	across(glm::vec3 v, glm::vec3 way)
{
	v -= way * glm::dot(v, way);
	if (glm::length(v) < 0.001f)		// it was along way: any other direction
		v = glm::cross(way, std::abs(way.x) < 0.9f ? g_x : g_y);
	return glm::normalize(v);
}

/*
The elbow or the knee, between two bones of this length. It is a triangle with 3 known sides.
end: brought closer when it is too far to reach.
*/
static glm::vec3	middle_joint(glm::vec3 start, glm::vec3 *end, float length, glm::vec3 bend)
{
	const glm::vec3	way = *end - start;
	const float		distance = glm::clamp(glm::length(way), 0.5f, 2 * length - 0.01f);
	const glm::vec3	direction = glm::length(way) > 0.001f ? glm::normalize(way) : -g_y;
	const float		out = std::sqrt(length * length - distance * distance / 4);

	*end = start + direction * distance;
	return start + direction * distance / 2.0f + across(bend, direction) * out;
}

/* A bone drawn going down from its joint, now between two points. front: where its +z looks */
static glm::mat4	bone_between(int bone, glm::vec3 start, glm::vec3 end, glm::vec3 front)
{
	const glm::vec3	y = glm::normalize(start - end);
	const glm::vec3	z = across(front, y);
	const glm::mat4	rotation(glm::vec4(glm::cross(y, z), 0), glm::vec4(y, 0), glm::vec4(z, 0), glm::vec4(0, 0, 0, 1));

	return move(start) * rotation * move(-g_joints[bone]);
}

static glm::mat4	chest_matrix(const t_stance *stance)
{
	const glm::vec3 joint = g_joints[BONE_CHEST];

	return move(joint - g_y * stance->drop) * turn(stance->lean, g_x) * turn(-stance->twist, g_y) * move(-joint);
}

glm::vec3	skeleton_shoulder(const t_stance *stance, int side)
{
	return apply(chest_matrix(stance), g_joints[side == SIDE_LEFT ? BONE_LEFT_ARM : BONE_RIGHT_ARM]);
}

/* the elbow goes to the back of the arm */
static void	pose_arm(const t_stance *stance, int side, glm::mat4 *bones)
{
	const int		arm = side == SIDE_LEFT ? BONE_LEFT_ARM : BONE_RIGHT_ARM;
	const glm::vec3	bend = stance->elbow[side];
	const glm::vec3	shoulder = skeleton_shoulder(stance, side);
	glm::vec3		hand = stance->hand[side];
	const glm::vec3	elbow = middle_joint(shoulder, &hand, ARM_LENGTH, bend);

	bones[arm] = bone_between(arm, shoulder, elbow, -bend);
	bones[arm + 1] = bone_between(arm + 1, elbow, hand, -bend);
}

/* the knee goes to the front */
static void	pose_leg(const t_stance *stance, int side, glm::mat4 *bones)
{
	const int		leg = side == SIDE_LEFT ? BONE_LEFT_LEG : BONE_RIGHT_LEG;
	const glm::vec3	hip = apply(bones[BONE_HIPS], g_joints[leg]);
	glm::vec3		ankle = stance->foot[side];
	const glm::vec3	knee = middle_joint(hip, &ankle, LEG_LENGTH, g_z);

	bones[leg] = bone_between(leg, hip, knee, g_z);
	bones[leg + 1] = bone_between(leg + 1, knee, ankle, g_z);
	bones[leg + 2] = move(ankle) * turn(stance->heel[side], g_x) * move(-g_joints[leg + 2]);
}

void	skeleton_pose(const t_stance *stance, glm::mat4 *bones)
{
	const glm::mat4	world = move(stance->position) * turn(stance->yaw, g_y)
		* glm::scale(glm::mat4(1), glm::vec3(PLAYER_PIXEL));

	bones[BONE_HIPS] = move(-g_y * stance->drop) * turn(-0.4f * stance->twist, g_y);
	bones[BONE_CHEST] = chest_matrix(stance);
	/* it stays on the chest, but does not turn with it */
	bones[BONE_HEAD] = move(apply(bones[BONE_CHEST], g_joints[BONE_HEAD])) * turn(stance->head.y, g_y)
		* turn(stance->head.x, g_x) * turn(stance->head.z, g_z) * move(-g_joints[BONE_HEAD]);
	for (int side = 0; side < SIDE_COUNT; side++)
	{
		pose_arm(stance, side, bones);
		pose_leg(stance, side, bones);
	}
	bones[BONE_GUN] = stance->gun;
	for (int i = 0; i < BONE_COUNT; i++)
		bones[i] = world * bones[i];
}
