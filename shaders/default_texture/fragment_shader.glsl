#version 450 core

in vec2 TexCoord;
in vec3 position;
flat in int out_type;


out vec4 FragColor;

uniform int TextureArraySize;
uniform sampler2DArray ourTextureArray;

#include "../sun.glsl"
#include "../flat_normal.glsl"

void main() {
	// the faces of the blocks follow the axes: keep the main one, exact even far from 0 0
	vec3 normal = flat_normal(position);
	vec3 size = abs(normal);
	normal = sign(normal) * step(max(size.x, max(size.y, size.z)), size);

	vec4 color = texture(ourTextureArray, vec3(TexCoord, out_type));
	FragColor = vec4(color.rgb * sunlight(position, normal), color.a);
}
