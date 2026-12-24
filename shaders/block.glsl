/*
The ground and the blocks: dirt, stone, bricks. Needs sun.glsl and look.glsl before it.
Only what exists in glm too: the tests also compile this file in C++.

The images made by Surface.cpp repeat every few blocks. To hide it, the plane is cut in hexagons,
and each one takes the image from another place, turned by another angle. Where they meet, the
highest pixels stay in front, so there is no blur.
*/
uniform sampler2DArray surfaces;	// for each surface: its color, then its detail (Surface.hpp)
uniform vec4 groundLook;			// color, part that is damp
uniform vec4 stoneLook;				// color, part of the blocks made of bricks
uniform float relief;

const float DIRT_IMAGE = 0.0f;			// e_surface
const float STONE_IMAGE = 1.0f;
const float DIRT_SIZE = 3.0f;		// blocks covered by one image
const float STONE_SIZE = 2.0f;

struct Texel
{
	vec3 color;
	vec2 slope;
	float height;
};

struct Material
{
	vec3 color;
	vec3 normal;
	float gloss;		// 0: matt, 1: wet
	float open;			// how much of the sky it sees, less in the holes
};

// always the same number, 0..1, for the same input
float random(ivec2 at, int salt)
{
	uint h = uint(at.x) * 0x85EBCA77u ^ uint(at.y) * 0xC2B2AE3Du ^ uint(salt) * 0x9E3779B1u;
	h = (h ^ (h >> 15)) * 0x7FEB352Du;
	h = (h ^ (h >> 13)) * 0x846CA68Bu;
	return float((h >> 8) & 0xFFFFu) / 65535.0f;
}

// smooth, one random value per unit
float patches(vec2 at, int salt)
{
	ivec2 cell = ivec2(floor(at));
	vec2 part = at - floor(at);
	vec2 k = part * part * (3.0f - 2.0f * part);
	return mix(mix(random(cell, salt), random(cell + ivec2(1, 0), salt), k.x),
		mix(random(cell + ivec2(0, 1), salt), random(cell + ivec2(1, 1), salt), k.x), k.y);
}

vec2 turn(vec2 v, float angle)
{
	float c = cos(angle);
	float s = sin(angle);
	return vec2(c * v.x - s * v.y, s * v.x + c * v.y);
}

// the image as this hexagon has it. dx, dy: how much at changes in one pixel of the screen
Texel hexagon_texel(float surface, vec2 at, vec2 dx, vec2 dy, ivec2 hexagon)
{
	float angle = 6.2831853f * random(hexagon, 1);
	vec2 uv = turn(at, angle) + vec2(random(hexagon, 2), random(hexagon, 3));
	vec2 x = turn(dx, angle);
	vec2 y = turn(dy, angle);
	vec3 detail = vec3(textureGrad(surfaces, vec3(uv, surface * 2.0f + 1.0f), x, y));
	Texel texel;

	texel.color = vec3(textureGrad(surfaces, vec3(uv, surface * 2.0f), x, y));
	texel.slope = turn(vec2(detail) * 2.0f - 1.0f, -angle);
	texel.height = detail.z;
	return texel;
}

Texel surface_texel(float surface, vec2 at, vec2 dx, vec2 dy)
{
	// the 3 closest hexagons, and how close they are
	vec2 grid = at * 2.0f;
	grid = vec2(grid.x - 0.57735027f * grid.y, 1.15470054f * grid.y);
	ivec2 cell = ivec2(floor(grid));
	vec2 part = grid - floor(grid);
	float third = 1.0f - part.x - part.y;
	int side = third > 0.0f ? 0 : 1;
	vec3 near = third > 0.0f ? vec3(third, part.y, part.x) : vec3(-third, 1.0f - part.y, 1.0f - part.x);

	Texel a = hexagon_texel(surface, at, dx, dy, cell + ivec2(side, side));
	Texel b = hexagon_texel(surface, at, dx, dy, cell + ivec2(side, 1 - side));
	Texel c = hexagon_texel(surface, at, dx, dy, cell + ivec2(1 - side, side));

	vec3 weight = near * near * near * (0.02f + vec3(a.height, b.height, c.height));
	weight = weight * weight;
	weight = weight / (weight.x + weight.y + weight.z);

	Texel texel;
	texel.color = a.color * weight.x + b.color * weight.y + c.color * weight.z;
	texel.slope = a.slope * weight.x + b.slope * weight.y + c.slope * weight.z;
	texel.height = a.height * weight.x + b.height * weight.y + c.height * weight.z;
	return texel;
}

// on: x and z of the world
Material ground_material(vec2 on, vec2 dx, vec2 dy)
{
	Texel dirt = surface_texel(DIRT_IMAGE, on / DIRT_SIZE, dx / DIRT_SIZE, dy / DIRT_SIZE);
	float large = patches(on * 0.043f, 11) * 0.6f + patches(on * 0.13f, 12) * 0.4f;
	float small = patches(on * 0.45f, 13) * 0.6f + patches(on * 1.1f, 14) * 0.4f;
	// the water stays in the low parts
	float level = large * 0.65f + small * 0.35f + (0.5f - dirt.height) * 0.5f;
	float damp = groundLook.w <= 0.0f ? 0.0f : smoothstep(0.88f - groundLook.w * 0.75f, 1.05f - groundLook.w * 0.75f, level);
	Material material;

	material.color = to_linear(dirt.color) * vec3(groundLook) * (0.72f + 0.28f * small + 0.32f * large) * mix(1.0f, 0.45f, damp);
	material.normal = normalize(vec3(-dirt.slope.x * relief, 1.0f, -dirt.slope.y * relief) * vec3(1.0f - 0.5f * damp, 1.0f, 1.0f - 0.5f * damp));
	material.gloss = damp * 0.6f;
	material.open = mix(1.0f, smoothstep(0.1f, 0.65f, dirt.height), 0.6f);
	return material;
}

/*
face: the side of the block, one of the 6 directions of the axes.
pixel: the size of a pixel of the screen there, in blocks: thin lines fade away in the distance.
*/
Material stone_material(vec3 position, vec3 face, vec2 dx, vec2 dy, float pixel)
{
	// the two directions of this side
	vec3 across = abs(face.x) > 0.5f ? vec3(0.0f, 0.0f, 1.0f) : vec3(1.0f, 0.0f, 0.0f);
	vec3 along = abs(face.y) > 0.5f ? vec3(0.0f, 0.0f, 1.0f) : vec3(0.0f, 1.0f, 0.0f);
	vec2 on = vec2(dot(position, across), dot(position, along));

	// which block it is: a bit inside of it
	vec3 inside = floor(position - face * 0.5f);
	ivec2 block = ivec2(int(inside.x), int(inside.z));
	bool bricks = random(block, 21) < stoneLook.w;

	// the stone this point belongs to, and how far its edge is. No edge is really straight
	vec2 bent = on + 0.016f * (vec2(patches(on * 7.0f, 22), patches(on * 7.0f, 23)) - 0.5f);
	vec2 size = bricks ? vec2(0.5f, 0.25f) : vec2(1.0f, 1.0f);
	vec2 place = bent / size;
	float row = floor(place.y);
	if (bricks)
		place.x += 0.5f * mod(row, 2.0f);
	ivec2 id = ivec2(floor(place)) * 7 + (bricks ? block * 3 : block * 5) + ivec2(face * 11.0f);
	vec2 center = (fract(place) - 0.5f) * size;
	vec2 edge = size * 0.5f - abs(center);
	float distance_to_edge = min(edge.x, edge.y);
	// a block of one stone has no joint, only worn edges
	float joint = bricks ? 1.0f - smoothstep(0.005f, 0.015f + pixel, distance_to_edge) : 0.0f;
	float worn = 1.0f - smoothstep(0.006f, 0.045f + pixel, distance_to_edge);

	// each stone is cut from another place of the image
	vec2 moved = on / STONE_SIZE + vec2(random(id, 24), random(id, 25)) * 17.0f;
	Texel stone = surface_texel(STONE_IMAGE, moved, dx / STONE_SIZE, dy / STONE_SIZE);
	float shade = 0.66f + 0.62f * random(id, 26);
	vec3 tint = mix(vec3(0.95f, 0.98f, 1.03f), vec3(1.06f, 1.0f, 0.92f), random(id, 27));
	Material material;

	// the edges go down to the joint
	vec2 slope = stone.slope * 0.8f;
	vec2 outward = edge.x < edge.y ? vec2(sign(center.x), 0.0f) : vec2(0.0f, sign(center.y));
	slope = slope * (1.0f - joint * 0.5f) - outward * worn * 0.9f;

	vec3 mortar = vec3(0.050f, 0.046f, 0.041f) * (0.5f + 1.0f * stone.height);
	material.color = mix(to_linear(stone.color) * shade * tint, mortar, joint) * vec3(stoneLook);
	// dirt at the bottom, and dark traces going down
	float traces = patches(vec2(on.x * 3.1f, on.y * 0.7f), 28) * patches(on * 1.3f, 29);
	float bottom = abs(face.y) > 0.5f ? 0.0f : 1.0f - smoothstep(0.0f, 0.35f, position.y - 0.18f * patches(on * 5.0f, 30));
	material.color = material.color * (1.0f - 0.6f * smoothstep(0.25f, 0.6f, traces));
	material.color = mix(material.color, vec3(0.040f, 0.030f, 0.021f) * vec3(groundLook), bottom * 0.75f);

	material.normal = normalize(face - (across * slope.x + along * slope.y) * relief);
	material.gloss = 0.14f * (1.0f - joint);
	material.open = (1.0f - 0.45f * joint) * mix(1.0f, smoothstep(0.1f, 0.6f, stone.height), 0.45f) * (1.0f - 0.35f * bottom);
	return material;
}

// the light of a material. face: the normal without its relief
vec3 light_material(Material material, vec3 position, vec3 face)
{
	vec3 sun = vec3(sunLight);
	vec3 look = normalize(vec3(lookCamera) - position);
	vec3 light = skylight(material.normal) * material.open;
	float facing = dot(face, sun);
	float shine = 0.0f;

	if (facing > 0.0f)
	{
		float visible = sun_visible(position, face, facing) * sunLight.w;
		float half_way = max(0.0f, dot(material.normal, normalize(sun + look)));
		light += vec3(sunColor) * (visible * max(0.0f, dot(material.normal, sun)));
		shine = visible * material.gloss * pow(half_way, mix(12.0f, 60.0f, material.gloss)) * 0.16f;
	}
	// what is wet reflects the sky, more when we look along it
	float graze = pow(clamp(1.0f - dot(material.normal, look), 0.0f, 1.0f), 4.0f);
	return material.color * light + vec3(sunColor) * shine
		+ vec3(skyColor) * (ambientLight * material.gloss * (0.01f + 0.12f * graze) * material.open);
}

vec3 block_color(vec3 position, vec3 face, vec3 dx, vec3 dy)
{
	bool ground = face.y > 0.5f && position.y < 0.001f;
	// how much the two coordinates of this side change in a pixel
	vec2 x = abs(face.y) > 0.5f ? vec2(dx.x, dx.z) : (abs(face.x) > 0.5f ? vec2(dx.z, dx.y) : vec2(dx.x, dx.y));
	vec2 y = abs(face.y) > 0.5f ? vec2(dy.x, dy.z) : (abs(face.x) > 0.5f ? vec2(dy.z, dy.y) : vec2(dy.x, dy.y));

	if (ground)
		return light_material(ground_material(vec2(position.x, position.z), x, y), position, face);
	return light_material(stone_material(position, face, x, y, max(length(x), length(y))), position, face);
}
