#include <classes/Game/EntityModels.hpp>

#define WALKER_PIXEL	(0.75f / 16)	// size of a pixel in blocks
#define OBJECT_PIXEL	(1.0f / 16)

/* how a part moves with the walk: the end of the lines below (bone, swing, joint) */
#define STILL			0, 0, 0
#define RIGHT_ARM		0, -1, 22
#define LEFT_ARM		0, 1, 22
#define RIGHT_LEG		0, 1, 12
#define LEFT_LEG		0, -1, 12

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
	{-7.0f, 17.6f, -1.5f,		3.0f, 5.4f, 3.0f,	MATERIAL_RAGS,			0.80f,	0.95f,	RIGHT_ARM},	// right arm
	{-6.6f, 8.6f, -1.1f,		2.2f, 10.0f, 2.2f,	MATERIAL_SKIN,			0.80f,	0.75f,	RIGHT_ARM},
	{-6.6f, 6.2f, -1.2f,		2.1f, 3.0f, 2.6f,	MATERIAL_SKIN,			0,		0.55f,	RIGHT_ARM},
	{4.0f, 17.6f, -1.5f,		3.0f, 5.4f, 3.0f,	MATERIAL_RAGS,			0.80f,	0.95f,	LEFT_ARM},	// left arm
	{4.4f, 8.6f, -1.1f,			2.2f, 10.0f, 2.2f,	MATERIAL_SKIN,			0.80f,	0.75f,	LEFT_ARM},
	{4.5f, 6.2f, -1.2f,			2.1f, 3.0f, 2.6f,	MATERIAL_SKIN,			0,		0.55f,	LEFT_ARM},
	{-3.3f, 5.0f, -1.5f,		2.9f, 7.6f, 3.1f,	MATERIAL_TROUSERS,		0.80f,	0.80f,	RIGHT_LEG},
	{-3.0f, 0.6f, -1.1f,		2.2f, 5.4f, 2.4f,	MATERIAL_SKIN,			0.70f,	0.80f,	RIGHT_LEG},
	{-3.2f, 0.0f, -1.3f,		2.5f, 1.4f, 4.4f,	MATERIAL_SKIN,			0,		1.05f,	RIGHT_LEG},
	{0.4f, 5.0f, -1.5f,			2.9f, 7.6f, 3.1f,	MATERIAL_TROUSERS,		0.80f,	0.80f,	LEFT_LEG},
	{0.8f, 0.6f, -1.1f,			2.2f, 5.4f, 2.4f,	MATERIAL_SKIN,			0.70f,	0.80f,	LEFT_LEG},
	{0.7f, 0.0f, -1.3f,			2.5f, 1.4f, 4.4f,	MATERIAL_SKIN,			0,		1.05f,	LEFT_LEG},
};

/* A satchel full of explosives, with its straps, its detonator and its fuse */
static const std::vector<t_part>	g_bomb = {
	{-5.0f, 0.0f, -2.6f,		10.0f, 6.2f, 5.2f,	MATERIAL_LEATHER,		0.40f,	1.08f,	STILL},		// bag
	{-5.2f, 5.4f, -2.8f,		10.4f, 1.3f, 6.0f,	MATERIAL_LEATHER,		0.60f,	1,		STILL},		// flap
	{-5.2f, 2.4f, 2.4f,			10.4f, 4.0f, 0.9f,	MATERIAL_LEATHER,		0.50f,	1,		STILL},
	{-3.7f, 1.0f, 2.8f,			1.3f, 5.6f, 0.8f,	MATERIAL_TROUSERS,		0.20f,	1,		STILL},		// straps
	{2.4f, 1.0f, 2.8f,			1.3f, 5.6f, 0.8f,	MATERIAL_TROUSERS,		0.20f,	1,		STILL},
	{-3.9f, 1.7f, 3.2f,			1.7f, 1.4f, 0.7f,	MATERIAL_BRASS,			0.20f,	1,		STILL},		// buckles
	{2.2f, 1.7f, 3.2f,			1.7f, 1.4f, 0.7f,	MATERIAL_BRASS,			0.20f,	1,		STILL},
	{-4.2f, 5.0f, -2.4f,		1.7f, 3.4f, 1.7f,	MATERIAL_WOOD,			0.90f,	1,		STILL},		// explosives
	{-2.4f, 5.0f, -2.5f,		1.7f, 3.8f, 1.7f,	MATERIAL_WOOD,			0.90f,	1,		STILL},
	{-0.6f, 5.0f, -2.4f,		1.7f, 3.3f, 1.7f,	MATERIAL_WOOD,			0.90f,	1,		STILL},
	{1.6f, 6.2f, -1.6f,			2.8f, 1.5f, 2.2f,	MATERIAL_DARK_METAL,	0.20f,	1,		STILL},		// detonator
	{2.2f, 7.5f, -0.9f,			0.8f, 0.6f, 0.8f,	MATERIAL_GLASS,			0.50f,	1,		STILL},
	{-1.8f, 8.4f, -1.9f,		0.4f, 2.2f, 0.4f,	MATERIAL_BLACK,			0,		1,		STILL},		// fuse
	{-6.4f, 0.0f, -4.8f,		1.3f, 0.6f, 5.4f,	MATERIAL_TROUSERS,		0.30f,	1,		STILL},		// shoulder strap
	{5.1f, 0.0f, -4.8f,			1.3f, 0.6f, 5.4f,	MATERIAL_TROUSERS,		0.30f,	1,		STILL},
	{-6.4f, 0.0f, -5.6f,		12.8f, 0.6f, 1.3f,	MATERIAL_TROUSERS,		0.30f,	1,		STILL},
};

/* A line of light around 0: the ECS says how high it is */
static const std::vector<t_part>	g_bullet = {
	{-0.2f, -0.2f, -4.0f,		0.4f, 0.4f, 16.0f,	MATERIAL_BRASS,			0,		1,		STILL},
};

std::vector<t_entity_vertex>	entity_model(int model)
{
	switch (model)
	{
	case MODEL_WALKER:	return parts_mesh(g_walker, WALKER_PIXEL);
	case MODEL_BOMB:	return parts_mesh(g_bomb, OBJECT_PIXEL);
	case MODEL_BULLET:	return parts_mesh(g_bullet, OBJECT_PIXEL);
	}
	return {};
}
