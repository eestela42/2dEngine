/*
The entity that a vertex belongs to. load_instance() first, then the variables below can be used.
The compute shader (shaders/entity_cull) made the list of who is seen: it only has their numbers.
*/
#include "pose.glsl"

layout (location = 4) in uint iEntity;

layout (std430, binding = 1) readonly buffer Poses
{
	Pose poses[];
};

uniform float blend;
uniform vec4 flashColor;	// more than 1: brighter than what the sun lights

vec4 iPlace;				// world position, yaw
vec4 iAnim;					// walk phase, swing, scale
vec4 iEffect;				// flash color, how much is gone

void load_instance()
{
	Placed placed = pose_at(poses[iEntity], blend);

	iPlace = placed.place;
	iAnim = placed.anim;
	iEffect = vec4(flashColor.rgb * placed.anim.w, 0.0);
}
