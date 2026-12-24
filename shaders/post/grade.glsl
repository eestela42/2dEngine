/*
From the light that reaches the camera to the color of a pixel. See includes/classes/Game/Look.hpp
Only what exists in glm too: the tests also compile this file in C++.
*/
uniform vec4 lookImage;		// exposure, contrast, saturation, vignette
uniform float lookGrain;

// a very bright light becomes white slowly, like on a film (the curve of ACES, by K. Narkowicz)
vec3 film(vec3 light)
{
	return clamp(light * (2.51f * light + 0.03f) / (light * (2.43f * light + 0.59f) + 0.14f), 0.0f, 1.0f);
}

// place: 0..1 on the screen, noise: 0..1
vec3 grade(vec3 light, vec2 place, float noise)
{
	vec2 side = place - 0.5f;
	light = light * lookImage.x * (1.0f - lookImage.w * smoothstep(0.1f, 0.6f, dot(side, side) * 1.2f));
	vec3 color = pow(film(light), vec3(1.0f / 2.2f));

	float grey = dot(color, vec3(0.2126f, 0.7152f, 0.0722f));
	color = mix(vec3(grey), color, lookImage.z);
	// around a dark grey: the image is dark, its middle too
	color = (color - 0.3f) * lookImage.y + 0.3f;
	color = color + (noise - 0.5f) * lookGrain;
	return clamp(color, 0.0f, 1.0f);
}
