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

/*
aLimb   : swing direction, height of the joint (the third one is for the player)
iPlace  : world position, yaw
iAnim   : walk phase, swing, scale, tilt
iEffect : flash color, fade
*/

const float SWING_ANGLE = 0.8f;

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

	// 1) the limb turns around its joint
	float limbAngle = aLimb.x * sin(phase) * swing * SWING_ANGLE;
	v = rotateX(v - joint, limbAngle) + joint;

	// 2) the whole body : falls on its back, turns, goes to its place
	v = rotateX(v * iAnim.z, -iAnim.w);
	return rotateY(v, iPlace.w) + vec3(iPlace) * point;
}
