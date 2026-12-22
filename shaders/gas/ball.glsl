/*
What we see through a ball of gas: color already multiplied by its opacity, and opacity.
Only functions and types that exist in glm too: this file is also compiled in C++ by the tests.

camera, ray : where we look from, and to (length 1)
scene       : distance of the first solid thing on the ray
ball        : center, radius
color       : rgb, opacity
shape       : glow, turbulence, seed, age
sun         : direction of the sun, light it gives here
*/
uniform sampler3D gasNoise;

const int GAS_STEPS = 10;

vec3 fire_color(float heat)
{
	return vec3(1.0f, 0.25f, 0.04f) * smoothstep(0.0f, 0.35f, heat) * 1.2f
		+ vec3(0.5f, 0.5f, 0.06f) * smoothstep(0.25f, 0.7f, heat)
		+ vec3(0.0f, 0.3f, 0.5f) * smoothstep(0.6f, 1.0f, heat);
}

vec4 gas_ball(vec3 camera, vec3 ray, float scene, vec4 ball, vec4 color, vec4 shape, vec4 sun, float ambient, float jitter)
{
	// where the ray enters and leaves the ball, in radiuses from its center
	vec3 start = (camera - vec3(ball)) / ball.w;
	float middle = -dot(start, ray);
	float inside = 1.0f - (dot(start, start) - middle * middle);
	if (inside <= 0.0f)
		return vec4(0.0f);
	float enter = max(middle - sqrt(inside), 0.0f);
	float leave = min(middle + sqrt(inside), scene / ball.w);
	if (leave <= enter)
		return vec4(0.0f);

	vec3 offset = vec3(shape.z * 7.0f, shape.z * 13.0f - shape.w * 0.12f, shape.z * 29.0f);
	float stride = (leave - enter) / float(GAS_STEPS);
	float through = 1.0f;	// what we still see behind
	vec3 light = vec3(0.0f);

	for (int i = 0; i < GAS_STEPS; i++)
	{
		vec3 p = start + ray * (enter + stride * (float(i) + jitter));
		float noise = textureLod(gasNoise, p * 0.3f + offset, 0.0f).x;
		float density = smoothstep(0.0f, 0.5f, 1.0f - dot(p, p) - noise * shape.y);
		if (density <= 0.0f)
			continue;

		// the side of the sun is brighter, the holes and the bottom are darker
		float side = 0.5f + 0.5f * dot(p, vec3(sun));
		float bright = ambient * (0.8f + 0.3f * p.y) + sun.w * (0.1f + 0.9f * side) * (1.15f - 0.55f * noise);
		vec3 seen = mix(vec3(color) * bright, fire_color(shape.x * (0.35f + density * (1.1f - 0.6f * noise))), min(1.0f, shape.x * 2.0f));

		float hidden = 1.0f - exp(-density * color.w * stride);
		light += seen * hidden * through;
		through *= 1.0f - hidden;
	}
	return vec4(light, 1.0f - through);
}
