/*
The light of the sun, with its shadows. See includes/classes/Game/Sun.hpp
	color * sunlight(position, normal)
*/
uniform vec4 sunLight;			// xyz: towards the sun, w: strength
uniform float ambientLight;
uniform vec4 shadowArea;		// xyz: center, w: radius (0: no shadows)
uniform mat4 shadowMatrix;
uniform sampler2DShadow shadowMap;

// 1: lit, 0: in the shadow
float sun_visible(vec3 position, vec3 normal)
{
	float far = distance(position, shadowArea.xyz) / shadowArea.w;
	if (shadowArea.w <= 0.0 || far >= 1.0)
		return 1.0;

	// A pixel of the map covers a small square, and 3x3 of them are read:
	// start a bit above the surface, or it would shade itself.
	float size = float(textureSize(shadowMap, 0).x);
	float pixel = 2.0 * shadowArea.w / size;
	vec3 map = (shadowMatrix * vec4(position + normal * pixel * 3.0, 1.0)).xyz * 0.5 + 0.5;

	float lit = 0.0;
	for (int x = -1; x <= 1; x++)
		for (int y = -1; y <= 1; y++)
			lit += texture(shadowMap, vec3(map.xy + vec2(x, y) / size, map.z));

	// the shadows fade away at the end of the map
	return mix(lit / 9.0, 1.0, smoothstep(0.85, 1.0, far));
}

float sunlight(vec3 position, vec3 normal)
{
	// the sides of a block stay different from each other in the shadow
	float ambient = ambientLight * (0.85 + 0.15 * normal.y - 0.1 * abs(normal.x));
	float facing = dot(normal, sunLight.xyz);

	if (facing <= 0.0)
		return ambient;
	return ambient + sunLight.w * facing * sun_visible(position, normal);
}

// The normal of the triangle, for the meshes that do not store it
vec3 flat_normal(vec3 position)
{
	return normalize(cross(dFdx(position), dFdy(position)));
}
