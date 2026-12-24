/*
The entity that a vertex belongs to. load_instance() first, then the variables below can be used.
The compute shader (shaders/entity_cull) made the list of who is seen: it only has their numbers.
*/
#include "pose.glsl"

layout (location = 4) in uint iEntity;

layout (std430, binding = 1) readonly buffer PosesBefore { Pose before[]; };
layout (std430, binding = 2) readonly buffer PosesNow { Pose now[]; };

uniform float blend;
uniform float attacks;		// see split_raise
uniform float lying;		// see split_lean
uniform float staggering;	// 1: the hits stop this model, see stagger_lean
uniform vec4 flashColor;	// more than 1: brighter than what the sun lights

const float FLASH_FIRE = 0.7f;		// ECS.hpp: a walker with less than this burns, with more it was hit
const float LEAP_ANGLE = 0.5f;		// forward, at the top
const vec3 FIRE_COLOR = vec3(0.8f, 0.2f, 0.02f);		// weak enough to still see its body

vec4 iPlace;				// world position, yaw
vec4 iAnim;					// walk phase, swing, scale
vec3 iFlash;				// its own light
float iRaise;				// of the arms, 0..1
float iClothes;				// see clothes.glsl
float iLean;				// of the whole body: an angle

void load_instance()
{
	Placed placed = pose_between(before[iEntity], now[iEntity], blend);

	iRaise = split_raise(placed.place, attacks);
	iLean = split_lean(placed.place, placed.anim, iRaise, lying);
	float stagger = stagger_lean(placed.anim.w) * staggering;
	iLean += stagger + max(-iRaise, 0.0f) * LEAP_ANGLE;
	split_rise(placed.place, iRaise, placed.anim.z);
	iClothes = float((now[iEntity].angles >> 16 & 1u) | (now[iEntity].angles & 1u) << 1) * attacks;
	iPlace = placed.place;
	iAnim = placed.anim;
	iFlash = (attacks > 0.0f && placed.anim.w < FLASH_FIRE ? FIRE_COLOR : flashColor.rgb) * placed.anim.w;
	// the red goes away much faster than the lean
	if (staggering > 0.0f && placed.anim.w >= FLASH_FIRE)
		iFlash *= pow(-stagger / STAGGER_ANGLE, 4.0f);
}

/* A spit on the ground: its swing is 1, and it is wide and flat. The walkers use their swing for their legs */
vec3 splat(vec3 pos)
{
	float flat_part = (1.0f - attacks) * iAnim.y;

	return pos * mix(vec3(1.0f), vec3(2.0f, 0.12f, 2.0f), flat_part);
}
