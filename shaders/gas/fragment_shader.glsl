#version 450 core

in vec3 position;
flat in vec4 ball;
flat in vec4 color;
flat in vec4 shape;
flat in float sunHere;

out vec4 FragColor;

uniform vec4 camera;
uniform vec4 cameraDirection;
uniform vec4 depthToDistance;		// proj[2][2], proj[3][2]
uniform sampler2D sceneDepth;

// gas_ball gives the color of an image, not linear light: the sun is too strong for it
const float GAS_LIGHT = 0.45;

#include "../look.glsl"
#include "../sun.glsl"
#include "ball.glsl"

void main()
{
	vec3 ray = normalize(position - camera.xyz);

	// how far is what is already drawn on this pixel
	float depth = texelFetch(sceneDepth, ivec2(gl_FragCoord.xy), 0).r * 2.0 - 1.0;
	float scene = depthToDistance.y / (depth + depthToDistance.x) / dot(ray, cameraDirection.xyz);

	// each pixel starts a bit further than its neighbours: no visible layers
	float jitter = fract(52.9829189 * fract(dot(gl_FragCoord.xy, vec2(0.06711056, 0.00583715))));

	// the gas takes the color of the light around it
	vec4 tinted = vec4(color.rgb * mix(skyColor.rgb, sunColor.rgb, 0.5), color.a);
	FragColor = gas_ball(camera.xyz, ray, scene, ball, tinted, shape, vec4(sunLight.xyz, sunHere * GAS_LIGHT), ambientLight * GAS_LIGHT, jitter);
	if (FragColor.a <= 0.0)
		discard;
	// its colors are the ones of an image: to linear, without the opacity they are multiplied by
	vec3 seen = to_linear(FragColor.rgb / FragColor.a);
	FragColor.rgb = add_fog(seen, ball.xyz) * FragColor.a;
}
