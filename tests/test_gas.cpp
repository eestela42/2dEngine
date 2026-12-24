/*
Smoke, fire, clouds: how the gas lives, and what its shader makes of it.
*/
#include "framework/test.hpp"

#include <classes/Game/Gas.hpp>

#include <glm/gtc/matrix_transform.hpp>
#include <cmath>
#include <memory>

/* shaders/gas/ball.glsl itself, compiled in C++ with glm in place of OpenGL */
namespace glsl
{
	using namespace glm;

	typedef std::vector<unsigned char>	sampler3D;

	/* like the GPU: repeated, and smooth between the pixels */
	static vec4	textureLod(const sampler3D &noise, vec3 at, float)
	{
		const vec3	pixel = fract(at) * (float)GAS_NOISE_SIZE - 0.5f + (float)GAS_NOISE_SIZE;
		const ivec3	cell(pixel);
		const vec3	part = pixel - vec3(cell);
		float		sum = 0;

		for (int i = 0; i < 8; i++)
		{
			const ivec3	side(i & 1, i >> 1 & 1, i >> 2 & 1);
			const ivec3	c = (cell + side) % GAS_NOISE_SIZE;
			const vec3	weight = mix(1.0f - part, part, vec3(side));
			sum += noise[(c.z * GAS_NOISE_SIZE + c.y) * GAS_NOISE_SIZE + c.x] / 255.0f * weight.x * weight.y * weight.z;
		}
		return vec4(sum);
	}

	#define uniform static
	#include "../shaders/gas/ball.glsl"
	#undef uniform
}

static std::unique_ptr<t_gas, void (*)(t_gas *)>	new_gas(int clouds = 0)
{
	t_gas_settings settings;

	settings.clouds = clouds;
	return {gas_create(&settings), gas_free};
}

/* looks everywhere: nothing is culled */
static t_frustum	see_everything()
{
	t_frustum frustum;

	for (glm::vec4 &plane : frustum.planes)
		plane = glm::vec4(0, 0, 0, 1);
	return frustum;
}

TEST(gas_every_type_lives_and_vanishes)
{
	for (int type = 0; type < GAS_COUNT; type++)
	{
		auto gas = new_gas();

		gas_burst(gas.get(), type, glm::vec3(0, 1, 0), 1, 50);
		CHECK_EQ(gas->count, 50);
		for (int i = 0; i < 60 * 40; i++)
		{
			gas_update(gas.get(), 1 / 60.0f);
			for (int p = 0; p < gas->count; p++)
				REQUIRE(glm::length(gas->puffs[p].position) < 200);		// false for NaN too
		}
		test_log("%s", g_gases[type].name);
		CHECK_EQ(gas->count, 0);
	}
}

/* the same smoke at 20 and at 500 frames per second */
TEST(gas_source_does_not_depend_on_the_fps)
{
	for (int fps : {20, 60, 500})
	{
		auto gas = new_gas();

		for (int i = 0; i < fps * 2; i++)
		{
			gas_source(gas.get(), GAS_SMOKE, glm::vec3(0), 1, 100, 1.0f / fps);
			gas_update(gas.get(), 1.0f / fps);
		}
		float height = 0;
		for (int p = 0; p < gas->count; p++)
			height += gas->puffs[p].position.y / gas->count;
		test_log("%3d fps: %d puffs, %.2f high", fps, gas->count, height);
		CHECK_NEAR(gas->count, 200, 30);
		CHECK_NEAR(height, 0.87, 0.15);
	}
}

TEST(gas_full_never_overflows)
{
	auto gas = new_gas(GAS_MAX_CLOUDS);
	const t_frustum					all = see_everything();
	static t_gas_look				looks[GAS_MAX_LOOKS];

	gas_burst(gas.get(), GAS_SMOKE, glm::vec3(0), 1, GAS_MAX * 2);
	CHECK_EQ(gas->count, GAS_MAX);
	gas_update(gas.get(), 0.2f);
	CHECK_GT(gas_collect(gas.get(), glm::vec3(0), &all, looks), GAS_MAX);
}

TEST(gas_is_sorted_and_culled)
{
	auto			gas = new_gas(20);
	const glm::vec3	camera(5, 8, 5);
	const t_frustum	frustum = frustum_from_matrix(glm::perspective(glm::radians(45.0f), 1.6f, 0.1f, 16000.0f)
		* glm::lookAt(camera, glm::vec3(0), glm::vec3(0, 1, 0)));
	static t_gas_look	looks[GAS_MAX_LOOKS];

	for (int i = 0; i < 200; i++)
	{
		gas_puff(gas.get(), GAS_SMOKE, glm::vec3(i % 10 - 5, 1, i / 10 - 10), 1);
		gas_puff(gas.get(), GAS_SMOKE, camera * 3.0f, 1);		// behind the camera
	}
	gas_update(gas.get(), 0.2f);
	const int count = gas_collect(gas.get(), camera, &frustum, looks);
	CHECK_GT(count, 20);
	CHECK_LE(count, 200);
	for (int i = 1; i < count; i++)
		REQUIRE(glm::length(glm::vec3(looks[i].ball) - camera) <= glm::length(glm::vec3(looks[i - 1].ball) - camera) + 0.001f);
}

/* the clouds are everywhere the camera goes, and never appear suddenly */
TEST(gas_clouds_follow_the_camera_smoothly)
{
	auto				gas = new_gas(30);
	const t_frustum		all = see_everything();
	static t_gas_look	looks[GAS_MAX_LOOKS];
	float				before = -1;

	for (int step = 0; step < 3000; step++)
	{
		const int	count = gas_collect(gas.get(), glm::vec3(step * 2 - 3000, 5, step), &all, looks);
		float		opacity = 0;

		for (int i = 0; i < count; i++)
			opacity += looks[i].color.a;
		REQUIRE(count > 100);
		if (before >= 0)
			REQUIRE(std::abs(opacity - before) < 15);
		before = opacity;
		gas_update(gas.get(), 1 / 60.0f);
	}
}

TEST(gas_noise_repeats_without_an_edge)
{
	const std::vector<unsigned char>	noise = gas_noise();
	const int							size = GAS_NOISE_SIZE;
	double								inside = 0, border = 0;

	for (int a = 0; a < size; a++)
		for (int b = 0; b < size; b++)
		{
			const unsigned char *line = &noise[(a * size + b) * size];
			inside += std::abs(line[size / 2] - line[size / 2 - 1]);
			border += std::abs(line[0] - line[size - 1]);
		}
	test_log("step inside %.1f, on the border %.1f", inside / size / size, border / size / size);
	CHECK_LT(border, inside * 1.5);
}

/* ---------------------------------------------------------------- the bombs */

TEST(gas_bomb_makes_smoke_then_one_explosion)
{
	Simulation	sim(test_params("open_field.conf"));
	auto		gas = new_gas();
	float		blend;
	int			fuse = 0;

	REQUIRE(sim.waitForChunks());
	sim.placeBomb();
	for (int i = 0; i < 60 * 4 && sim.ecs().explosion_count == 0; i++)
	{
		sim.frames(1);
		fuse = gas->count;
		gas_follow_ecs(gas.get(), ecs_read_snapshot(&sim.ecs(), &blend), 1 / 60.0f);
	}
	CHECK_GT(fuse, 20);
	const int after = gas->count;
	CHECK_EQ(after - fuse, 16 + 18 + 16 + 4 * 8 * 3);	// fire, smoke, dust, and 3 puffs for each block of the cross

	/* the same snapshot again: no second explosion */
	gas_follow_ecs(gas.get(), ecs_read_snapshot(&sim.ecs(), &blend), 1 / 60.0f);
	CHECK_EQ(gas->count, after);
}

/* a slow renderer skips snapshots, not explosions */
TEST(gas_no_explosion_is_missed)
{
	Simulation	sim(test_params("open_field.conf"));
	auto		gas = new_gas();
	float		blend;

	REQUIRE(sim.waitForChunks());
	for (int i = 0; i < 5; i++)
	{
		ecs_spawn_bomb(&sim.ecs(), glm::vec2(i * 20, 30));
		sim.ecsTicks(7);
	}
	sim.ecsTicks(100);
	gas_follow_ecs(gas.get(), ecs_read_snapshot(&sim.ecs(), &blend), 1 / 60.0f);
	CHECK_EQ(gas->count, 5 * (50 + 96));
}

/* ---------------------------------------------------------------- the shader */

TEST(gas_shader_through_a_ball)
{
	const glm::vec4	sun(0.6f, 0.77f, 0, 0.8f), color(0.5f, 0.5f, 0.5f, 4), ball(0, 0, 0, 2), shape(0, 0.7f, 0.3f, 1);
	const auto		look = [&](glm::vec3 from, glm::vec3 to, float scene)
	{
		return glsl::gas_ball(from, glm::normalize(to - from), scene, ball, color, shape, sun, 0.4f, 0.5f);
	};
	glsl::gasNoise = gas_noise();

	const glm::vec4	middle = look({0, 0, 10}, {0, 0, 0}, 1000);
	CHECK_GT(middle.a, 0.5);
	CHECK_LE(middle.a, 1);
	CHECK_EQ(look({0, 0, 10}, {5, 0, 0}, 1000).a, 0);			// beside
	CHECK_EQ(look({0, 0, 10}, {0, 0, 20}, 1000).a, 0);			// behind the camera
	CHECK_EQ(look({0, 0, 10}, {0, 0, 0}, 7).a, 0);				// behind a wall
	CHECK_LT(look({0, 0, 10}, {0, 0, 0}, 9).a, middle.a);		// cut by a wall: no hard line
	CHECK_GT(look({0, 0, 0}, {0, 0, -1}, 1000).a, 0.2);			// from inside
	/* the edge is soft */
	CHECK_LT(look({0, 0, 10}, {1.9f, 0, 0}, 1000).a, 0.2);
}

TEST(gas_bullet_makes_dust_on_walls_only)
{
	Simulation	sim(test_params("open_field.conf", "entity = -5 0.5"));
	auto		gas = new_gas();
	float		blend;

	REQUIRE(sim.waitForChunks());
	sim.setBlock(5, 0, STONE);
	sim.shootAt(glm::vec2(-5, 0.5f));
	sim.frames(20);
	CHECK_EQ(sim.ecs().impact_count, 1);
	gas_follow_ecs(gas.get(), ecs_read_snapshot(&sim.ecs(), &blend), 1 / 60.0f);
	CHECK_EQ(gas->count, 0);
	sim.shootAt(glm::vec2(5.5f, 0.5f));
	sim.frames(20);
	CHECK_EQ(sim.ecs().impact_count, 2);
	for (int i = 0; i < 2; i++)			// seen once
		gas_follow_ecs(gas.get(), ecs_read_snapshot(&sim.ecs(), &blend), 1 / 60.0f);
	CHECK_EQ(gas->count, 3);
}
