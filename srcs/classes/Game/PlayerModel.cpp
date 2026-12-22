#include <classes/Game/PlayerModel.hpp>
#include <classes/Game/Skeleton.hpp>

/* Long coat, hood, mask with goggles, bag. Drawn standing, the arms down */
static const std::vector<t_part>	g_player = {
	/*	corner					size				material				round	bottom	bone */
	{-2.6f, 24.8f, -2.7f,		5.2f, 6.6f, 5.8f,	MATERIAL_BLACK,			0.80f,	0.85f,	BONE_HEAD},		// mask
	{-3.2f, 24.6f, -3.7f,		6.4f, 7.6f, 6.0f,	MATERIAL_COAT,			0.90f,	0.95f,	BONE_HEAD},		// hood
	{-3.0f, 29.9f, 0.2f,		6.0f, 1.8f, 2.2f,	MATERIAL_COAT,			0.90f,	1,		BONE_HEAD},		// its edge
	{-1.4f, 25.0f, 2.4f,		2.8f, 2.3f, 1.8f,	MATERIAL_DARK_METAL,	0.60f,	0.80f,	BONE_HEAD},		// filter
	{1.0f, 25.2f, 1.8f,			1.8f, 1.8f, 1.6f,	MATERIAL_DARK_METAL,	0.80f,	1,		BONE_HEAD},
	{-2.4f, 27.6f, 2.3f,		2.1f, 1.7f, 1.0f,	MATERIAL_GLASS,			0.40f,	1,		BONE_HEAD},		// goggles
	{0.3f, 27.6f, 2.3f,			2.1f, 1.7f, 1.0f,	MATERIAL_GLASS,			0.40f,	1,		BONE_HEAD},

	{-3.1f, 22.4f, -2.7f,		6.2f, 2.8f, 5.4f,	MATERIAL_TROUSERS,		0.80f,	1.10f,	BONE_CHEST},	// scarf
	{-4.5f, 12.6f, -2.4f,		9.0f, 10.8f, 4.8f,	MATERIAL_COAT,			0.75f,	0.80f,	BONE_CHEST},	// chest
	{-3.4f, 15.0f, 1.6f,		3.0f, 3.2f, 1.6f,	MATERIAL_LEATHER,		0.35f,	1,		BONE_CHEST},	// pockets
	{0.4f, 15.0f, 1.6f,			3.0f, 3.2f, 1.6f,	MATERIAL_LEATHER,		0.35f,	1,		BONE_CHEST},
	{-3.5f, 17.4f, -2.7f,		1.3f, 5.6f, 5.5f,	MATERIAL_LEATHER,		0.30f,	1,		BONE_CHEST},	// straps
	{2.2f, 17.4f, -2.7f,		1.3f, 5.6f, 5.5f,	MATERIAL_LEATHER,		0.30f,	1,		BONE_CHEST},
	{-3.2f, 13.6f, -6.0f,		6.4f, 7.6f, 3.8f,	MATERIAL_LEATHER,		0.50f,	1.05f,	BONE_CHEST},	// bag
	{-3.9f, 21.0f, -5.7f,		7.8f, 2.8f, 2.8f,	MATERIAL_TROUSERS,		0.90f,	1,		BONE_CHEST},	// blanket

	{-3.9f, 11.6f, -2.5f,		7.8f, 1.7f, 5.0f,	MATERIAL_LEATHER,		0.30f,	1,		BONE_HIPS},		// belt
	{-0.8f, 11.7f, 2.3f,		1.6f, 1.5f, 0.5f,	MATERIAL_BRASS,			0,		1,		BONE_HIPS},
	{3.2f, 9.8f, -1.2f,			1.5f, 2.8f, 2.6f,	MATERIAL_LEATHER,		0.40f,	1,		BONE_HIPS},		// magazines
	{-3.7f, 9.0f, -2.4f,		7.4f, 3.4f, 4.8f,	MATERIAL_COAT,			0.50f,	1.14f,	BONE_HIPS},		// bottom of the coat

	{-7.9f, 16.0f, -1.8f,		3.7f, 7.2f, 3.6f,	MATERIAL_COAT,			0.95f,	0.85f,	BONE_RIGHT_ARM},
	{-8.1f, 20.2f, -2.0f,		3.6f, 3.4f, 4.0f,	MATERIAL_LEATHER,		0.90f,	1.05f,	BONE_RIGHT_ARM},	// shoulder
	{-7.5f, 11.4f, -1.5f,		3.0f, 6.4f, 3.0f,	MATERIAL_COAT,			0.95f,	0.82f,	BONE_RIGHT_FOREARM},
	{-7.4f, 11.8f, -1.4f,		2.8f, 1.5f, 2.8f,	MATERIAL_LEATHER,		0.40f,	0.95f,	BONE_RIGHT_FOREARM},	// glove
	{-7.2f, 9.5f, -1.3f,		2.4f, 2.8f, 2.6f,	MATERIAL_LEATHER,		0.80f,	0.90f,	BONE_RIGHT_FOREARM},
	{4.2f, 16.0f, -1.8f,		3.7f, 7.2f, 3.6f,	MATERIAL_COAT,			0.95f,	0.85f,	BONE_LEFT_ARM},
	{4.5f, 20.2f, -2.0f,		3.6f, 3.4f, 4.0f,	MATERIAL_LEATHER,		0.90f,	1.05f,	BONE_LEFT_ARM},
	{4.5f, 11.4f, -1.5f,		3.0f, 6.4f, 3.0f,	MATERIAL_COAT,			0.95f,	0.82f,	BONE_LEFT_FOREARM},
	{4.6f, 11.8f, -1.4f,		2.8f, 1.5f, 2.8f,	MATERIAL_LEATHER,		0.40f,	0.95f,	BONE_LEFT_FOREARM},
	{4.8f, 9.5f, -1.3f,			2.4f, 2.8f, 2.6f,	MATERIAL_LEATHER,		0.80f,	0.90f,	BONE_LEFT_FOREARM},

	{-3.9f, 5.8f, -1.9f,		3.7f, 7.4f, 3.8f,	MATERIAL_TROUSERS,		0.95f,	0.85f,	BONE_RIGHT_LEG},
	{-3.7f, 1.0f, -1.7f,		3.4f, 6.4f, 3.4f,	MATERIAL_LEATHER,		0.85f,	0.88f,	BONE_RIGHT_SHIN},	// boot
	{-3.2f, 5.4f, 0.9f,			2.4f, 2.4f, 1.2f,	MATERIAL_DARK_METAL,	0.60f,	0.90f,	BONE_RIGHT_SHIN},	// knee
	{-3.7f, 0.0f, -1.9f,		3.4f, 2.4f, 5.6f,	MATERIAL_LEATHER,		0.65f,	1.05f,	BONE_RIGHT_FOOT},
	{0.2f, 5.8f, -1.9f,			3.7f, 7.4f, 3.8f,	MATERIAL_TROUSERS,		0.95f,	0.85f,	BONE_LEFT_LEG},
	{0.3f, 1.0f, -1.7f,			3.4f, 6.4f, 3.4f,	MATERIAL_LEATHER,		0.85f,	0.88f,	BONE_LEFT_SHIN},
	{0.8f, 5.4f, 0.9f,			2.4f, 2.4f, 1.2f,	MATERIAL_DARK_METAL,	0.60f,	0.90f,	BONE_LEFT_SHIN},
	{0.3f, 0.0f, -1.9f,			3.4f, 2.4f, 5.6f,	MATERIAL_LEATHER,		0.65f,	1.05f,	BONE_LEFT_FOOT},
};

std::vector<t_entity_vertex>	player_model()
{
	return parts_mesh(g_player, 1);
}
