#include <classes/Game/GunList.hpp>
#include <classes/Game/Skeleton.hpp>

const t_gun	g_guns[GUN_COUNT] = {
{	/* GUN_PISTOL: far from the body, the right arm nearly straight and the left one bent under it */
	/*			magazine	reload	delay	automatic	bullets	spread	damage	speed	range	pierce */
	{"Pistol",	15,			0.9f,	0.12f,	false,		1,		0.02f,	34,		60,		35,		{1, 2, 75}},
	{
		/* right hand */	{0, -0.3f, 0},
		/* left hand */		{0.9f, -1.1f, 0.5f},
		/* muzzle */		{0, 2.0f, 5.9f},
		/* hold */			{-2.2f, 21.6f, 7.0f},
		/* twist */			0.45f,
		{
			{-0.65f, 1.3f, -1.4f,	1.3f, 1.5f, 7.2f,	MATERIAL_STEEL,			0.20f,	1},		// slide
			{-0.55f, 0.6f, -1.0f,	1.1f, 0.9f, 6.0f,	MATERIAL_DARK_METAL,	0,		1},
			{-0.60f, -2.2f, -0.9f,	1.2f, 3.4f, 1.8f,	MATERIAL_BLACK,			0.30f,	1.05f},	// grip
			{-0.25f, -0.4f, 1.0f,	0.5f, 1.2f, 1.6f,	MATERIAL_DARK_METAL,	0,		1},		// trigger
			{-0.15f, 2.7f, 5.0f,	0.3f, 0.4f, 0.5f,	MATERIAL_BLACK,			0,		1},		// sight
		},
	},
},
{	/* GUN_RIFLE */
	/*			magazine	reload	delay	automatic	bullets	spread	damage	speed	range	pierce */
	{"Rifle",	45,			1.5f,	0.05f,	true,		1,		0.05f,	20,		80,		45,		{4, 6, 75}},
	{
		/* right hand */	{0, -0.5f, 0},
		/* left hand */		{0, 0.3f, 6.2f},
		/* muzzle */		{0, 1.5f, 14.8f},
		/* hold */			{-3.4f, 21.4f, 4.0f},
		/* twist */			0.75f,
		{
			{-0.90f, 0.4f, -2.4f,	1.8f, 2.6f, 8.0f,	MATERIAL_DARK_METAL,	0.20f,	1},		// body
			{-0.60f, -2.4f, -0.9f,	1.2f, 3.2f, 1.7f,	MATERIAL_BLACK,			0.30f,	1},		// grip
			{-0.55f, -3.4f, 2.4f,	1.1f, 4.2f, 1.9f,	MATERIAL_STEEL,			0.10f,	1},		// magazine
			{-0.80f, 0.6f, 5.4f,	1.6f, 1.9f, 5.0f,	MATERIAL_BLACK,			0.40f,	1},		// front
			{-0.40f, 1.1f, 10.2f,	0.8f, 0.8f, 3.8f,	MATERIAL_STEEL,			0,		1},		// barrel
			{-0.55f, 0.95f, 13.5f,	1.1f, 1.1f, 1.3f,	MATERIAL_DARK_METAL,	0,		1},
			{-0.70f, -0.2f, -5.4f,	1.4f, 2.8f, 3.2f,	MATERIAL_BLACK,			0.30f,	1},		// stock
			{-0.45f, 2.9f, -0.6f,	0.9f, 1.2f, 3.0f,	MATERIAL_DARK_METAL,	0.20f,	1},		// sight
		},
	},
},
{	/* GUN_SHOTGUN */
	/*			magazine	reload	delay	automatic	bullets	spread	damage	speed	range	pierce */
	{"Shotgun",	8,			1.8f,	0.35f,	false,		8,		0.26f,	16,		60,		16,		{3, 7, 75}},
	{
		/* right hand */	{0, -0.4f, 0},
		/* left hand */		{0, 0, 6.0f},
		/* muzzle */		{0, 1.5f, 13.6f},
		/* hold */			{-3.4f, 21.2f, 4.0f},
		/* twist */			0.75f,
		{
			{-1.10f, 0.95f, 1.6f,	1.1f, 1.1f, 12.0f,	MATERIAL_STEEL,			0.40f,	1},		// two barrels
			{0.00f, 0.95f, 1.6f,	1.1f, 1.1f, 12.0f,	MATERIAL_STEEL,			0.40f,	1},
			{-1.10f, -0.2f, 3.8f,	2.2f, 1.6f, 4.6f,	MATERIAL_WOOD,			0.50f,	1},		// pump
			{-1.00f, 0.0f, -2.2f,	2.0f, 2.5f, 5.0f,	MATERIAL_DARK_METAL,	0.20f,	1},		// body
			{-0.65f, -2.2f, -1.0f,	1.3f, 2.8f, 1.8f,	MATERIAL_WOOD,			0.50f,	1},		// grip
			{-0.80f, -1.2f, -5.4f,	1.6f, 3.0f, 3.6f,	MATERIAL_WOOD,			0.40f,	1},		// stock
		},
	},
},
{	/* GUN_SNIPER */
	/*			magazine	reload	delay	automatic	bullets	spread	damage	speed	range	pierce */
	{"Sniper",	6,			2.0f,	0.5f,	false,		1,		0,		150,	150,	100,	{13, 17, 75}},
	{
		/* right hand */	{0, -0.5f, 0},
		/* left hand */		{0, -0.1f, 6.2f},
		/* muzzle */		{0, 1.4f, 18.9f},
		/* hold */			{-3.4f, 21.6f, 4.0f},
		/* twist */			0.75f,
		{
			{-0.90f, -0.1f, -2.4f,	1.8f, 2.0f, 10.0f,	MATERIAL_WOOD,			0.40f,	1},		// body
			{-0.60f, -2.4f, -0.9f,	1.2f, 2.8f, 1.7f,	MATERIAL_WOOD,			0.40f,	1},		// grip
			{-0.40f, 1.0f, 6.4f,	0.8f, 0.8f, 11.0f,	MATERIAL_STEEL,			0,		1},		// barrel
			{-0.70f, 0.7f, 17.0f,	1.4f, 1.4f, 1.9f,	MATERIAL_DARK_METAL,	0.30f,	1},
			{-0.90f, 2.6f, -1.0f,	1.8f, 1.8f, 6.4f,	MATERIAL_BLACK,			0.80f,	1},		// scope
			{-0.35f, 1.7f, 0.4f,	0.7f, 1.4f, 0.8f,	MATERIAL_DARK_METAL,	0,		1},
			{-0.35f, 1.7f, 3.2f,	0.7f, 1.4f, 0.8f,	MATERIAL_DARK_METAL,	0,		1},
			{-0.60f, 2.9f, 5.2f,	1.2f, 1.2f, 0.4f,	MATERIAL_GLASS,			0,		1},
			{-2.00f, 0.9f, -0.6f,	1.3f, 0.5f, 0.5f,	MATERIAL_STEEL,			0,		1},		// bolt
			{-0.75f, -1.0f, -5.4f,	1.5f, 2.9f, 3.4f,	MATERIAL_WOOD,			0.40f,	1},		// stock
		},
	},
},
};

std::vector<t_entity_vertex>	gun_model(int gun)
{
	std::vector<t_part> parts = g_guns[gun].shape.parts;

	for (t_part &part : parts)
		part.bone = BONE_GUN;
	return parts_mesh(parts, 1);
}

glm::vec3	gun_muzzle(int gun, glm::vec2 direction)
{
	const t_gun_shape	*shape = &g_guns[gun].shape;
	const glm::vec3		at = (shape->hold + shape->muzzle - shape->right_hand) * PLAYER_PIXEL;

	/* +z becomes the direction, +x is on its left */
	return glm::vec3(direction.x * at.z + direction.y * at.x, at.y, direction.y * at.z - direction.x * at.x);
}
