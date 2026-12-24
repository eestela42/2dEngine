#version 450 core

in vec3 position;

out vec4 FragColor;

#include "../look.glsl"
#include "../sun.glsl"
#include "../block.glsl"
#include "../flat_normal.glsl"

void main() {
	// the faces of the blocks follow the axes: keep the main one, exact even far from 0 0
	vec3 normal = flat_normal(position);
	vec3 size = abs(normal);
	vec3 face = sign(normal) * step(max(size.x, max(size.y, size.z)), size);

	vec3 color = block_color(position, face, dFdx(position), dFdy(position));
	FragColor = vec4(add_fog(color, position), 1.0);
}
