#version 450 core

in vec2 place;
out vec4 FragColor;

uniform sampler2D scene;
uniform float time;

#include "grade.glsl"

void main()
{
	vec3 light = texelFetch(scene, ivec2(gl_FragCoord.xy), 0).rgb;
	float noise = fract(sin(dot(gl_FragCoord.xy + fract(time) * 61.0, vec2(12.9898, 78.233))) * 43758.5453);

	FragColor = vec4(grade(light, place, noise), 1.0);
}
