/*
The two last poses of an entity, and where it is between them. See includes/classes/Game/CrowdPoses.hpp
Only what exists in glm too: the tests also compile this file in C++.
*/
struct Pose
{
	vec2 pos;
	uint move;
	uint height;
	uint yaw;
	uint phase;
	uint motion;
	uint scale;
};

struct Placed
{
	vec4 place;		// world position, yaw
	vec4 anim;		// walk phase, swing, scale, flash
};

const float HALF_TURN = 3.14159265f;

// x to y, by the shortest way around the circle. 1 is half a turn
float mix_turn(vec2 turns, float blend)
{
	float way = turns.y - turns.x;
	return (turns.x + (way - 2.0f * floor(way * 0.5f + 0.5f)) * blend) * HALF_TURN;
}

// blend: 0 the tick before, 1 the last one
Placed pose_at(Pose pose, float blend)
{
	vec2 pos = pose.pos + unpackHalf2x16(pose.move) * blend;
	vec2 height = unpackHalf2x16(pose.height);
	vec2 scale = unpackHalf2x16(pose.scale);
	vec4 motion = unpackUnorm4x8(pose.motion);
	Placed placed;

	placed.place = vec4(pos.x, mix(height.x, height.y, blend), pos.y, mix_turn(unpackSnorm2x16(pose.yaw), blend));
	placed.anim = vec4(mix_turn(unpackSnorm2x16(pose.phase), blend), mix(motion.x, motion.y, blend),
		mix(scale.x, scale.y, blend), mix(motion.z, motion.w, blend));
	return placed;
}
