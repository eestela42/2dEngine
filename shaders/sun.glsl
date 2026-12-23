/*
The light of the sun and of the sky, with the shadows. See includes/classes/Game/Sun.hpp
	color * sunlight(position, normal)
*/
uniform vec4 sunLight;			// xyz: towards the sun, w: strength
uniform vec4 sunColor;
uniform vec4 skyColor;			// of the light that comes from everywhere
uniform float ambientLight;
uniform bool shadowsOn;
uniform vec4 shadowLimit;		// xyz: camera, w: no shadows further than this (0: no limit)

const int SUN_MAPS = 4;			// the same in Sun.hpp
uniform mat4 shadowMatrix[SUN_MAPS];
uniform float shadowPixel[SUN_MAPS];	// size of a pixel of the map, in blocks
uniform sampler2DArrayShadow shadowMaps;

// 1: lit, 0: in the shadow. facing: dot(normal, direction of the sun)
float sun_visible(vec3 position, vec3 normal, float facing)
{
	float far = shadowLimit.w > 0.0f ? distance(position, vec3(shadowLimit)) / shadowLimit.w : 0.0f;
	if (!shadowsOn || far >= 1.0f)
		return 1.0f;

	// A pixel of the map covers a small square, and 3x3 of them are read:
	// start a bit above the surface, or it would shade itself. More when the sun is low on it.
	float above = 0.5f + 3.0f * sqrt(max(0.0f, 1.0f - facing * facing));
	float size = float(textureSize(shadowMaps, 0).x);

	// the first map that holds this point is the sharpest
	for (int i = 0; i < SUN_MAPS; i++)
	{
		vec3 map = vec3(shadowMatrix[i] * vec4(position + normal * shadowPixel[i] * above, 1.0f)) * 0.5f + 0.5f;
		vec2 border = min(vec2(map), 1.0f - vec2(map)) * size;
		if (min(border.x, border.y) < 2.0f || map.z > 1.0f)
			continue;

		// The mean of 3x3 reads around the point. Each one is already a mix of 4 pixels, so together they
		// cover 4x4 pixels: 4 reads at the right places, with these weights, give the same.
		vec2 pixel = vec2(map) * size - 0.5f;
		vec2 part = fract(pixel);
		vec2 low = (pixel - part - 0.5f + 1.0f / (2.0f - part)) / size;
		vec2 high = (pixel - part + 1.5f + part / (1.0f + part)) / size;
		vec2 weight = 2.0f - part;
		vec2 other = 1.0f + part;
		float lit = weight.x * weight.y * texture(shadowMaps, vec4(low.x, low.y, float(i), map.z))
			+ other.x * weight.y * texture(shadowMaps, vec4(high.x, low.y, float(i), map.z))
			+ weight.x * other.y * texture(shadowMaps, vec4(low.x, high.y, float(i), map.z))
			+ other.x * other.y * texture(shadowMaps, vec4(high.x, high.y, float(i), map.z));
		// with a limit, the shadows fade away before it
		return mix(lit / 9.0f, 1.0f, smoothstep(0.85f, 1.0f, far));
	}
	return 1.0f;
}

// what comes from the sky: more on what looks up
vec3 skylight(vec3 normal)
{
	return vec3(skyColor) * ambientLight * (0.68f + 0.32f * normal.y - 0.08f * abs(normal.x));
}

vec3 sunlight(vec3 position, vec3 normal)
{
	float facing = dot(normal, vec3(sunLight));

	if (facing <= 0.0f)
		return skylight(normal);
	return skylight(normal) + vec3(sunColor) * (sunLight.w * facing * sun_visible(position, normal, facing));
}
