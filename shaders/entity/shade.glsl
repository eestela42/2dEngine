#include "../look.glsl"
#include "../sun.glsl"

// from the color of the material to the light that reaches the camera. flash: its own light
vec3 shade(vec3 material, vec3 position, vec3 normal, vec3 flash)
{
	vec3 color = to_linear(material) * sunlight(position, normalize(normal));
	// the flash hides a part of it, and gives its own light
	float strength = min(1.0, max(flash.r, max(flash.g, flash.b)));
	color = color * (1.0 - 0.6 * strength) + 0.6 * flash;
	return add_fog(color, position);
}
