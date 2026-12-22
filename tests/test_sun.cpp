/*
The sun and its shadow map.
*/
#include "framework/test.hpp"

#include <classes/Bounds.hpp>
#include <classes/Game/Frustum.hpp>
#include <classes/Game/Sun.hpp>

#include <map>
#include <random>

static glm::vec3	transform(const glm::mat4 &matrix, glm::vec3 point)
{
	return glm::vec3(matrix * glm::vec4(point, 1));
}

TEST(sun_direction_follows_the_height)
{
	t_sun	sun;

	for (float elevation : {5.0f, 30.0f, 90.0f})
	{
		sun.elevation = elevation;
		CHECK_NEAR(glm::length(sun_direction(&sun)), 1, 1e-5);
		CHECK_NEAR(glm::degrees(std::asin(sun_direction(&sun).y)), elevation, 0.1);
	}
	sun.elevation = -20;	// never under the ground
	CHECK_GT(sun_direction(&sun).y, 0);
}

/* The map holds all the area around the player, and every block that can shade it */
TEST(sun_map_holds_the_area_and_what_shades_it)
{
	std::mt19937							random(42);
	std::uniform_real_distribution<float>	unit(-1, 1), zero_one(0, 1);
	const float								margin = 1 + 2.0f / 4096;	// it moves by whole pixels

	for (int i = 0; i < 20000; i++)
	{
		t_sun	sun;
		sun.azimuth = 360 * zero_one(random);
		sun.elevation = 5 + 85 * zero_one(random);
		sun.shadow_distance = 10 + 290 * zero_one(random);
		const glm::vec3	center(3000 * unit(random), 0, 3000 * unit(random));
		const glm::mat4	matrix = sun_matrix(&sun, center, 4096);
		const t_frustum	frustum = frustum_from_matrix(matrix);
		glm::vec3		offset(unit(random), zero_one(random), unit(random));

		if (glm::length(offset) > 0.99f)
			continue;
		const glm::vec3	ground = center + offset * sun.shadow_distance;
		const glm::vec3	on_map = transform(matrix, ground);
		REQUIRE(glm::all(glm::lessThanEqual(glm::abs(on_map), glm::vec3(margin))));

		/* a block between this point and the sun: same pixel, closer to the sun */
		const glm::vec3	block = ground + sun_direction(&sun)
			* (zero_one(random) * std::max(0.0f, SUN_HIGHEST_BLOCK - ground.y) / sun_direction(&sun).y);
		const glm::vec3	shade = transform(matrix, block);
		REQUIRE(std::abs(shade.x - on_map.x) < 0.001f && std::abs(shade.y - on_map.y) < 0.001f);
		REQUIRE(shade.z <= on_map.z + 1e-5f && shade.z >= -1.0001f);
		REQUIRE(frustum_sees_sphere(&frustum, block, 1));
	}
}

/* When the player walks, a point stays at the same place inside of its pixel: the edges do not tremble */
TEST(sun_map_moves_by_whole_pixels)
{
	const int	size = 4096;
	const t_sun	sun;
	const auto	pixel = [&](glm::vec3 center)
	{
		return glm::vec2(transform(sun_matrix(&sun, center, size), glm::vec3(3, 0, 5))) * (size * 0.5f);
	};
	const glm::vec2	start = pixel(glm::vec3(0));

	for (int step = 1; step < 200; step++)
	{
		const glm::vec2 moved = pixel(glm::vec3(step * 0.1037f, 0, step * -0.0471f)) - start;
		REQUIRE(glm::length(moved - glm::round(moved)) < 0.05f);
	}
}

/*
The whole thing, on the CPU: the real chunks are drawn in a small map, then read like shaders/sun.glsl does.
The reference is a ray from the ground to the sun, stopped by the blocks.
*/
#define MAP_SIZE	1024

static void	draw_triangle(std::vector<float> &map, const glm::vec3 corner[3])
{
	glm::vec3	p[3];

	for (int i = 0; i < 3; i++)
		p[i] = (corner[i] * 0.5f + 0.5f) * glm::vec3(MAP_SIZE, MAP_SIZE, 1);
	const auto	side = [](glm::vec3 a, glm::vec3 b, glm::vec2 c)
	{
		return (b.x - a.x) * (c.y - a.y) - (b.y - a.y) * (c.x - a.x);
	};
	const float	area = side(p[0], p[1], glm::vec2(p[2]));
	const glm::vec3	low = glm::max(glm::min(p[0], glm::min(p[1], p[2])), glm::vec3(0));
	const glm::vec3	high = glm::min(glm::max(p[0], glm::max(p[1], p[2])), glm::vec3(MAP_SIZE - 1));

	if (std::abs(area) < 1e-6f)
		return;
	for (int y = (int)low.y; y <= (int)high.y; y++)
		for (int x = (int)low.x; x <= (int)high.x; x++)
		{
			const glm::vec2	at(x + 0.5f, y + 0.5f);
			const float		a = side(p[1], p[2], at) / area, b = side(p[2], p[0], at) / area, c = 1 - a - b;
			if (a >= 0 && b >= 0 && c >= 0)
				map[y * MAP_SIZE + x] = std::min(map[y * MAP_SIZE + x], a * p[0].z + b * p[1].z + c * p[2].z);
		}
}

/* sun_visible() of shaders/sun.glsl, without the fade */
static float	read_map(const std::vector<float> &map, const glm::mat4 &matrix, float radius,
					glm::vec3 position, glm::vec3 normal)
{
	const glm::vec3	at = transform(matrix, position + normal * (2 * radius / MAP_SIZE * 3)) * 0.5f + 0.5f;
	const auto		lit = [&](int x, int y) { return at.z <= map[y * MAP_SIZE + x] ? 1.0f : 0.0f; };
	float			sum = 0;

	for (int dx = -1; dx <= 1; dx++)
		for (int dy = -1; dy <= 1; dy++)
		{
			const glm::vec2	pixel = glm::vec2(at) * (float)MAP_SIZE - 0.5f + glm::vec2(dx, dy);
			const int		x = (int)pixel.x, y = (int)pixel.y;
			const glm::vec2	part = pixel - glm::vec2(x, y);
			sum += glm::mix(glm::mix(lit(x, y), lit(x + 1, y), part.x),
				glm::mix(lit(x, y + 1), lit(x + 1, y + 1), part.x), part.y);
		}
	return sum / 9;
}

/* The blocks are 1 high, on the ground */
static bool	ray_reaches_the_sun(Simulation &sim, glm::vec3 from, glm::vec3 direction)
{
	for (glm::vec3 p = from + direction * 0.001f; p.y < 1; p += direction * 0.004f)
		if (sim.isBlock((int)std::floor(p.x), (int)std::floor(p.z)))
			return false;
	return true;
}

static void	check_shadows(float azimuth, float elevation)
{
	Simulation									sim(test_params("", "world.stone_percent = 10"));
	std::map<std::pair<int, int>, info_VAO>		meshes;
	const size_t								side = 2 * sim.params().world_render_distance + 1;
	t_sun										sun;
	std::vector<float>							map(MAP_SIZE * MAP_SIZE, 1.0f);

	sim.collectMeshes(true);
	REQUIRE(sim.waitForChunks());
	for (int i = 0; i < 1000 && meshes.size() < side * side; i++)
	{
		sim.takeMeshes([&](const info_VAO &info) { meshes[{info.pos.x, info.pos.y}] = info; },
			[](const vao_delete_operation &) {});
		std::this_thread::sleep_for(std::chrono::milliseconds(2));
	}
	REQUIRE(meshes.size() >= side * side);

	sun.azimuth = azimuth;
	sun.elevation = elevation;
	sun.shadow_distance = 15;		// 34 pixels per block, like 4096 pixels for a distance of 60
	const glm::mat4	matrix = sun_matrix(&sun, glm::vec3(0), MAP_SIZE);
	const t_frustum	frustum = frustum_from_matrix(matrix);

	for (const auto &entry : meshes)
	{
		const info_VAO			&info = entry.second;
		const Vertex_texture	*vertices = (const Vertex_texture *)info.vertices.data();

		if (!frustum_sees_box(&frustum, &info.bounds))
			continue;
		for (size_t i = 0; i < info.indices.size(); i += 3)
		{
			glm::vec3 corner[3];
			for (int k = 0; k < 3; k++)
				corner[k] = transform(matrix, chunk_to_world(vertices[info.indices[i + k]].Position));
			draw_triangle(map, corner);
		}
	}

	std::mt19937							random(7);
	std::uniform_real_distribution<float>	place(-9, 9);
	int										lit = 0, shaded = 0, edge = 0, wrong = 0;

	for (int i = 0; i < 20000; i++)
	{
		glm::vec3	p(place(random), 0, place(random));
		const bool	roof = sim.isBlock((int)std::floor(p.x), (int)std::floor(p.z));

		p.y = roof ? 1 : 0;			// the ground or the top of a block
		const float	seen = read_map(map, matrix, sun.shadow_distance, p, glm::vec3(0, 1, 0));
		const bool	reference = ray_reaches_the_sun(sim, p, sun_direction(&sun));

		if (seen > 0.02f && seen < 0.98f)
			edge++;
		else if ((seen >= 0.98f) != reference)
			wrong++;
		else
			(reference ? lit : shaded)++;
	}
	test_log("sun %3.0f %2.0f: %d lit, %d in the shadow, %d on an edge, %d wrong", azimuth, elevation,
		lit, shaded, edge, wrong);
	CHECK_GT(lit, 1000);
	CHECK_GT(shaded, 300);
	CHECK_LT(edge, 5000);
	CHECK_LT(wrong, 200);			// 1 %: right next to an edge
}

TEST(sun_shadows_morning)	{ check_shadows(200, 20); }
TEST(sun_shadows_default)	{ check_shadows(35, 50); }
TEST(sun_shadows_noon)		{ check_shadows(100, 75); }
