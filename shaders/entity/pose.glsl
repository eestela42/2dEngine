/*
A pose of an entity, and where it is between its two last ones. See includes/classes/Game/CrowdPoses.hpp
Only what exists in glm too: the tests also compile this file in C++.
*/
struct Pose
{
	vec2 pos;
	uint angles;		// yaw, phase of the walk
	uint looks;			// swing, flash, scale, height
};

struct Placed
{
	vec4 place;			// world position, yaw
	vec4 anim;			// walk phase, swing, scale (0: nobody is there), flash
};

const float HALF_TURN = 3.14159265f;
const float POSE_MAX = 4.0f;		// CROWD_POSE_MAX in CrowdPoses.hpp

// blend: 0 the tick before, 1 now
Placed pose_between(Pose before, Pose now, float blend)
{
	vec4 old = unpackUnorm4x8(before.looks);
	vec4 looks = unpackUnorm4x8(now.looks);
	vec2 turns = unpackSnorm2x16(before.angles);
	vec2 way = unpackSnorm2x16(now.angles) - turns;
	Placed placed;

	// it was not there before, or it is not there any more: there is nothing to mix
	if (min(old.z, looks.z) <= 0.0f)
		blend = 1.0f;
	// by the shortest way around the circle, where 1 is half a turn
	turns = (turns + (way - 2.0f * floor(way * 0.5f + 0.5f)) * blend) * HALF_TURN;
	vec2 pos = mix(before.pos, now.pos, blend);
	looks = mix(old, looks, blend);
	placed.place = vec4(pos.x, looks.w * POSE_MAX, pos.y, turns.x);
	placed.anim = vec4(turns.y, looks.x, looks.z * POSE_MAX, looks.y);
	return placed;
}
