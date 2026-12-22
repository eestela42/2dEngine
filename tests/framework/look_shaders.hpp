#ifndef LOOK_SHADERS_HPP
#define LOOK_SHADERS_HPP

/*
shaders/look.glsl, sun.glsl, block.glsl and post/grade.glsl, compiled in C++ with glm in place of OpenGL:
the tests run the real shaders, without a graphics card.
*/
#include <classes/Game/Look.hpp>
#include <classes/Game/Sun.hpp>
#include <classes/Game/Surface.hpp>
#include <glm/glm.hpp>
#include <algorithm>
#include <cmath>
#include <functional>

namespace look_glsl
{
	using namespace glm;

	/* the images of Surface.cpp, smaller and smaller, as the GPU keeps them */
	struct sampler2DArray
	{
		std::vector<std::vector<vec3>> levels[2 * SURFACE_COUNT];

		void load()
		{
			for (int i = 0; i < SURFACE_COUNT; i++)
			{
				const t_surface surface = surface_make(i);
				for (int k = 0; k < 2; k++)
				{
					const std::vector<uint8_t>	&bytes = k ? surface.detail : surface.color;
					std::vector<std::vector<vec3>>	&out = levels[2 * i + k];
					out.assign(1, {});
					for (size_t b = 0; b < bytes.size(); b += 3)
						out[0].push_back(vec3(bytes[b], bytes[b + 1], bytes[b + 2]) / 255.0f);
					for (int size = SURFACE_SIZE / 2; size > 0; size /= 2)
					{
						const std::vector<vec3>	&big = out.back();
						std::vector<vec3>		half(size * size);
						for (int y = 0; y < size; y++)
							for (int x = 0; x < size; x++)
								half[y * size + x] = (big[4 * y * size + 2 * x] + big[4 * y * size + 2 * x + 1]
									+ big[(4 * y + 2) * size + 2 * x] + big[(4 * y + 2) * size + 2 * x + 1]) * 0.25f;
						out.push_back(half);
					}
				}
			}
		}
	};

	static vec4	textureGrad(const sampler2DArray &image, vec3 at, vec2 dx, vec2 dy)
	{
		const auto	&levels = image.levels[(int)(at.z + 0.5f)];
		const float	pixels = std::max(length(dx), length(dy)) * SURFACE_SIZE;
		const int	level = clamp((int)std::lround(std::log2(std::max(pixels, 1.0f))), 0, (int)levels.size() - 1);
		const int	size = SURFACE_SIZE >> level;
		const vec2	p = fract(vec2(at)) * (float)size - 0.5f + (float)size;
		const ivec2	c(p);
		const vec2	k = p - vec2(c);
		const auto	texel = [&](int x, int y) { return levels[level][(c.y + y) % size * size + (c.x + x) % size]; };
		return vec4(mix(mix(texel(0, 0), texel(1, 0), k.x), mix(texel(0, 1), texel(1, 1), k.x), k.y), 1);
	}

	/* no map here: the test says itself what the sun reaches */
	struct sampler2DArrayShadow {};
	static std::function<float()>	sun_reaches = [] { return 1.0f; };
	static ivec3	textureSize(const sampler2DArrayShadow &, int) { return ivec3(4096); }
	static float	texture(const sampler2DArrayShadow &, vec4) { return sun_reaches(); }

	#define uniform static
	#pragma push_macro("SUN_MAPS")
	#undef SUN_MAPS
	#include "../../shaders/look.glsl"
	#include "../../shaders/sun.glsl"
	#include "../../shaders/block.glsl"
	#include "../../shaders/post/grade.glsl"
	#pragma pop_macro("SUN_MAPS")
	#undef uniform

	/* like sun_send and LookRenderer */
	static void	send(const t_sun &sun, const t_look &look, vec3 camera, vec3 player)
	{
		sunLight = vec4(sun_direction(&sun), sun.strength);
		sunColor = vec4(sun.color, 0);
		skyColor = vec4(sun.sky_color, 0);
		ambientLight = sun.ambient;
		shadowsOn = true;
		shadowLimit = vec4(camera, 0);
		for (int i = 0; i < SUN_MAPS; i++)
			shadowMatrix[i] = mat4(vec4(0), vec4(0), vec4(0), vec4(0, 0, 0, 1));		// always in the middle of the map
		fog = vec4(to_linear(look.fog_color), look.fog_density);
		lookCamera = vec4(camera, 0);
		lookPlayer = vec4(player, 0);
		groundLook = vec4(to_linear(look.ground_color), look.wetness);
		stoneLook = vec4(to_linear(look.stone_color), look.bricks);
		relief = look.relief;
		lookImage = vec4(look.exposure, look.contrast, look.saturation, look.vignette);
		lookGrain = look.grain;
		if (surfaces.levels[0].empty())
			surfaces.load();
	}
}

#endif
