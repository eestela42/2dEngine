#include <classes/Game/Surface.hpp>

#include <glm/glm.hpp>
#include <algorithm>
#include <cmath>

/* ---------------------------------------------------------------- noise */

/* always the same number, 0..1, for the same input */
static float	hash(int x, int y, int salt)
{
	uint32_t h = (uint32_t)x * 0x85EBCA77u ^ (uint32_t)y * 0xC2B2AE3Du ^ (uint32_t)salt * 0x9E3779B1u;

	h ^= h >> 15;
	h *= 0x7FEB352Du;
	h ^= h >> 13;
	h *= 0x846CA68Bu;
	h ^= h >> 16;
	return (h >> 8) / (float)(1 << 24);
}

static int	wrap(int value, int period)
{
	return ((value % period) + period) % period;
}

/* 0..1, smooth. at: 0..1 is the whole image, with period random values on each side */
static float	noise(glm::vec2 at, int period, int salt)
{
	const glm::vec2	p = at * (float)period;
	const glm::vec2	cell = glm::floor(p);
	const glm::vec2	part = p - cell;
	const glm::vec2	mix = part * part * part * (part * (part * 6.0f - 15.0f) + 10.0f);
	const int		x0 = wrap((int)cell.x, period), x1 = wrap((int)cell.x + 1, period);
	const int		y0 = wrap((int)cell.y, period), y1 = wrap((int)cell.y + 1, period);

	return glm::mix(glm::mix(hash(x0, y0, salt), hash(x1, y0, salt), mix.x),
		glm::mix(hash(x0, y1, salt), hash(x1, y1, salt), mix.x), mix.y);
}

/* noises on top of each other, each one twice smaller and weaker: 0..1, around 0.5 */
static float	layers(glm::vec2 at, int period, int count, int salt)
{
	float sum = 0, weight = 0.5f, total = 0;

	for (int i = 0; i < count; i++)
	{
		sum += noise(at, period << i, salt + i) * weight;
		total += weight;
		weight *= 0.5f;
	}
	return sum / total;
}

/* The closest of the points thrown at random, one per cell */
typedef struct s_near
{
	float	distance;		// 0..1 and more, in cells
	float	random;			// always the same for this point
}	t_near;

static t_near	nearest(glm::vec2 at, int period, int salt)
{
	const glm::vec2	p = at * (float)period;
	const int		cell_x = (int)std::floor(p.x), cell_y = (int)std::floor(p.y);
	t_near			near = {10, 0};

	for (int x = cell_x - 1; x <= cell_x + 1; x++)
		for (int y = cell_y - 1; y <= cell_y + 1; y++)
		{
			const int		wx = wrap(x, period), wy = wrap(y, period);
			const glm::vec2	point(x + hash(wx, wy, salt), y + hash(wx, wy, salt + 1));
			const float		distance = glm::length(point - p);
			if (distance < near.distance)
				near = {distance, hash(wx, wy, salt + 2)};
		}
	return near;
}

/* ---------------------------------------------------------------- ground and stone */

typedef struct s_texel
{
	glm::vec3	color;
	float		height;		// 0..1
}	t_texel;

/* Dry clods, with stones of three sizes half buried in it */
static t_texel	dirt(glm::vec2 at)
{
	const glm::vec2	bent = at + 0.03f * (glm::vec2(noise(at, 8, 90), noise(at, 8, 91)) - 0.5f);
	const float		clods = layers(bent, 5, 6, 10);
	const float		crumbs = nearest(bent, 40, 20).distance;
	const float		grain = noise(at, 256, 30);
	t_texel			texel;

	texel.height = 0.62f * clods + 0.10f * (1 - crumbs) + 0.05f * grain;
	const float dry = glm::smoothstep(0.32f, 0.68f, layers(at, 4, 5, 40));
	texel.color = glm::mix(glm::vec3(0.270f, 0.230f, 0.192f), glm::vec3(0.305f, 0.264f, 0.222f), dry);
	texel.color *= 0.72f + 0.28f * glm::smoothstep(0.25f, 0.70f, clods) + 0.26f * (grain - 0.5f) + 0.24f * (0.5f - crumbs);

	for (int size = 0; size < 3; size++)
	{
		const int		period = 14 << size;
		const t_near	stone = nearest(bent + 0.004f * noise(at, 64, 50), period, 60 + size * 5);
		const float		radius = 0.14f + 0.24f * stone.random;

		if (hash((int)(stone.random * 65536), size, 7) > 0.09f + 0.05f * size || stone.distance > radius)
			continue;
		const float	dome = std::sqrt(1 - stone.distance * stone.distance / (radius * radius));
		const float	grey = 0.23f + 0.12f * hash((int)(stone.random * 65536), size, 8) + 0.10f * (grain - 0.5f);
		texel.height = std::max(texel.height, 0.36f + dome * (0.42f - 0.09f * size));
		texel.color = glm::mix(texel.color, grey * glm::vec3(1.0f, 0.95f, 0.88f), glm::smoothstep(0.1f, 0.5f, dome));
	}
	return texel;
}

/* Rough grey stone: broken faces, pits, and a few cracks */
static t_texel	stone(glm::vec2 at)
{
	const glm::vec2	bent = at + 0.05f * (glm::vec2(layers(at, 6, 3, 100), layers(at, 6, 3, 105)) - 0.5f);
	const float		faces = layers(bent, 6, 6, 110);
	const float		grain = noise(at, 256, 120);
	const t_near	pit = nearest(bent, 36, 130);
	const float		hole = pit.random > 0.6f ? 1 - glm::smoothstep(0.10f, 0.34f, pit.distance) : 0;
	/* a line where a smooth noise crosses its middle */
	const float		crack = 1 - glm::smoothstep(0.0f, 0.012f, std::abs(layers(bent, 3, 4, 140) - 0.5f));
	const float		broken = crack * glm::smoothstep(0.5f, 0.62f, noise(at, 5, 150));
	t_texel			texel;

	texel.height = 0.25f + 0.60f * faces + 0.05f * grain - 0.22f * hole - 0.25f * broken;
	const float shade = 0.27f + 0.20f * faces + 0.08f * (grain - 0.5f) + 0.12f * (layers(at, 4, 3, 160) - 0.5f);
	texel.color = shade * (1 - 0.35f * hole) * (1 - 0.55f * broken) * glm::vec3(1.0f, 0.995f, 0.97f);
	return texel;
}

static uint8_t	to_byte(float value)
{
	return (uint8_t)(255 * glm::clamp(value, 0.0f, 1.0f) + 0.5f);
}

t_surface	surface_make(int type)
{
	const int				size = SURFACE_SIZE;
	std::vector<t_texel>	texels(size * size);
	t_surface				surface;

	for (int y = 0; y < size; y++)
		for (int x = 0; x < size; x++)
		{
			const glm::vec2 at((x + 0.5f) / size, (y + 0.5f) / size);
			texels[y * size + x] = type == SURFACE_DIRT ? dirt(at) : stone(at);
		}

	surface.color.reserve(size * size * 3);
	surface.detail.reserve(size * size * 3);
	for (int y = 0; y < size; y++)
		for (int x = 0; x < size; x++)
		{
			const t_texel	&texel = texels[y * size + x];
			const float		right = texels[y * size + (x + 1) % size].height;
			const float		left = texels[y * size + (x + size - 1) % size].height;
			const float		up = texels[(y + 1) % size * size + x].height;
			const float		down = texels[(y + size - 1) % size * size + x].height;

			for (int i = 0; i < 3; i++)
				surface.color.push_back(to_byte(texel.color[i]));
			surface.detail.push_back(to_byte(0.5f + (right - left) * 2.5f));
			surface.detail.push_back(to_byte(0.5f + (up - down) * 2.5f));
			surface.detail.push_back(to_byte(texel.height));
		}
	return surface;
}

/* ---------------------------------------------------------------- materials */

/* Threads, large folds, and dirt */
static glm::vec3	cloth(glm::vec2 at, glm::vec3 color, int salt)
{
	const float	threads = 0.5f + 0.25f * (std::sin(at.x * 700) + std::sin(at.y * 700));
	const float	folds = layers(at * glm::vec2(1, 0.5f), 4, 4, salt);
	const float	stains = glm::smoothstep(0.45f, 0.75f, layers(at, 5, 5, salt + 10));

	color *= 0.45f + 0.9f * folds + 0.16f * (threads - 0.5f);
	return glm::mix(color, glm::vec3(0.13f, 0.10f, 0.08f), stains * 0.6f);
}

/* Scratches along the longest side, and rust or dirt */
static glm::vec3	metal(glm::vec2 at, glm::vec3 color, int salt)
{
	const float	scratches = noise(at * glm::vec2(8, 1), 32, salt) * 0.5f + noise(at * glm::vec2(1, 8), 32, salt + 1) * 0.5f;
	const float	dirt = glm::smoothstep(0.55f, 0.8f, layers(at, 6, 5, salt + 2));

	color *= 0.75f + 0.5f * scratches;
	return glm::mix(color, glm::vec3(0.17f, 0.11f, 0.08f), dirt * 0.55f);
}

static glm::vec3	material_color(int material, glm::vec2 at)
{
	const float	spots = layers(at, 5, 5, 300 + material);
	const float	grain = noise(at, 128, 320 + material);

	switch (material)
	{
	case MATERIAL_COAT:			return cloth(at, glm::vec3(0.27f, 0.265f, 0.24f), 200);
	case MATERIAL_TROUSERS:		return cloth(at, glm::vec3(0.23f, 0.24f, 0.26f), 220);
	case MATERIAL_BLACK:		return cloth(at, glm::vec3(0.10f, 0.10f, 0.11f), 240);
	case MATERIAL_RAGS:
		/* old blood on it */
		return glm::mix(cloth(at, glm::vec3(0.31f, 0.27f, 0.23f), 260), glm::vec3(0.20f, 0.045f, 0.035f),
			glm::smoothstep(0.50f, 0.66f, layers(at, 3, 5, 270)) * 0.85f);
	case MATERIAL_LEATHER:
		return glm::vec3(0.20f, 0.155f, 0.12f) * (0.5f + 0.8f * spots + 0.25f * nearest(at, 40, 280).distance);
	case MATERIAL_SKIN:
	{
		/* grey, with dark veins and wounds */
		const float vein = 1 - glm::smoothstep(0.0f, 0.03f, std::abs(layers(at, 5, 4, 290) - 0.5f));
		const float wound = glm::smoothstep(0.66f, 0.74f, layers(at, 6, 4, 295));
		const glm::vec3 skin = glm::vec3(0.29f, 0.285f, 0.255f) * (0.62f + 0.60f * spots + 0.12f * (grain - 0.5f));
		return glm::mix(glm::mix(skin, glm::vec3(0.26f, 0.25f, 0.30f), vein * 0.45f), glm::vec3(0.24f, 0.05f, 0.04f), wound * 0.8f);
	}
	case MATERIAL_DARK_METAL:	return metal(at, glm::vec3(0.17f, 0.175f, 0.19f), 340);
	case MATERIAL_STEEL:		return metal(at, glm::vec3(0.30f, 0.305f, 0.32f), 350);
	case MATERIAL_BRASS:		return metal(at, glm::vec3(0.36f, 0.29f, 0.17f), 360);
	case MATERIAL_WOOD:
	{
		const float rings = layers(at * glm::vec2(6, 1), 8, 4, 370);
		return glm::vec3(0.30f, 0.19f, 0.11f) * (0.45f + 1.0f * rings);
	}
	case MATERIAL_BONE:			return glm::vec3(0.36f, 0.32f, 0.26f) * (0.5f + 0.8f * spots);
	case MATERIAL_GLASS:		return glm::vec3(0.16f, 0.20f, 0.21f) * (0.7f + 0.6f * spots);
	}
	return glm::vec3(0.5f);
}

std::vector<uint8_t>	surface_atlas()
{
	std::vector<uint8_t> image(ATLAS_SIZE * ATLAS_SIZE * 3);

	for (int y = 0; y < ATLAS_SIZE; y++)
		for (int x = 0; x < ATLAS_SIZE; x++)
		{
			const int		material = y / ATLAS_MATERIAL * ATLAS_SIDE + x / ATLAS_MATERIAL;
			const glm::vec2	at((x % ATLAS_MATERIAL + 0.5f) / ATLAS_MATERIAL, (y % ATLAS_MATERIAL + 0.5f) / ATLAS_MATERIAL);
			const glm::vec3	color = material_color(material, at);

			for (int i = 0; i < 3; i++)
				image[(y * ATLAS_SIZE + x) * 3 + i] = to_byte(color[i]);
		}
	return image;
}
