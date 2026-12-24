/*
A pose of an entity, and where it is between its two last ones. See includes/classes/Game/CrowdPoses.hpp
Only what exists in glm too: the tests also compile this file in C++.
*/
#ifndef INOUT_VEC4
# define INOUT_VEC4 inout vec4		// C++ says it in another way
# define INOUT_FLOAT inout float
#endif

struct Pose
{
	vec2 pos;
	uint angles;		// yaw (its last bit: a healer), phase of the walk (its last bit: the camp)
	uint looks;			// swing, flash, scale, height (raise of the arms for a walker, see split_raise)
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

// attacks: 1 for a model that stands on the ground and can raise its arms: this is what its height was.
// Returns the raise, -1 to 2: see t_pose in ECS.hpp. 0, 1 and 2 are exact in 8 bits
float split_raise(INOUT_VEC4 place, float attacks)
{
	float raise = (place.y / POSE_MAX * 3.0f - 1.0f) * attacks;

	place.y *= 1.0f - attacks;
	return raise;
}

/*
lying: 1 for a dead body. Its flash is its height, from BODY_LOWEST, and its raise says how much it leans.
Returns the angle: 0 it stands, a quarter of a turn: on its face, minus that: on its back
*/
const float BODY_LOWEST = -1.0f;	// shaders/crowd/common.glsl

float split_lean(INOUT_VEC4 place, INOUT_VEC4 anim, INOUT_FLOAT raise, float lying)
{
	float lean = (raise - 1.0f) * HALF_TURN * 0.5f * lying;

	place.y += (anim.w * POSE_MAX + BODY_LOWEST) * lying;
	anim.w *= 1.0f - lying;
	raise *= 1.0f - lying;
	return lean;
}

// After split_lean. More than 1: the arms are up, and the rest is how deep it still is in the ground
const float WALKER_HEIGHT = 2.0f;
// Less than 0: it leaps. Then the arms go forward
const float LEAP_HEIGHT = 1.3f;
const float LEAP_ARMS = 0.6f;

void split_rise(INOUT_VEC4 place, INOUT_FLOAT raise, float scale)
{
	place.y += (max(-raise, 0.0f) * LEAP_HEIGHT - max(raise - 1.0f, 0.0f) * WALKER_HEIGHT) * scale;
	raise = min(max(raise, -raise * LEAP_ARMS), 1.0f);
}

// The angle of a walker that was just hit: on its back, less and less. flash: hurt_light in ECS.hpp
const float LIGHT_STANDS = 0.72f;	// FLASH_STAGGER in ECS.hpp
const float STAGGER_ANGLE = 0.6f;

float stagger_lean(float flash)
{
	return -STAGGER_ANGLE * clamp((flash - LIGHT_STANDS) / (1.0f - LIGHT_STANDS), 0.0f, 1.0f);
}
