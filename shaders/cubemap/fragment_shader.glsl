#version 450 core
out vec4 FragColor;

in vec3 TexCoords;

uniform samplerCube skybox;
uniform float skyBrightness;

#include "../look.glsl"

void main()
{
	// a covered sky: the image without its colors, lost in the fog near the horizon
	vec3 direction = normalize(TexCoords);
	float height = -direction.y;		// the image is upside down
	vec3 color = to_linear(texture(skybox, TexCoords).rgb);
	float grey = dot(color, vec3(0.2126, 0.7152, 0.0722));
	vec3 sky = mix(vec3(grey), color, 0.2) * skyBrightness;

	FragColor = vec4(mix(fog.rgb, sky, smoothstep(0.02, 0.5, height)), 1.0);
}
