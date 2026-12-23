/*
Does a view see an entity, and with which detail. See includes/classes/Game/CrowdPoses.hpp
Only what exists in glm too: the tests also compile this file in C++.
*/
struct View
{
	mat4 matrix;
	vec4 planes[6];
	vec4 eye;
	vec4 clear;
	vec4 camera;
	float pixels;
	float full;
	float simple;
	float unused;
};

const int DETAIL_FULL = 0;		// the same in CrowdPoses.hpp
const int DETAIL_SIMPLE = 1;
const int DETAIL_IMPOSTOR = 2;
const int NOT_SEEN = -1;

const float SHADOW_EDGE = 8.0f;		// pixels of a shadow map

/*
shadow_seen: is the shadow of a sphere on something that the camera sees ?
shadow_inside: is all of it in this shadow map ? A point is read in the first map that holds it, so the next ones do
not need this shadow.
sun: towards it, length 1. The shadow goes from the sphere to the ground, at the height 0.
*/
bool shadow_seen(View camera, vec3 center, float radius, vec3 sun)
{
	vec3 end = center - sun * max(0.0f, (center.y + radius) / max(sun.y, 0.01f));

	// all behind the same side of what the camera sees
	for (int i = 0; i < 6; i++)
		if (max(dot(vec3(camera.planes[i]), center), dot(vec3(camera.planes[i]), end)) + camera.planes[i].w < -radius)
			return false;
	return true;
}

bool shadow_inside(View sharper, vec3 center, float radius, vec3 sun)
{
	vec3 end = center - sun * max(0.0f, (center.y + radius) / max(sun.y, 0.01f));
	// sun.glsl does not read the edge of a map, and starts a bit above the surface
	float inside = radius + SHADOW_EDGE / sharper.pixels;

	// the sides: the shadow goes along them. Then the end of the map: what is after it is not in the map
	for (int i = 0; i < 4; i++)
		if (dot(vec3(sharper.planes[i]), center) + sharper.planes[i].w < inside)
			return false;
	return dot(vec3(sharper.planes[5]), end) + sharper.planes[5].w >= inside;
}

// everything of the entity is in the sphere. height: its size in blocks
int view_detail(View view, vec3 center, float radius, float height)
{
	for (int i = 0; i < 6; i++)
		if (dot(vec3(view.planes[i]), center) + view.planes[i].w < -radius)
			return NOT_SEEN;
	if (min(distance(center, vec3(view.clear)), distance(center, vec3(view.camera))) - radius > view.clear.w)
		return NOT_SEEN;

	// w: the distance in front of the camera, or 1 for a shadow map
	float far = (view.matrix * vec4(center, 1.0f)).w;
	float size = height * view.pixels;
	if (size >= view.full * far)
		return DETAIL_FULL;
	return size >= view.simple * far ? DETAIL_SIMPLE : DETAIL_IMPOSTOR;
}
