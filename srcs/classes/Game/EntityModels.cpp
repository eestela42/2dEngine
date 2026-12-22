#include <classes/Game/EntityModels.hpp>

#include <algorithm>
#include <cmath>

#define WALKER_PIXEL	(0.75f / 16)	// size of a pixel in blocks
#define TEXEL_PER_PIXEL	8				// pixels of the atlas for a pixel of the model

/* the ends of the lines of parts below: how they move */
#define STILL			0, 0, LIMB_NONE
#define HEAD			0, 0, LIMB_HEAD
#define RIGHT_ARM		-1, 22, LIMB_RIGHT_ARM
#define LEFT_ARM		1, 22, LIMB_LEFT_ARM
#define RIGHT_LEG		1, 12, LIMB_NONE
#define LEFT_LEG		-1, 12, LIMB_NONE

/* A dead man in rags: thin, with long arms */
static const std::vector<t_part>	g_walker = {
	/*	corner					size				material				round	bottom	moves */
	{-2.4f, 24.6f, -2.3f,		4.8f, 6.8f, 5.4f,	MATERIAL_SKIN,			0.95f,	0.80f,	STILL},		// head
	{-1.7f, 23.8f, 0.2f,		3.4f, 2.0f, 3.0f,	MATERIAL_SKIN,			0.60f,	0.80f,	STILL},		// jaw
	{-1.7f, 27.9f, 2.0f,		1.3f, 1.1f, 0.8f,	MATERIAL_BLACK,			0,		1,		STILL},		// eyes
	{0.4f, 27.9f, 2.0f,			1.3f, 1.1f, 0.8f,	MATERIAL_BLACK,			0,		1,		STILL},
	{-1.3f, 22.4f, -1.3f,		2.6f, 3.0f, 2.6f,	MATERIAL_SKIN,			0,		1,		STILL},		// neck
	{-3.8f, 14.0f, -2.0f,		7.6f, 9.4f, 4.2f,	MATERIAL_RAGS,			0.80f,	0.70f,	STILL},		// chest
	{-3.0f, 11.0f, -1.7f,		6.0f, 4.6f, 3.4f,	MATERIAL_TROUSERS,		0.70f,	1.05f,	STILL},		// hips
	{-7.0f, 17.6f, -1.5f,		3.0f, 5.4f, 3.0f,	MATERIAL_RAGS,			0.80f,	0.95f,	-1, 22, LIMB_NONE},	// right arm
	{-6.6f, 8.6f, -1.1f,		2.2f, 10.0f, 2.2f,	MATERIAL_SKIN,			0.80f,	0.75f,	-1, 22, LIMB_NONE},
	{-6.6f, 6.2f, -1.2f,		2.1f, 3.0f, 2.6f,	MATERIAL_SKIN,			0,		0.55f,	-1, 22, LIMB_NONE},
	{4.0f, 17.6f, -1.5f,		3.0f, 5.4f, 3.0f,	MATERIAL_RAGS,			0.80f,	0.95f,	1, 22, LIMB_NONE},	// left arm
	{4.4f, 8.6f, -1.1f,			2.2f, 10.0f, 2.2f,	MATERIAL_SKIN,			0.80f,	0.75f,	1, 22, LIMB_NONE},
	{4.5f, 6.2f, -1.2f,			2.1f, 3.0f, 2.6f,	MATERIAL_SKIN,			0,		0.55f,	1, 22, LIMB_NONE},
	{-3.3f, 5.0f, -1.5f,		2.9f, 7.6f, 3.1f,	MATERIAL_TROUSERS,		0.80f,	0.80f,	RIGHT_LEG},
	{-3.0f, 0.6f, -1.1f,		2.2f, 5.4f, 2.4f,	MATERIAL_SKIN,			0.70f,	0.80f,	RIGHT_LEG},
	{-3.2f, 0.0f, -1.3f,		2.5f, 1.4f, 4.4f,	MATERIAL_SKIN,			0,		1.05f,	RIGHT_LEG},
	{0.4f, 5.0f, -1.5f,			2.9f, 7.6f, 3.1f,	MATERIAL_TROUSERS,		0.80f,	0.80f,	LEFT_LEG},
	{0.8f, 0.6f, -1.1f,			2.2f, 5.4f, 2.4f,	MATERIAL_SKIN,			0.70f,	0.80f,	LEFT_LEG},
	{0.7f, 0.0f, -1.3f,			2.5f, 1.4f, 4.4f,	MATERIAL_SKIN,			0,		1.05f,	LEFT_LEG},
};

/* A ball of iron, with its fuse */
static const std::vector<t_part>	g_bomb = {
	{-4.0f, 0.0f, -4.0f,		8.0f, 8.0f, 8.0f,	MATERIAL_DARK_METAL,	1.00f,	1,		STILL},
	{-1.3f, 7.4f, -1.3f,		2.6f, 1.4f, 2.6f,	MATERIAL_BRASS,			0.30f,	1.1f,	STILL},
	{-0.4f, 8.6f, -0.4f,		0.8f, 2.6f, 0.8f,	MATERIAL_WOOD,			0,		1,		STILL},
};

/* A line of light, at GUN_HEIGHT */
static const std::vector<t_part>	g_bullet = {
	{-0.2f, 13.4f, -12.0f,		0.4f, 0.4f, 20.0f,	MATERIAL_BRASS,			0,		1,		STILL},
};

/* Long coat, hood, mask with goggles, bag. The hands are at y = 12 and the shoulders at 22, for the guns */
static const std::vector<t_part>	g_player = {
	{-2.6f, 24.8f, -2.7f,		5.2f, 6.6f, 5.8f,	MATERIAL_BLACK,			0.80f,	0.85f,	HEAD},		// mask
	{-3.3f, 24.6f, -3.7f,		6.6f, 7.8f, 6.2f,	MATERIAL_COAT,			0.85f,	0.95f,	HEAD},		// hood
	{-1.5f, 25.0f, 2.4f,		3.0f, 2.4f, 1.8f,	MATERIAL_DARK_METAL,	0.60f,	0.80f,	HEAD},		// filter
	{-2.4f, 28.0f, 2.3f,		2.1f, 1.7f, 1.0f,	MATERIAL_GLASS,			0.40f,	1,		HEAD},		// goggles
	{0.3f, 28.0f, 2.3f,			2.1f, 1.7f, 1.0f,	MATERIAL_GLASS,			0.40f,	1,		HEAD},
	{-2.9f, 22.6f, -2.6f,		5.8f, 2.8f, 5.2f,	MATERIAL_COAT,			0.70f,	1.15f,	STILL},		// collar
	{-4.3f, 13.0f, -2.3f,		8.6f, 10.4f, 4.8f,	MATERIAL_COAT,			0.70f,	0.82f,	STILL},		// chest
	{-3.8f, 12.0f, -2.5f,		7.6f, 1.6f, 5.0f,	MATERIAL_LEATHER,		0.20f,	1,		STILL},		// belt
	{-0.8f, 12.0f, 2.3f,		1.6f, 1.6f, 0.5f,	MATERIAL_BRASS,			0,		1,		STILL},
	{-3.8f, 8.2f, -2.5f,		7.6f, 4.4f, 5.0f,	MATERIAL_COAT,			0.50f,	1.18f,	STILL},		// bottom of the coat
	{-7.7f, 16.4f, -1.8f,		3.6f, 7.0f, 3.6f,	MATERIAL_COAT,			0.85f,	0.88f,	RIGHT_ARM},
	{-7.4f, 12.4f, -1.5f,		3.0f, 5.0f, 3.0f,	MATERIAL_COAT,			0.70f,	0.95f,	RIGHT_ARM},
	{-7.4f, 10.8f, -1.4f,		2.8f, 2.6f, 2.8f,	MATERIAL_LEATHER,		0.70f,	0.85f,	RIGHT_ARM},	// glove
	{4.1f, 16.4f, -1.8f,		3.6f, 7.0f, 3.6f,	MATERIAL_COAT,			0.85f,	0.88f,	LEFT_ARM},
	{4.4f, 12.4f, -1.5f,		3.0f, 5.0f, 3.0f,	MATERIAL_COAT,			0.70f,	0.95f,	LEFT_ARM},
	{4.6f, 10.8f, -1.4f,		2.8f, 2.6f, 2.8f,	MATERIAL_LEATHER,		0.70f,	0.85f,	LEFT_ARM},
	{-3.8f, 5.0f, -1.9f,		3.6f, 7.6f, 3.8f,	MATERIAL_TROUSERS,		0.80f,	0.85f,	RIGHT_LEG},
	{-3.8f, 2.0f, -1.8f,		3.5f, 4.4f, 3.7f,	MATERIAL_LEATHER,		0.60f,	0.90f,	RIGHT_LEG},	// boot
	{-3.8f, 0.0f, -1.9f,		3.5f, 2.6f, 5.6f,	MATERIAL_LEATHER,		0.55f,	1.05f,	RIGHT_LEG},
	{0.2f, 5.0f, -1.9f,			3.6f, 7.6f, 3.8f,	MATERIAL_TROUSERS,		0.80f,	0.85f,	LEFT_LEG},
	{0.3f, 2.0f, -1.8f,			3.5f, 4.4f, 3.7f,	MATERIAL_LEATHER,		0.60f,	0.90f,	LEFT_LEG},
	{0.3f, 0.0f, -1.9f,			3.5f, 2.6f, 5.6f,	MATERIAL_LEATHER,		0.55f,	1.05f,	LEFT_LEG},
	{-3.2f, 13.6f, -5.8f,		6.4f, 7.6f, 3.8f,	MATERIAL_LEATHER,		0.50f,	1.05f,	STILL},		// bag
	{-3.9f, 21.0f, -5.6f,		7.8f, 2.8f, 2.8f,	MATERIAL_TROUSERS,		0.90f,	1,		STILL},		// blanket
};

/*
The guns are in the right hand (x = -6, y = 12) and move with the arm. The arm hangs: the gun looks
down (-y) and its top is +z. When the arm is raised, it looks forward and its top is up.
*/
static const std::vector<t_part>	g_gun_parts[GUN_COUNT] = {
	{	/* GUN_PISTOL */
		{-6.7f, 5.4f, 1.0f,		1.4f, 7.6f, 1.7f,	MATERIAL_STEEL,			0.20f,	1,		RIGHT_ARM},	// slide
		{-6.6f, 6.4f, 0.0f,		1.2f, 6.0f, 1.2f,	MATERIAL_DARK_METAL,	0,		1,		RIGHT_ARM},
		{-6.6f, 10.6f, -3.0f,	1.2f, 1.9f, 3.6f,	MATERIAL_BLACK,			0.20f,	1,		RIGHT_ARM},	// grip
	},
	{	/* GUN_RIFLE */
		{-6.9f, 4.6f, 0.0f,		1.8f, 10.0f, 2.6f,	MATERIAL_DARK_METAL,	0.20f,	1,		RIGHT_ARM},	// body
		{-6.4f, 0.4f, 1.0f,		0.8f, 4.6f, 0.8f,	MATERIAL_STEEL,			0,		1,		RIGHT_ARM},	// barrel
		{-6.8f, 2.6f, 0.4f,		1.6f, 3.6f, 2.0f,	MATERIAL_BLACK,			0.40f,	1,		RIGHT_ARM},
		{-6.6f, 7.0f, -4.4f,	1.2f, 2.0f, 4.8f,	MATERIAL_STEEL,			0.10f,	1,		RIGHT_ARM},	// magazine
		{-6.7f, 14.4f, 0.6f,	1.4f, 5.6f, 2.6f,	MATERIAL_BLACK,			0.30f,	1,		RIGHT_ARM},	// stock
		{-6.4f, 8.6f, 2.5f,		0.8f, 3.4f, 1.0f,	MATERIAL_DARK_METAL,	0,		1,		RIGHT_ARM},	// sight
	},
	{	/* GUN_SHOTGUN */
		{-7.1f, 1.4f, 1.0f,		1.1f, 10.0f, 1.1f,	MATERIAL_STEEL,			0.40f,	1,		RIGHT_ARM},	// two barrels
		{-6.0f, 1.4f, 1.0f,		1.1f, 10.0f, 1.1f,	MATERIAL_STEEL,			0.40f,	1,		RIGHT_ARM},
		{-7.1f, 4.4f, -0.8f,	2.2f, 4.4f, 2.0f,	MATERIAL_WOOD,			0.50f,	1,		RIGHT_ARM},	// pump
		{-7.0f, 9.6f, -0.2f,	2.0f, 5.0f, 2.8f,	MATERIAL_DARK_METAL,	0.20f,	1,		RIGHT_ARM},	// body
		{-6.8f, 14.2f, 0.6f,	1.6f, 6.4f, 2.6f,	MATERIAL_WOOD,			0.40f,	1,		RIGHT_ARM},	// stock
	},
	{	/* GUN_SNIPER */
		{-6.9f, 5.4f, 0.0f,		1.8f, 9.6f, 2.4f,	MATERIAL_WOOD,			0.40f,	1,		RIGHT_ARM},	// body
		{-6.4f, -3.6f, 1.0f,	0.8f, 9.6f, 0.8f,	MATERIAL_STEEL,			0,		1,		RIGHT_ARM},	// barrel
		{-6.7f, -4.6f, 0.7f,	1.4f, 1.8f, 1.4f,	MATERIAL_DARK_METAL,	0.30f,	1,		RIGHT_ARM},
		{-6.9f, 6.4f, 3.2f,		1.8f, 6.6f, 1.8f,	MATERIAL_BLACK,			0.80f,	1,		RIGHT_ARM},	// scope
		{-6.6f, 6.2f, 3.5f,		1.2f, 0.4f, 1.2f,	MATERIAL_GLASS,			0,		1,		RIGHT_ARM},
		{-6.7f, 14.6f, 0.4f,	1.4f, 6.4f, 2.8f,	MATERIAL_WOOD,			0.40f,	1,		RIGHT_ARM},	// stock
	},
};

/*
A side of a part is a grid: its lines are where the round edges start (-1 and 1 are the edges).
More lines when it is very round.
*/
static std::vector<float>	grid_lines(float edge)
{
	if (edge <= 0)
		return {-1, 1};
	const float	flat = 1 - edge;
	const float	middle = (1 + flat) / 2;
	if (edge > 0.9f)
		return {-1, -middle, -middle / 2, middle / 2, middle, 1};
	if (edge > 0.6f)
		return {-1, -middle, middle, 1};
	return {-1, -flat, flat, 1};
}

/* A point of the box, brought to the round shape inside of it */
static void	round_point(const t_part *part, float radius, glm::vec3 half, t_entity_vertex *vertex)
{
	const glm::vec3 core = glm::max(half - radius, glm::vec3(0));

	if (radius > 0)
	{
		const glm::vec3 inside = glm::clamp(vertex->pos, -core, core);
		vertex->normal = glm::normalize(vertex->pos - inside);
		vertex->pos = inside + vertex->normal * radius;
	}
	/* larger or thinner at the bottom */
	const float width = glm::mix(part->bottom, 1.0f, (vertex->pos.y / half.y + 1) / 2);
	vertex->pos.x *= width;
	vertex->pos.z *= width;
}

/* normal = right x up. at: the corner of this side in the unfolded box, in pixels */
static void	add_side(std::vector<t_entity_vertex> &out, const t_part *part, float pixel,
				glm::vec3 normal, glm::vec3 right, glm::vec3 up, glm::vec2 at)
{
	const glm::vec3	half = glm::vec3(part->w, part->h, part->d) * 0.5f;
	const glm::vec3	center = glm::vec3(part->x, part->y, part->z) + half;
	const float		radius = part->round * std::min(half.x, std::min(half.y, half.z)) * 0.999f;
	const float		width = glm::dot(glm::abs(right), half), height = glm::dot(glm::abs(up), half);
	const std::vector<float>	columns = grid_lines(radius / width), rows = grid_lines(radius / height);
	const int		corners[6][2] = {{0, 0}, {1, 0}, {1, 1}, {0, 0}, {1, 1}, {0, 1}};
	const glm::vec2	material(part->material % ATLAS_SIDE, part->material / ATLAS_SIDE);

	for (size_t row = 0; row + 1 < rows.size(); row++)
		for (size_t column = 0; column + 1 < columns.size(); column++)
			for (const int *corner : corners)
			{
				const float		a = columns[column + corner[0]], b = rows[row + corner[1]];
				t_entity_vertex	vertex;

				vertex.pos = (normal + right * a + up * b) * half;
				vertex.normal = normal;
				round_point(part, radius, half, &vertex);
				vertex.pos = (vertex.pos + center) * pixel;
				vertex.limb = glm::vec3(part->swing, part->joint * pixel, part->limb);
				/* it stays inside of its material: the edge is stretched on a part too big for it */
				const glm::vec2 texel = (at + glm::vec2((a + 1) * width, (b + 1) * height)) * (float)TEXEL_PER_PIXEL;
				const glm::vec2 margin(4);
				const float		room = ATLAS_MATERIAL - 2 * margin.x;
				vertex.uv = (material * (float)ATLAS_MATERIAL + margin + glm::min(texel, glm::vec2(room))) / (float)ATLAS_SIZE;
				out.push_back(vertex);
			}
}

static std::vector<t_entity_vertex>	build(const std::vector<t_part> &parts, float pixel)
{
	const glm::vec3					x(1, 0, 0), y(0, 1, 0), z(0, 0, 1);
	std::vector<t_entity_vertex>	out;

	for (const t_part &part : parts)
	{
		/* the sides turn around the box, so a cloth goes on from one to the next */
		add_side(out, &part, pixel, z, x, y, {part.d, 0});						// front
		add_side(out, &part, pixel, x, -z, y, {part.d + part.w, 0});			// left
		add_side(out, &part, pixel, -x, z, y, {0, 0});							// right
		add_side(out, &part, pixel, -z, -x, y, {part.d, part.h});				// back
		add_side(out, &part, pixel, y, x, -z, {0, part.h});						// top
		add_side(out, &part, pixel, -y, x, z, {part.w, part.h});				// bottom
	}
	return out;
}

std::vector<t_entity_vertex>	entity_model(int model)
{
	switch (model)
	{
	case MODEL_WALKER:	return build(g_walker, WALKER_PIXEL);
	case MODEL_BOMB:	return build(g_bomb, 1.0f / 16);
	case MODEL_BULLET:	return build(g_bullet, 1.0f / 16);
	}
	return {};
}

std::vector<t_entity_vertex>	player_model()
{
	return build(g_player, PLAYER_PIXEL);
}

std::vector<t_entity_vertex>	gun_model(int gun)
{
	return build(g_gun_parts[gun], PLAYER_PIXEL);
}
