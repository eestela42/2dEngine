#version 450 core

in vec3 position;
flat in vec4 ball;
flat in vec4 color;
flat in vec4 shape;
flat in float sunHere;

out vec4 FragColor;

uniform vec4 sunLight;
uniform float ambientLight;
uniform vec4 camera;
uniform vec4 cameraDirection;
uniform vec4 depthToDistance;		// proj[2][2], proj[3][2]
uniform sampler2D sceneDepth;

#include "ball.glsl"

void main()
{
	vec3 ray = normalize(position - camera.xyz);

	// how far is what is already drawn on this pixel
	float depth = texelFetch(sceneDepth, ivec2(gl_FragCoord.xy), 0).r * 2.0 - 1.0;
	float scene = depthToDistance.y / (depth + depthToDistance.x) / dot(ray, cameraDirection.xyz);

	// each pixel starts a bit further than its neighbours: no visible layers
	float jitter = fract(52.9829189 * fract(dot(gl_FragCoord.xy, vec2(0.06711056, 0.00583715))));

	FragColor = gas_ball(camera.xyz, ray, scene, ball, color, shape, vec4(sunLight.xyz, sunHere), ambientLight, jitter);
	if (FragColor.a <= 0.0)
		discard;
}
