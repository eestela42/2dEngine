/*
The light of the sun, with its shadows. See includes/classes/Game/Sun.hpp
	color * sunlight(position, normal)
*/
uniform vec4 sunLight;			// xyz: towards the sun, w: strength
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
	float far = shadowLimit.w > 0.0 ? distance(position, shadowLimit.xyz) / shadowLimit.w : 0.0;
	if (!shadowsOn || far >= 1.0)
		return 1.0;

	// A pixel of the map covers a small square, and 3x3 of them are read:
	// start a bit above the surface, or it would shade itself. More when the sun is low on it.
	float above = 0.5 + 3.0 * sqrt(max(0.0, 1.0 - facing * facing));
	float size = float(textureSize(shadowMaps, 0).x);

	// the first map that holds this point is the sharpest
	for (int i = 0; i < SUN_MAPS; i++)
	{
		vec3 map = (shadowMatrix[i] * vec4(position + normal * shadowPixel[i] * above, 1.0)).xyz * 0.5 + 0.5;
		vec2 border = min(map.xy, 1.0 - map.xy) * size;
		if (min(border.x, border.y) < 2.0 || map.z > 1.0)
			continue;

		float lit = 0.0;
		for (int x = -1; x <= 1; x++)
			for (int y = -1; y <= 1; y++)
				lit += texture(shadowMaps, vec4(map.xy + vec2(x, y) / size, float(i), map.z));
		// with a limit, the shadows fade away before it
		return mix(lit / 9.0, 1.0, smoothstep(0.85, 1.0, far));
	}
	return 1.0;
}

float sunlight(vec3 position, vec3 normal)
{
	// the sides of a block stay different from each other in the shadow
	float ambient = ambientLight * (0.85 + 0.15 * normal.y - 0.1 * abs(normal.x));
	float facing = dot(normal, sunLight.xyz);

	if (facing <= 0.0)
		return ambient;
	return ambient + sunLight.w * facing * sun_visible(position, normal, facing);
}

// The normal of the triangle, for the meshes that do not store it
vec3 flat_normal(vec3 position)
{
	return normalize(cross(dFdx(position), dFdy(position)));
}
