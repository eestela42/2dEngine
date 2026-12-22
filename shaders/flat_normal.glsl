// The normal of the triangle, for the meshes that do not store it
vec3 flat_normal(vec3 position)
{
	return normalize(cross(dFdx(position), dFdy(position)));
}
