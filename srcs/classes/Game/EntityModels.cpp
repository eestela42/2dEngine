#include <classes/Game/EntityModels.hpp>
#include <classes/ECS/ECS.hpp>

#define OBJECT_PIXEL	(1.0f / 16)

/*
The end of the lines below: the bone once it is dead, then how it moves with the walk while it is alive
(1 or -1, and the height it turns around). See Parts.hpp.
*/
#define STILL			0, 0, 0
#define CHEST			WALKER_CHEST, 0, 0
#define HEAD			WALKER_HEAD, 0, 0
#define RIGHT_ARM		WALKER_RIGHT_ARM, -1, 22
#define RIGHT_FOREARM	WALKER_RIGHT_FOREARM, -1, 22
#define LEFT_ARM		WALKER_LEFT_ARM, 1, 22
#define LEFT_FOREARM	WALKER_LEFT_FOREARM, 1, 22
#define RIGHT_LEG		WALKER_RIGHT_LEG, 1, 12
#define RIGHT_SHIN		WALKER_RIGHT_SHIN, 1, 12
#define LEFT_LEG		WALKER_LEFT_LEG, -1, 12
#define LEFT_SHIN		WALKER_LEFT_SHIN, -1, 12

/* A dead man in rags: thin, with long arms */
static const std::vector<t_part>	g_walker = {
	/*	corner					size				material				round	bottom	moves */
	{-2.4f, 24.6f, -2.3f,		4.8f, 6.8f, 5.4f,	MATERIAL_SKIN,			0.95f,	0.80f,	HEAD},		// head
	{-1.7f, 23.8f, 0.2f,		3.4f, 2.0f, 3.0f,	MATERIAL_SKIN,			0.60f,	0.80f,	HEAD},		// jaw
	{-1.7f, 27.9f, 2.0f,		1.3f, 1.1f, 0.8f,	MATERIAL_BLACK,			0,		1,		HEAD},		// eyes
	{0.4f, 27.9f, 2.0f,			1.3f, 1.1f, 0.8f,	MATERIAL_BLACK,			0,		1,		HEAD},
	{-1.3f, 22.4f, -1.3f,		2.6f, 3.0f, 2.6f,	MATERIAL_SKIN,			0,		1,		CHEST},		// neck
	{-3.8f, 14.0f, -2.0f,		7.6f, 9.4f, 4.2f,	MATERIAL_RAGS,			0.80f,	0.70f,	CHEST},		// chest
	{-3.0f, 11.0f, -1.7f,		6.0f, 4.6f, 3.4f,	MATERIAL_TROUSERS,		0.70f,	1.05f,	CHEST},		// hips
	{-7.0f, 17.6f, -1.5f,		3.0f, 5.4f, 3.0f,	MATERIAL_RAGS,			0.80f,	0.95f,	RIGHT_ARM},	// right arm
	{-6.6f, 14.0f, -1.1f,		2.2f, 5.4f, 2.2f,	MATERIAL_SKIN,			0.80f,	0.90f,	RIGHT_ARM},
	{-6.6f, 8.6f, -1.1f,		2.2f, 7.4f, 2.2f,	MATERIAL_SKIN,			0.80f,	0.80f,	RIGHT_FOREARM},
	{-6.6f, 6.2f, -1.2f,		2.1f, 3.0f, 2.6f,	MATERIAL_SKIN,			0,		0.55f,	RIGHT_FOREARM},
	{4.0f, 17.6f, -1.5f,		3.0f, 5.4f, 3.0f,	MATERIAL_RAGS,			0.80f,	0.95f,	LEFT_ARM},	// left arm
	{4.4f, 14.0f, -1.1f,		2.2f, 5.4f, 2.2f,	MATERIAL_SKIN,			0.80f,	0.90f,	LEFT_ARM},
	{4.4f, 8.6f, -1.1f,		2.2f, 7.4f, 2.2f,	MATERIAL_SKIN,			0.80f,	0.80f,	LEFT_FOREARM},
	{4.5f, 6.2f, -1.2f,			2.1f, 3.0f, 2.6f,	MATERIAL_SKIN,			0,		0.55f,	LEFT_FOREARM},
	{-3.3f, 5.0f, -1.5f,		2.9f, 7.6f, 3.1f,	MATERIAL_TROUSERS,		0.80f,	0.80f,	RIGHT_LEG},
	{-3.0f, 0.6f, -1.1f,		2.2f, 5.4f, 2.4f,	MATERIAL_SKIN,			0.70f,	0.80f,	RIGHT_SHIN},
	{-3.2f, 0.0f, -1.3f,		2.5f, 1.4f, 4.4f,	MATERIAL_SKIN,			0,		1.05f,	RIGHT_SHIN},
	{0.4f, 5.0f, -1.5f,			2.9f, 7.6f, 3.1f,	MATERIAL_TROUSERS,		0.80f,	0.80f,	LEFT_LEG},
	{0.8f, 0.6f, -1.1f,			2.2f, 5.4f, 2.4f,	MATERIAL_SKIN,			0.70f,	0.80f,	LEFT_SHIN},
	{0.7f, 0.0f, -1.3f,			2.5f, 1.4f, 4.4f,	MATERIAL_SKIN,			0,		1.05f,	LEFT_SHIN},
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

/* A ball of acid, with its tail */
static const std::vector<t_part>	g_spit = {
	{-1.0f, -1.0f, -1.2f,		2.0f, 2.0f, 2.4f,	MATERIAL_GLASS,			0.95f,	0.9f,	STILL},
	{-0.5f, -0.4f, -3.2f,		1.0f, 1.0f, 2.2f,	MATERIAL_GLASS,			0.90f,	0.9f,	STILL},
};

static const std::vector<t_part>	*entity_parts(int model)
{
	switch (model)
	{
	case MODEL_WALKER:	return &g_walker;
	case MODEL_BODY:	return &g_walker;
	case MODEL_BOMB:	return &g_bomb;
	case MODEL_SPIT:	return &g_spit;
	}
	return &g_bullet;
}

static float	entity_pixel(int model)
{
	return model == MODEL_WALKER || model == MODEL_BODY ? WALKER_PIXEL : OBJECT_PIXEL;
}

std::vector<t_entity_vertex>	entity_model(int model)
{
	return parts_mesh(*entity_parts(model), entity_pixel(model));
}

std::vector<t_entity_vertex>	entity_model_simple(int model)
{
	return parts_mesh_simple(*entity_parts(model), entity_pixel(model));
}
