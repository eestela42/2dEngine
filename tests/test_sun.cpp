/*
The sun and its shadow map.
*/
#include "framework/test.hpp"

#include <classes/Bounds.hpp>
#include <classes/Game/Frustum.hpp>
#include <classes/Game/Sun.hpp>

#include <glm/gtc/matrix_transform.hpp>
#include <cfloat>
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

/* same as Game::Loop */
static glm::mat4	projection()
{
	return glm::perspective(glm::radians(45.0f), 1440.0f / 900.0f, 0.1f, 16000.0f);
}

static t_viewer	viewer_at(glm::vec3 position, glm::vec3 target, float near, float far)
{
	t_viewer viewer;

	viewer.position = position;
	viewer.direction = glm::normalize(target - position);
	viewer.spread = viewer_spread(projection());
	viewer.near = near;
	viewer.far = far;
	return viewer;
}

/* like shaders/sun.glsl: a point of a horizontal surface in a map (0 to 1), started a bit above it */
static glm::vec3	place_in_map(const t_sun *sun, const t_sun_map &map, glm::vec3 point)
{
	const float	facing = sun_direction(sun).y;
	const float	above = 0.5f + 3 * std::sqrt(std::max(0.0f, 1 - facing * facing));

	return transform(map.matrix, point + glm::vec3(0, map.pixel * above, 0)) * 0.5f + 0.5f;
}

/* the first map that holds this point, or -1 */
static int	find_map(const t_sun *sun, const t_sun_map maps[SUN_MAPS], int size, glm::vec3 point)
{
	for (int i = 0; i < SUN_MAPS; i++)
	{
		const glm::vec3	at = place_in_map(sun, maps[i], point);
		const glm::vec2	border = glm::min(glm::vec2(at), 1.0f - glm::vec2(at)) * (float)size;
		if (std::min(border.x, border.y) >= 2 && at.z <= 1)
			return i;
	}
	return -1;
}

/* Everything on the screen is in a map, with every block that can shade it, seen by the camera or not */
TEST(sun_maps_hold_all_the_screen)
{
	std::mt19937							random(42);
	std::uniform_real_distribution<float>	unit(-1, 1), zero_one(0, 1);
	int										used[SUN_MAPS] = {0};

	for (int i = 0; i < 30000; i++)
	{
		t_sun	sun;
		sun.azimuth = 360 * zero_one(random);
		sun.elevation = 5 + 85 * zero_one(random);
		const glm::vec3	camera(3000 * unit(random), 200 * zero_one(random), 3000 * unit(random));
		const float		near = zero_one(random) < 0.5f ? 0 : 100 * zero_one(random);
		const float		far = near + 5 + 600 * zero_one(random);
		const t_viewer	viewer = viewer_at(camera, camera + glm::vec3(unit(random), unit(random), unit(random)), near, far);
		t_sun_map		maps[SUN_MAPS];
		sun_maps(&sun, &viewer, 4096, maps);

		/* a pixel of the screen, at some distance */
		const glm::mat4	view = glm::lookAt(camera, camera + viewer.direction, glm::vec3(0, 1, 0));
		const float		depth = near + (far - near) * zero_one(random);
		const glm::vec3	in_view = glm::vec3(unit(random) / projection()[0][0], unit(random) / projection()[1][1], -1) * depth;
		const glm::vec3	point = glm::vec3(glm::inverse(view) * glm::vec4(in_view, 1));
		const int		index = find_map(&sun, maps, 4096, point);

		REQUIRE(index >= 0);
		used[index]++;
		if (point.y < 0 || point.y > SUN_HIGHEST_BLOCK)
			continue;
		const glm::vec3	on_map = transform(maps[index].matrix, point);
		const glm::vec3	block = point + sun_direction(&sun)
			* (zero_one(random) * (SUN_HIGHEST_BLOCK - point.y) / sun_direction(&sun).y);
		const glm::vec3	shade = transform(maps[index].matrix, block);
		REQUIRE(glm::length(glm::vec2(shade - on_map)) < 0.002f);
		REQUIRE(shade.z <= on_map.z + 1e-4f && shade.z >= -1.001f);
		REQUIRE(frustum_sees_sphere(&maps[index].frustum, block, 1));
	}
	for (int i = 0; i < SUN_MAPS; i++)
		CHECK_GT(used[i], 0);
}

TEST(sun_maps_are_sharper_when_closer)
{
	const t_sun		sun;
	const t_viewer	viewer = viewer_at(glm::vec3(0, 5, 0), glm::vec3(0, 4, -40), 0, 400);
	t_sun_map		maps[SUN_MAPS];

	sun_maps(&sun, &viewer, 4096, maps);
	for (int i = 0; i < SUN_MAPS; i++)
		test_log("map %d: %.1f pixels per block", i, 1 / maps[i].pixel);
	for (int i = 1; i < SUN_MAPS; i++)
		CHECK_LT(maps[i - 1].pixel * 2, maps[i].pixel);
	CHECK_LT(maps[0].pixel, 0.01);
	CHECK_LT(maps[SUN_MAPS - 1].pixel, 0.25);
}

/* no limit by default, and a limit makes the maps smaller */
TEST(sun_shadow_distance_limits_the_maps)
{
	t_sun			sun;
	const t_viewer	viewer = viewer_at(glm::vec3(0, 5, 0), glm::vec3(0, 5, -40), 0, 400);
	const glm::vec3	close(0, 5, -49), distant(0, 5, -395);
	t_sun_map		maps[SUN_MAPS];

	sun_maps(&sun, &viewer, 4096, maps);
	CHECK_GE(find_map(&sun, maps, 4096, distant), 0);
	sun.shadow_distance = 50;
	sun_maps(&sun, &viewer, 4096, maps);
	CHECK_EQ(find_map(&sun, maps, 4096, distant), -1);
	CHECK_GE(find_map(&sun, maps, 4096, close), 0);
}

/* When the camera moves or turns, a point stays at the same place inside of its pixel: the edges do not tremble */
TEST(sun_maps_move_by_whole_pixels)
{
	const int	size = 4096;
	const t_sun	sun;
	const auto	pixel = [&](int step, int map)
	{
		const glm::vec3	camera(step * 0.1037f, 8, step * -0.0471f);
		const glm::vec3	target = camera + glm::vec3(std::sin(step * 0.01f), -0.5f, -std::cos(step * 0.01f));
		/* the distances of the chunks change a bit too */
		const t_viewer	viewer = viewer_at(camera, target, 0, 300 + step * 0.1f);
		t_sun_map		maps[SUN_MAPS];
		sun_maps(&sun, &viewer, size, maps);
		return glm::vec2(transform(maps[map].matrix, glm::vec3(3, 0, 5))) * (size * 0.5f);
	};

	for (int map = 0; map < SUN_MAPS; map++)
		for (int step = 1; step < 200; step++)
		{
			const glm::vec2 moved = pixel(step, map) - pixel(0, map);
			REQUIRE(glm::length(moved - glm::round(moved)) < 0.05f);
		}
}

/*
The whole thing, on the CPU: the real chunks are drawn in small maps, then read like shaders/sun.glsl does.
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

/* the 3x3 pixels read by sun_visible() of shaders/sun.glsl */
static float	read_map(const std::vector<float> &map, glm::vec3 at)
{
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

static void	check_shadows(float azimuth, float elevation, glm::vec3 camera, glm::vec3 target)
{
	Simulation									sim(test_params("", "world.stone_percent = 10"));
	std::map<std::pair<int, int>, info_VAO>		meshes;
	const size_t								side = 2 * sim.params().world_render_distance + 1;
	const glm::mat4	screen = projection() * glm::lookAt(camera, target, glm::vec3(0, 1, 0));
	const t_frustum	seen_by_camera = frustum_from_matrix(screen);
	t_viewer		viewer = viewer_at(camera, target, FLT_MAX, 0);
	t_sun			sun;
	t_sun_map		maps[SUN_MAPS];
	std::vector<std::vector<float>>	pixels(SUN_MAPS, std::vector<float>(MAP_SIZE * MAP_SIZE, 1.0f));

	sim.collectMeshes(true);
	REQUIRE(sim.waitForChunks());
	for (int i = 0; i < 1000 && meshes.size() < side * side; i++)
	{
		sim.takeMeshes([&](const info_VAO &info) { meshes[{info.pos.x, info.pos.y}] = info; },
			[](const vao_delete_operation &) {});
		std::this_thread::sleep_for(std::chrono::milliseconds(2));
	}
	REQUIRE(meshes.size() >= side * side);

	/* like Game::drawShadows */
	for (const auto &entry : meshes)
		if (frustum_sees_box(&seen_by_camera, &entry.second.bounds))
		{
			const glm::vec2 depths = box_depths(&entry.second.bounds, viewer.position, viewer.direction);
			viewer.near = std::min(viewer.near, depths.x);
			viewer.far = std::max(viewer.far, depths.y);
		}
	viewer.near = std::max(0.0f, viewer.near);
	sun.azimuth = azimuth;
	sun.elevation = elevation;
	sun_maps(&sun, &viewer, MAP_SIZE, maps);
	for (int m = 0; m < SUN_MAPS; m++)
		for (const auto &entry : meshes)
		{
			const info_VAO			&info = entry.second;
			const Vertex_texture	*vertices = (const Vertex_texture *)info.vertices.data();

			if (!frustum_sees_box(&maps[m].frustum, &info.bounds))
				continue;
			for (size_t i = 0; i < info.indices.size(); i += 3)
			{
				glm::vec3 corner[3];
				for (int k = 0; k < 3; k++)
					corner[k] = transform(maps[m].matrix, chunk_to_world(vertices[info.indices[i + k]].Position));
				draw_triangle(pixels[m], corner);
			}
		}

	std::mt19937							random(7);
	std::uniform_real_distribution<float>	place(-44, 44);
	int										lit = 0, shaded = 0, edge = 0, wrong = 0, points = 0;
	int										used[SUN_MAPS] = {0};

	while (points < 10000)
	{
		glm::vec3	p(place(random), 0, place(random));
		p.y = sim.isBlock((int)std::floor(p.x), (int)std::floor(p.z)) ? 1 : 0;	// the ground, or the top of a block

		const glm::vec4	at = screen * glm::vec4(p, 1);
		if (std::abs(at.x) > at.w || std::abs(at.y) > at.w)
			continue;
		points++;
		const int	map = find_map(&sun, maps, MAP_SIZE, p);
		REQUIRE(map >= 0);
		used[map]++;
		const float	seen = read_map(pixels[map], place_in_map(&sun, maps[map], p));
		const bool	reference = ray_reaches_the_sun(sim, p, sun_direction(&sun));

		if (seen > 0.02f && seen < 0.98f)
			edge++;
		else if ((seen >= 0.98f) != reference)
			wrong++;
		else
			(reference ? lit : shaded)++;
	}
	test_log("sun %3.0f %2.0f: %d lit, %d in the shadow, %d on an edge, %d wrong (points per map: %d %d %d %d)",
		azimuth, elevation, lit, shaded, edge, wrong, used[0], used[1], used[2], used[3]);
	CHECK_GT(lit, 1000);
	CHECK_GT(shaded, 100);
	CHECK_LT(edge, 2500);
	CHECK_LT(wrong, 200);			// 2 %: right next to an edge
}

/* the default camera, the horizon, and from high above */
TEST(sun_shadows_default_camera)	{ check_shadows(35, 50, {0, 8.4f, 8.2f}, {0, 1, 0}); }
TEST(sun_shadows_horizon)			{ check_shadows(35, 50, {0, 3, 30}, {0, 2, 0}); }
TEST(sun_shadows_from_above)		{ check_shadows(100, 40, {0, 80, 30}, {0, 0, 0}); }
TEST(sun_shadows_low_sun)			{ check_shadows(200, 20, {0, 8.4f, 8.2f}, {0, 1, 0}); }
