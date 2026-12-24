#ifndef LOOK_HPP
#define LOOK_HPP

#include <glm/glm.hpp>

/*
The style of the image: what is not the light of the sun (Sun.hpp).
All of it can be set in params.conf (look.xxx) and in the Look menu.
Used by shaders/look.glsl (fog), shaders/block.glsl (ground and blocks) and shaders/post (the whole image).
*/
typedef struct s_look
{
	/* what is far from the player vanishes in it */
	glm::vec3	fog_color = glm::vec3(0.17f, 0.18f, 0.19f);
	float		fog_density = 0.022f;	// 0.022: half hidden at 38 blocks. 0: no fog
	float		sky = 0.35f;			// how bright the sky is, 0: only fog

	/* the image, at the end */
	float		exposure = 1.0f;
	float		contrast = 1.06f;		// 1: unchanged
	float		saturation = 0.72f;		// 0: black and white, 1: unchanged
	float		vignette = 0.45f;		// darker corners
	float		grain = 0.025f;			// noise of a film

	/* ground and blocks */
	glm::vec3	ground_color = glm::vec3(1.0f);		// multiplies the texture
	glm::vec3	stone_color = glm::vec3(1.0f);
	float		wetness = 0.45f;		// part of the ground that is damp: darker, and it shines
	float		bricks = 0.6f;			// part of the blocks made of bricks, the others are one stone
	float		relief = 1.0f;			// 0: flat
}	t_look;

#endif
