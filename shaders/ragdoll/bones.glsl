/*
Puts a point of a dead walker on its bone. See t_ragdoll_look in Ragdoll.hpp
*/
layout (location = 0) in vec3 aPos;
layout (location = 1) in vec3 aNormal;
layout (location = 2) in vec2 aTexCoord;
layout (location = 3) in vec3 aLimb;		// the third one is the bone

const int BONES = 10;						// WALKER_BONES in EntityModels.hpp

struct Body
{
	mat4 bones[BONES];
	vec4 effect;							// x: the clothes. w: 0 visible, 1 gone
};

layout (std430, binding = 0) readonly buffer Bodies
{
	Body bodies[];
};

// point: 1 for a position, 0 for a direction (a normal), which turns but does not move
vec3 on_bone(vec3 v, float point)
{
	return vec3(bodies[gl_InstanceID].bones[int(aLimb.z)] * vec4(v, point));
}
