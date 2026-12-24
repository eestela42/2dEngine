/*
A body that leans: the picture is chosen as if it was standing, by a view that turned the other way. Then the square falls with it.
sine: of the angle, its sign says which way
*/
vec3 turn_around(vec3 v, vec2 axis, float cosine, float sine)
{
	vec3 a = vec3(axis.x, 0.0, axis.y);

	return v * cosine + cross(a, v) * sine + a * dot(a, v) * (1.0 - cosine);
}
