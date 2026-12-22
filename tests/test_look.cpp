/*
The style: the textures made by the program, the shaders that use them, and the shapes of the characters.
*/
#include "framework/test.hpp"
#include "framework/look_shaders.hpp"

#include <classes/Game/EntityModels.hpp>
#include <classes/Game/GunList.hpp>
#include <classes/Game/PlayerModel.hpp>

using glm::vec2;
using glm::vec3;

/* how much two lists of numbers go together: 1 the same, 0 nothing in common */
static float	likeness(const std::vector<float> &a, const std::vector<float> &b)
{
	double ma = 0, mb = 0, ab = 0, aa = 0, bb = 0;

	for (size_t i = 0; i < a.size(); i++)
	{
		ma += a[i] / a.size();
		mb += b[i] / b.size();
	}
	for (size_t i = 0; i < a.size(); i++)
	{
		ab += (a[i] - ma) * (b[i] - mb);
		aa += (a[i] - ma) * (a[i] - ma);
		bb += (b[i] - mb) * (b[i] - mb);
	}
	return (float)(ab / std::sqrt(aa * bb));
}

static const vec2	g_pixel(0.004f, 0), g_line(0, 0.004f);

/* the brightness of a square of 1 block of an image (DIRT_IMAGE or STONE_IMAGE) as it is drawn */
static std::vector<float>	seen(float surface, vec2 corner)
{
	std::vector<float> values;

	for (int y = 0; y < 48; y++)
		for (int x = 0; x < 48; x++)
			values.push_back(look_glsl::surface_texel(surface, corner + vec2(x, y) / 48.0f / 3.0f, g_pixel, g_line).color.g);
	return values;
}

TEST(look_images_have_no_visible_edge)
{
	for (int type = 0; type < SURFACE_COUNT; type++)
	{
		const t_surface	surface = surface_make(type);
		const int		size = SURFACE_SIZE;
		double			inside = 0, border = 0;

		REQUIRE(surface.color.size() == (size_t)size * size * 3 && surface.detail.size() == surface.color.size());
		for (int i = 0; i < size; i++)
		{
			const auto pixel = [&](int x, int y) { return (int)surface.color[(y * size + x) * 3 + 1]; };
			inside += std::abs(pixel(size / 2, i) - pixel(size / 2 - 1, i)) + std::abs(pixel(i, size / 2) - pixel(i, size / 2 - 1));
			border += std::abs(pixel(0, i) - pixel(size - 1, i)) + std::abs(pixel(i, 0) - pixel(i, size - 1));
		}
		test_log("surface %d: step inside %.1f, on the border %.1f", type, inside / size / 2, border / size / 2);
		CHECK_LT(border, inside * 1.5);
	}
}

/* the image itself comes back after 1, 2, 3... of its size: what is drawn must not */
TEST(look_ground_and_stone_never_repeat)
{
	look_glsl::send(t_sun(), t_look(), vec3(0, 10, 0), vec3(0));
	for (float surface : {look_glsl::DIRT_IMAGE, look_glsl::STONE_IMAGE})
	{
		const vec2					start(0.37f, 0.81f);
		const std::vector<float>	here = seen(surface, start);
		float						most = 0;

		CHECK_GT(likeness(here, seen(surface, start)), 0.999);
		for (int x = -6; x <= 6; x++)
			for (int y = -6; y <= 6; y++)
				if (x || y)
					most = std::max(most, likeness(here, seen(surface, start + vec2(x, y))));
		test_log("surface %.0f: at most %.2f like another place", surface, most);
		CHECK_LT(most, 0.6);
	}
}

/* no line where the hexagons meet, near 0 and far from it */
TEST(look_ground_has_no_seam)
{
	look_glsl::send(t_sun(), t_look(), vec3(0, 10, 0), vec3(0));
	for (float far : {0.0f, 3000.0f})
	{
		float	largest = 0;
		vec3	last(0);

		for (int i = 0; i < 20000; i++)
		{
			const vec2	on(far + i * 0.001f, 1.3f + i * 0.0003f);
			const vec3	color = look_glsl::ground_material(on, g_pixel * 3.0f, g_line * 3.0f).color;
			REQUIRE(std::isfinite(color.r) && color.r >= 0 && color.r < 1);
			if (i)
				largest = std::max(largest, glm::length(color - last));
			last = color;
		}
		test_log("from %.0f: largest step in 1/1000 block: %.4f", far, largest);
		CHECK_LT(largest, 0.02);
	}
}

/* look.bricks is the part of the blocks that have joints. The two materials light up to something finite */
TEST(look_bricks_and_stone_blocks)
{
	for (float bricks : {0.0f, 0.5f, 1.0f})
	{
		t_look	look;
		int		with_joints = 0;

		look.bricks = bricks;
		look_glsl::send(t_sun(), look, vec3(0, 10, 0), vec3(0));
		for (int block = 0; block < 400; block++)
		{
			float glossiest = 0, dullest = 1;
			for (int i = 0; i < 64; i++)		// the middle of a brick, or the joint between two
			{
				const vec3 at(block * 3 + 0.5f, i / 64.0f, 1);
				const look_glsl::Material material = look_glsl::stone_material(at, vec3(0, 0, 1), g_pixel, g_line, 0.004f);
				glossiest = std::max(glossiest, material.gloss);
				dullest = std::min(dullest, material.gloss);
				const vec3 color = look_glsl::light_material(material, at, vec3(0, 0, 1));
				REQUIRE(std::isfinite(color.r + color.g + color.b) && color.g >= 0);
				CHECK_NEAR(glm::length(material.normal), 1, 0.001);
			}
			with_joints += dullest < glossiest * 0.5f;
		}
		test_log("bricks %.1f: %d blocks of 400", bricks, with_joints);
		CHECK_NEAR(with_joints / 400.0f, bricks, 0.08);
	}
}

/* clear around the player even when the camera is far above, hidden in the distance */
TEST(look_fog_is_around_the_player)
{
	const t_look look;

	look_glsl::send(t_sun(), look, vec3(0, 150, 0), vec3(0));
	CHECK_LT(look_glsl::fog_amount(vec3(5, 0, 0)), 0.05);
	CHECK_GT(look_glsl::fog_amount(vec3(120, 0, 0)), 0.9);
}

TEST(look_final_image_keeps_the_order_of_the_light)
{
	t_look	look;
	float	last = -1;

	look.grain = 0;
	look_glsl::send(t_sun(), look, vec3(0), vec3(0));
	for (float light = 0; light < 50; light += 0.01f + light * 0.1f)
	{
		const vec3 color = look_glsl::grade(vec3(light), vec2(0.5f), 0.5f);
		REQUIRE(color.r >= last && color.r <= 1);
		last = color.r;
	}
	CHECK_GT(last, 0.95);
	CHECK_LT(look_glsl::grade(vec3(0.2f), vec2(0), 0.5f).r, look_glsl::grade(vec3(0.2f), vec2(0.5f), 0.5f).r);
}

/* ---------------------------------------------------------------- shapes */

/* turned towards the outside, on their feet, and each one inside of its material */
static void	check_model(const char *name, const std::vector<t_entity_vertex> &model, float lowest)
{
	float	bottom = 100;
	int		inside_out = 0;

	REQUIRE(!model.empty() && model.size() % 3 == 0);
	for (size_t i = 0; i < model.size(); i += 3)
	{
		const vec3 side = glm::cross(model[i + 1].pos - model[i].pos, model[i + 2].pos - model[i].pos);
		const glm::ivec2 material(model[i].uv * (float)ATLAS_SIDE);

		for (int k = 0; k < 3; k++)
		{
			const t_entity_vertex &vertex = model[i + k];
			bottom = std::min(bottom, vertex.pos.y);
			inside_out += glm::length(side) > 1e-9f && glm::dot(side, vertex.normal) < 0;
			CHECK_NEAR(glm::length(vertex.normal), 1, 0.001);
			REQUIRE(glm::ivec2(vertex.uv * (float)ATLAS_SIDE) == material);
		}
	}
	test_log("%s: %zu triangles, from y = %.2f", name, model.size() / 3, bottom);
	CHECK_EQ(inside_out, 0);
	CHECK_GT(bottom, lowest);
}

TEST(look_shapes_are_well_made)
{
	check_model("player", player_model(), -0.001f);
	check_model("walker", entity_model(MODEL_WALKER), -0.001f);
	check_model("bomb", entity_model(MODEL_BOMB), -0.001f);
	check_model("bullet", entity_model(MODEL_BULLET), -0.1f);
	for (int gun = 0; gun < GUN_COUNT; gun++)
		check_model(g_guns[gun].info.name, gun_model(gun), -8);
}
