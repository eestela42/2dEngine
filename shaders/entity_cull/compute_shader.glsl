#version 450 core

/*
Who is drawn: each entity is compared with each view, and its number goes in the list of what this view draws
with this detail. The view 0 is the camera, the others are the shadow maps, from the sharpest.
The lists are then drawn without asking the CPU how long they are (glMultiDrawElementsIndirect).
*/
layout (local_size_x = 64) in;

#include "../entity/pose.glsl"
#include "view.glsl"

struct Command			// the format is the one of OpenGL
{
	uint indices;
	uint instances;
	uint firstIndex;
	int firstVertex;
	uint firstInstance;	// where its list starts
};

layout (std430, binding = 1) readonly buffer PosesBefore { Pose before[]; };
layout (std430, binding = 2) readonly buffer PosesNow { Pose now[]; };
layout (std430, binding = 3) readonly buffer Views { View views[]; };
layout (std430, binding = 4) buffer Commands { Command commands[]; };
layout (std430, binding = 5) writeonly buffer Lists { uint lists[]; };

uniform float blend;
uniform int viewCount;
uniform int commandsPerView;

// the model of this dispatch
uniform int firstEntity;
uniform int entityCount;
uniform int firstCommand;	// of the first view, one per detail
uniform int details;		// how many it has
uniform float attacks;		// see split_raise
uniform float lying;		// see split_lean
uniform vec4 shape;			// height of its middle, radius around it, height

void main()
{
	if (gl_GlobalInvocationID.x >= uint(entityCount))
		return;
	uint entity = uint(firstEntity) + gl_GlobalInvocationID.x;
	Placed placed = pose_between(before[entity], now[entity], blend);
	float raise = split_raise(placed.place, attacks);
	split_lean(placed.place, placed.anim, raise, lying);
	split_rise(placed.place, raise, placed.anim.z);
	float scale = placed.anim.z;
	if (scale <= 0.0)
		return;
	vec3 center = placed.place.xyz + vec3(0.0, shape.x * scale, 0.0);

	float radius = shape.y * scale;
	bool shadow = true;		// it still has to be in a shadow map

	for (int v = 0; v < viewCount; v++)
	{
		if (v == 1)
			shadow = shadow_seen(views[0], center, radius, views[1].eye.xyz);
		if (!shadow)
			break;
		int detail = view_detail(views[v], center, radius, shape.z * scale);
		if (detail == NOT_SEEN)
			continue;
		if (v > 0)
			shadow = !shadow_inside(views[v], center, radius, views[v].eye.xyz);
		int command = v * commandsPerView + firstCommand + min(detail, details - 1);
		uint place = atomicAdd(commands[command].instances, 1u);
		lists[commands[command].firstInstance + place] = entity;
	}
}
