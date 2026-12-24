/*
Puts a point of the player on its bone. The matrices come from skeleton_pose (Skeleton.hpp).
Only what exists in glm too: the tests also compile this file in C++.
*/
layout (location = 0) in vec3 aPos;
layout (location = 1) in vec3 aNormal;
layout (location = 2) in vec2 aTexCoord;
layout (location = 3) in vec3 aLimb;		// the third one is the bone

const int BONES = 14;						// BONE_COUNT in Skeleton.hpp
uniform mat4 bones[BONES];

// point: 1 for a position, 0 for a direction (a normal), which turns but does not move
vec3 on_bone(vec3 v, float point)
{
	return vec3(bones[int(aLimb.z)] * vec4(v, point));
}
