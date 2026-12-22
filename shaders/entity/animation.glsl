/*
Where a vertex of an entity is in the world, with its animation.
Shared by the entity (shaders/entity) and its shadow (shaders/entity_shadow).
Only functions and types that exist in glm too: the tests also compile this file in C++.
*/
layout (location = 0) in vec3 aPos;
layout (location = 1) in vec3 aNormal;
layout (location = 2) in vec2 aTexCoord;
layout (location = 3) in vec3 aLimb;

layout (location = 4) in vec4 iPlace;
layout (location = 5) in vec4 iAnim;
layout (location = 6) in vec4 iEffect;
layout (location = 7) in vec4 iPose;

/*
aLimb   : swing direction, height of the joint, part (1: right arm, 2: left arm, 3: head)
iPlace  : world position, yaw
iAnim   : walk phase, swing, scale, tilt
iEffect : flash color, fade
iPose   : angles of the right arm, left arm, body (forwards), head (side)
*/

const float SWING_ANGLE = 0.8f;		// LIMB_SWING_ANGLE in PlayerAnimation.hpp

vec3 rotateX(vec3 p, float angle)
{
	float c = cos(angle);
	float s = sin(angle);
	return vec3(p.x, c * p.y - s * p.z, s * p.y + c * p.z);
}

vec3 rotateY(vec3 p, float angle)
{
	float c = cos(angle);
	float s = sin(angle);
	return vec3(c * p.x + s * p.z, p.y, c * p.z - s * p.x);
}

// point: 1 for a position, 0 for a direction (a normal), which turns but does not move
vec3 animate(vec3 v, float point)
{
	float phase = iAnim.x;
	float swing = iAnim.y;
	vec3 joint = vec3(0.0f, aLimb.y, 0.0f) * point;

	// 1) the limb turns around its joint, the head on the neck
	float limbAngle = aLimb.x * sin(phase) * swing * SWING_ANGLE;
	if (aLimb.z == 1.0f)
		limbAngle += iPose.x;
	if (aLimb.z == 2.0f)
		limbAngle += iPose.y;
	v = rotateX(v - joint, limbAngle) + joint;
	if (aLimb.z == 3.0f)
		v = rotateY(v, iPose.w);

	// 2) the whole body : leans forwards or falls on its back, turns, goes to its place
	v = rotateX(v * iAnim.z, iPose.z - iAnim.w);
	return rotateY(v, iPlace.w) + vec3(iPlace) * point;
}
