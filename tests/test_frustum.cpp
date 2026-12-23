/*
What the camera does not see is not drawn: nothing visible may be missing.
*/
#include "framework/test.hpp"

#include <classes/Game/Camera.hpp>
#include <classes/Game/Frustum.hpp>

#include <classes/World/ChunkClassic.hpp>
#include <classes/World/ChunkRLE.hpp>

#include <glm/gtc/matrix_transform.hpp>
#include <cstdlib>
#include <map>
#include <random>

/* same as Game::Loop */
static glm::mat4	projection()
{
	return glm::perspective(glm::radians(45.0f), 1440.0f / 900.0f, 0.1f, 16000.0f);
}

static glm::mat4	look(glm::vec3 from, glm::vec3 to)
{
	return projection() * glm::lookAt(from, to, glm::vec3(0, 1, 0));
}

/* what the GPU does: the reference */
static bool	on_screen(const glm::mat4 &matrix, glm::vec3 point)
{
	const glm::vec4 p = matrix * glm::vec4(point, 1);

	return std::abs(p.x) <= p.w && std::abs(p.y) <= p.w && std::abs(p.z) <= p.w;
}

static t_bounds	box_at(glm::vec3 center, glm::vec3 half)
{
	t_bounds box;

	box.min = center - half;
	box.max = center + half;
	return box;
}

TEST(frustum_box_in_and_out)
{
	/* at the origin, looking at -z */
	const t_frustum	frustum = frustum_from_matrix(look(glm::vec3(0), glm::vec3(0, 0, -1)));
	const glm::vec3	half(1);
	const auto		sees = [&](glm::vec3 center, glm::vec3 size)
	{
		const t_bounds box = box_at(center, size);
		return frustum_sees_box(&frustum, &box);
	};

	CHECK(sees({0, 0, -20}, half));				// in front
	CHECK(!sees({0, 0, 20}, half));				// behind
	CHECK(!sees({-50, 0, -20}, half));			// on each side
	CHECK(!sees({50, 0, -20}, half));
	CHECK(!sees({0, 50, -20}, half));
	CHECK(!sees({0, -50, -20}, half));
	CHECK(!sees({0, 0, -17000}, half));			// too far
	CHECK(sees({0, 0, 0}, half));				// the camera is inside
	CHECK(sees({0, 0, -20}, glm::vec3(500, 1, 1)));	// both ends are outside, not the middle
	CHECK(sees({13.5f, 0, -20}, half));			// cut by the right side of the screen
	const t_bounds everything;
	CHECK(frustum_sees_box(&frustum, &everything));
}

TEST(frustum_never_hides_something_visible)
{
	std::mt19937							random(42);
	std::uniform_real_distribution<float>	place(-60, 60), size(0, 12), unit(-1, 1);
	int										visible = 0, hidden = 0;

	for (int i = 0; i < 20000; i++)
	{
		const glm::vec3	from(place(random), place(random), place(random));
		const glm::vec3	to(place(random), place(random), place(random));
		const glm::mat4	matrix = look(from, to);
		const t_frustum	frustum = frustum_from_matrix(matrix);
		const glm::vec3	center(place(random), place(random), place(random));
		const glm::vec3	half(size(random), size(random), size(random));
		const t_bounds	box = box_at(center, half);
		const float		radius = half.x;
		const bool		box_seen = frustum_sees_box(&frustum, &box);
		const bool		sphere_seen = frustum_sees_sphere(&frustum, center, radius);

		visible += box_seen;
		hidden += !box_seen;
		for (int p = 0; p < 50; p++)
		{
			const glm::vec3 offset(unit(random), unit(random), unit(random));
			if (!box_seen)
				REQUIRE(!on_screen(matrix, center + offset * half));
			if (!sphere_seen && glm::length(offset) <= 1)
				REQUIRE(!on_screen(matrix, center + offset * radius));
		}
	}
	test_log("%d boxes seen, %d hidden", visible, hidden);
	CHECK_GT(visible, 1000);
	CHECK_GT(hidden, 1000);
}

TEST(frustum_chunks_of_the_real_world)
{
	Simulation						sim(test_params("", "world.render_distance = 16"));
	Camera							camera(nullptr, sim.params().camera);
	std::map<std::pair<int, int>, info_VAO>	meshes;

	sim.collectMeshes(true);
	REQUIRE(sim.waitForChunks());
	/* the chunks are compiled after they are generated: 33 x 33 of them */
	for (int i = 0; i < 1000 && meshes.size() < 33 * 33; i++)
	{
		sim.takeMeshes([&](const info_VAO &info) { meshes[{info.pos.x, info.pos.y}] = info; },
			[](const vao_delete_operation &) {});
		std::this_thread::sleep_for(std::chrono::milliseconds(5));
	}
	REQUIRE(meshes.size() >= 33 * 33);

	const glm::vec3	player(sim.playerPosition().x, 0, sim.playerPosition().y);
	const struct { const char *name; glm::mat4 matrix; }	views[] = {
		{"default camera", projection() * camera.GetViewMatrix(player)},
		{"walking, looking at the horizon", look(player + glm::vec3(0, 5, 0), player + glm::vec3(0, 4, -40))},
		{"200 blocks away", look(player + glm::vec3(0, 134, 148), player)},
		{"looking straight up", look(player + glm::vec3(0, 5, 0), player + glm::vec3(1, 100, 0))},
	};
	int				drawn[4] = {0};

	for (int v = 0; v < 4; v++)
	{
		const t_frustum frustum = frustum_from_matrix(views[v].matrix);

		for (const auto &entry : meshes)
		{
			const info_VAO			&info = entry.second;
			const Vertex_texture	*vertices = (const Vertex_texture *)info.vertices.data();
			const size_t			count = info.vertices.size() / sizeof(Vertex_texture);
			const bool				seen = frustum_sees_box(&frustum, &info.bounds);

			drawn[v] += seen;
			for (size_t i = 0; i < count; i++)
			{
				const glm::vec3 p = chunk_to_world(vertices[i].Position);
				REQUIRE(glm::all(glm::lessThanEqual(info.bounds.min, p)));
				REQUIRE(glm::all(glm::lessThanEqual(p, info.bounds.max)));
				if (!seen)
					REQUIRE(!on_screen(views[v].matrix, p));
			}
		}
		test_log("%-32s %4d chunks drawn of %zu", views[v].name, drawn[v], meshes.size());
		CHECK_LT(drawn[v], (int)meshes.size() / 2);
	}
	CHECK_GT(drawn[0], 0);
	CHECK_GT(drawn[1], drawn[0]);
	CHECK_EQ(drawn[3], 0);
}

TEST(frustum_box_follows_the_blocks)
{
	Simulation	sim(test_params("open_field.conf"));
	t_bounds	bounds;
	const auto	read = [&](const info_VAO &info)
	{
		if (info.pos == glm::ivec2(0, 0))
			bounds = info.bounds;
	};
	const auto	ignore = [](const vao_delete_operation &) {};

	const auto	wait_height = [&](float height)
	{
		for (int i = 0; i < 1000 && bounds.max.y != height; i++)
		{
			sim.takeMeshes(read, ignore);
			std::this_thread::sleep_for(std::chrono::milliseconds(5));
		}
		return bounds.max.y;
	};

	sim.collectMeshes(true);
	REQUIRE(sim.waitForChunks());
	CHECK_EQ(wait_height(0), 0);		// only the ground
	REQUIRE(sim.setBlock(5, 5, STONE));
	CHECK_EQ(wait_height(1), 1);		// a block on it
}

/* The 3D chunks: 256 blocks high, seen from above, from below and from the side */
TEST(frustum_3d_chunk)
{
	const int		height = AChunk::sizeZ, side = AChunk::sizeX;
	u_char			*blocks = (u_char *)calloc(side * side * height, 1);
	ChunkClassic	*chunk = new ChunkClassic(2, -3, 0);

	/* two blocks in the air: x 3 to 4, y (depth) 5 to 12, height 100 to 141 */
	blocks[100 + 5 * height + 3 * side * height] = STONE;
	blocks[140 + 11 * height + 3 * side * height] = STONE;
	chunk->pubGenerate(blocks);
	chunk->pubCompile();

	const t_bounds	box = chunk->pubGetBounds();
	const auto		sees = [&](glm::vec3 from, glm::vec3 to)
	{
		const t_frustum frustum = frustum_from_matrix(look(from, to));
		return frustum_sees_box(&frustum, &box);
	};
	const glm::vec3	center = (box.min + box.max) * 0.5f;

	CHECK(box.min == glm::vec3(35, 100, -43));
	CHECK(box.max == glm::vec3(36, 141, -36));
	CHECK(sees(center + glm::vec3(1, 200, 0), center));		// from above, looking down
	CHECK(!sees(center + glm::vec3(1, 200, 0), center + glm::vec3(0, 400, 0)));
	CHECK(sees(center - glm::vec3(1, 100, 0), center));		// from below, looking up
	CHECK(!sees(center - glm::vec3(1, 50, 0), center - glm::vec3(0, 100, 0)));
	/* level with the ground: the chunk is in this direction, but far above the screen */
	CHECK(!sees(glm::vec3(35, 1, 0), glm::vec3(35, 1, -40)));
	CHECK(sees(glm::vec3(35, 120, 0), glm::vec3(35, 120, -40)));
	chunk->deleter();
}

/* A chunk which does not say how high it is: the whole column */
TEST(frustum_3d_chunk_default_box)
{
	AChunk			*chunk = new ChunkRLE(-1, 2, 0);
	const t_bounds	box = chunk->pubGetBounds();

	CHECK(box.min == glm::vec3(-16, 0, 32));
	CHECK(box.max == glm::vec3(0, 256, 48));
	chunk->deleter();
}
