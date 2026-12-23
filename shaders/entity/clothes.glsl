// clothes: as clothes_of in ECS.hpp. 1: the colors of the second camp. 2: a healer, in light clothes. 3: both
vec3 dress(vec3 material, float clothes)
{
	const vec3	light = vec3(0.75, 0.55, 0.4);		// the color of the camp still shows
	int			bits = int(clothes + 0.5);

	if ((bits & 2) != 0)
		material = mix(material, light, 0.6);
	if ((bits & 1) != 0)
		material = material.brg;
	return material;
}
