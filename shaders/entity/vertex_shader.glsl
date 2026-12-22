#version 450 core

layout (location = 0) in vec3 aPos;
layout (location = 1) in vec3 aNormal;
layout (location = 2) in vec2 aTexCoord;
layout (location = 3) in vec2 aLimb;

layout (location = 4) in vec4 iPlace;
layout (location = 5) in vec4 iAnim;
layout (location = 6) in vec4 iEffect;

/*
aLimb   : swing direction, height of the joint
iPlace  : world position, yaw
iAnim   : walk phase, swing, scale, tilt
iEffect : flash color, fade
*/

out vec2 TexCoord;
out float light;
flat out vec4 effect;

uniform mat4 proj;
uniform mat4 view;

const float SWING_ANGLE = 0.8;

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

void main()
{
	float phase = iAnim.x;
	float swing = iAnim.y;
	vec3 joint = vec3(0.0, aLimb.y, 0.0);

	// 1) the limb turns around its joint
	float limbAngle = aLimb.x * sin(phase) * swing * SWING_ANGLE;
	vec3 pos = rotateX(aPos - joint, limbAngle) + joint;
	vec3 normal = rotateX(aNormal, limbAngle);

	// 2) the whole body : falls on its back, turns, goes to its place
	pos = rotateY(rotateX(pos * iAnim.z, -iAnim.w), iPlace.w);
	normal = rotateY(rotateX(normal, -iAnim.w), iPlace.w);

	light = 0.65 + 0.35 * dot(normal, normalize(vec3(0.4, 1.0, 0.6)));
	TexCoord = aTexCoord;
	effect = iEffect;
	gl_Position = proj * view * vec4(pos + iPlace.xyz, 1.0);
}
