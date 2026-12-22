/*
The fog, and the colors of the images. See includes/classes/Game/Look.hpp
All the light is computed with linear colors: twice the number is twice the light.
shaders/post makes the final image from them.
*/
uniform vec4 fog;				// linear rgb, density
uniform vec4 lookCamera;
uniform vec4 lookPlayer;

// from the color stored in an image
vec3 to_linear(vec3 color)
{
	return pow(color, vec3(2.2f));
}

// 0: clear, 1: hidden. It is clear around the player, even when the camera is far above
float fog_amount(vec3 position)
{
	float far = min(distance(position, vec3(lookCamera)), distance(position, vec3(lookPlayer))) * fog.w;
	return 1.0f - exp(-far * far);
}

vec3 add_fog(vec3 color, vec3 position)
{
	return mix(color, vec3(fog), fog_amount(position));
}
