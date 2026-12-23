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
