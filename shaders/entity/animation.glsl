/*
Where a vertex of an entity is in the world, with its animation.
Shared by the entity (shaders/entity), its shadow (shaders/entity_shadow) and its pictures (shaders/impostor_bake).
Before it: iPlace, iAnim and iRaise, see instance.glsl
*/
layout (location = 0) in vec3 aPos;
layout (location = 1) in vec3 aNormal;
layout (location = 2) in vec2 aTexCoord;
layout (location = 3) in vec3 aLimb;	// swing direction, height of the joint (the third one is for the player)

const float SWING_ANGLE = 0.8f;
const float RAISE_ANGLE = 2.4f;		// WALKER_RAISE_ANGLE: above the head, in front
const float ARM_JOINT = 0.8f;		// only the arms turn around something higher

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
	if (aLimb.y > ARM_JOINT)
		limbAngle = mix(limbAngle, -RAISE_ANGLE, iRaise);
	v = rotateX(v - joint, limbAngle) + joint;

	// 2) the whole body turns, and goes to its place
	return rotateY(v * iAnim.z, iPlace.w) + vec3(iPlace) * point;
}
