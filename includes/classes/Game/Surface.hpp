#ifndef SURFACE_HPP
#define SURFACE_HPP

#include <cstdint>
#include <vector>

/*
The textures of the game, made by the program when it starts: there is no image file.
No OpenGL here, LookRenderer.cpp sends them to the GPU.

- surface_make: a ground or a stone, as two square images that can be repeated without a visible edge.
	color:  what it looks like
	detail: r and g: its slope (128: flat), b: its height. The shader makes the relief with it.
  They do repeat: shaders/block.glsl hides it, by turning and moving them at random.

- surface_atlas: all the materials of the characters and of the guns, side by side in one image.
*/
enum e_surface
{
	SURFACE_DIRT,			// the same numbers in shaders/block.glsl
	SURFACE_STONE,
	SURFACE_COUNT
};

/* A square of the atlas, see EntityModels.cpp */
enum e_material
{
	MATERIAL_COAT,
	MATERIAL_LEATHER,
	MATERIAL_TROUSERS,
	MATERIAL_SKIN,			// of a dead one
	MATERIAL_DARK_METAL,
	MATERIAL_STEEL,
	MATERIAL_WOOD,
	MATERIAL_BLACK,
	MATERIAL_RAGS,
	MATERIAL_BRASS,
	MATERIAL_BONE,
	MATERIAL_GLASS,
	MATERIAL_COUNT
};

#define SURFACE_SIZE		512		// pixels
#define ATLAS_SIDE			4		// materials on each side of the atlas
#define ATLAS_MATERIAL		256		// pixels on the side of a material
#define ATLAS_SIZE			(ATLAS_SIDE * ATLAS_MATERIAL)

typedef struct s_surface
{
	std::vector<uint8_t>	color;		// rgb
	std::vector<uint8_t>	detail;		// rgb
}	t_surface;

t_surface				surface_make(int type);
std::vector<uint8_t>	surface_atlas();		// rgb, ATLAS_SIZE x ATLAS_SIZE

#endif
