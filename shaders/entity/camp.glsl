// The clothes of the second camp. camp: 0 or 1
vec3 camp_color(vec3 material, float camp)
{
	return mix(material, material.brg, camp);
}
