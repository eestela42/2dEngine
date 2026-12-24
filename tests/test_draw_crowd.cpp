/*
What the GPU does to draw a crowd: its shaders, compiled here in C++. Nobody visible may be missing.
*/
#include "framework/test.hpp"

#include <classes/Game/CrowdPoses.hpp>
#include <classes/Game/EntityModels.hpp>
#include <classes/Game/Look.hpp>
#include <classes/Game/Sun.hpp>

#include <glm/gtc/matrix_transform.hpp>
#include <cmath>
#include <cstring>
#include <memory>
#include <random>

/* shaders/entity/pose.glsl and shaders/entity_cull/view.glsl themselves, with glm in place of OpenGL */
namespace glsl
{
	using namespace glm;
	#define INOUT_VEC4 vec4 &
	#define INOUT_FLOAT float &
	#include "../shaders/entity/pose.glsl"
	#include "../shaders/entity_cull/view.glsl"
}

static_assert(sizeof(glsl::Pose) == sizeof(t_crowd_pose) && sizeof(t_crowd_pose) == 16, "the same in the shader");
static_assert(sizeof(glsl::View) == sizeof(t_entity_view) && sizeof(t_entity_view) == 224, "the same in the shader");

typedef std::uniform_real_distribution<float>	t_range;

static glsl::Placed	placed_at(const t_crowd_pose *before, const t_crowd_pose *now, float blend)
{
	glsl::Pose same[2];

	memcpy(&same[0], before, sizeof(same[0]));
	memcpy(&same[1], now, sizeof(same[1]));
	return glsl::pose_between(same[0], same[1], blend);
}

static glsl::View	shader_view(const t_entity_view *view)
{
	glsl::View same;

	memcpy(&same, view, sizeof(same));
	return same;
}

/* how far apart two angles are, whatever the number of turns */
static float	between(float a, float b)
{
	return std::abs(remainderf(a - b, 2 * (float)M_PI));
}

static t_pose	random_pose(std::mt19937 &random)
{
	t_pose pose;

	pose.height = t_range(0, 3)(random);
	pose.pos = glm::vec2(t_range(-900, 900)(random), t_range(-900, 900)(random));
	pose.yaw = t_range(-9, 9)(random);
	pose.phase = t_range(0, 7)(random);
	pose.swing = t_range(0, 1)(random);
	pose.scale = t_range(0.5f, 2)(random);
	pose.flash = t_range(0, 1)(random);
	pose.raise = 0;
	pose.clothes = (int)t_range(0, 3.99f)(random);
	return pose;
}

TEST(draw_crowd_small_poses_are_exact_enough)
{
	std::mt19937	random(42);

	for (int i = 0; i < 20000; i++)
	{
		const t_pose	a = random_pose(random);
		t_pose			b = random_pose(random);
		b.pos = a.pos + glm::vec2(t_range(-4, 4)(random), t_range(-4, 4)(random));	// a bullet does 3 blocks per tick
		const t_crowd_pose	before = crowd_pose(&a), now = crowd_pose(&b);
		const float			blend = t_range(0, 1)(random);
		const glsl::Placed	placed = placed_at(&before, &now, blend);
		const glm::vec2		pos = glm::mix(a.pos, b.pos, blend);

		CHECK_NEAR(placed.place.x, pos.x, 0.001);
		CHECK_NEAR(placed.place.z, pos.y, 0.001);
		CHECK_NEAR(placed.place.y, glm::mix(a.height, b.height, blend), 0.009);
		CHECK_NEAR(placed.anim.y, glm::mix(a.swing, b.swing, blend), 0.003);
		CHECK_NEAR(placed.anim.z, glm::mix(a.scale, b.scale, blend), 0.009);
		CHECK_NEAR(placed.anim.w, glm::mix(a.flash, b.flash, blend), 0.003);
		/* by the shortest way. Exactly half a turn apart, both ways are right */
		if (between(a.yaw, b.yaw) < 3.14f)
			CHECK_LT(between(placed.place.w, a.yaw + remainderf(b.yaw - a.yaw, 2 * (float)M_PI) * blend), 0.001);
		if (between(a.phase, b.phase) < 3.14f)
			CHECK_LT(between(placed.anim.x, a.phase + remainderf(b.phase - a.phase, 2 * (float)M_PI) * blend), 0.001);
	}
}

/* A simulation on the GPU leaves empty slots, and somebody new takes one: it does not come from where the last one was */
TEST(draw_crowd_empty_slots)
{
	t_pose				a = {}, b = {};
	const t_crowd_pose	nobody = {};

	a.pos = glm::vec2(-50, 3);
	b.pos = glm::vec2(80, 7);
	a.scale = b.scale = 1;
	b.yaw = 1;
	const t_crowd_pose	here = crowd_pose(&a), there = crowd_pose(&b);
	const glsl::Placed	born = placed_at(&nobody, &there, 0.3f), gone = placed_at(&here, &nobody, 0.3f);

	CHECK_NEAR(born.place.x, 80, 0.001);
	CHECK_NEAR(born.place.w, 1, 0.001);
	CHECK_NEAR(born.anim.z, 1, 0.01);
	CHECK_EQ(gone.anim.z, 0);
	CHECK_EQ(placed_at(&nobody, &nobody, 0.3f).anim.z, 0);
}

TEST(draw_crowd_poses_are_sorted_by_model)
{
	std::unique_ptr<t_snapshot>	snapshot(new t_snapshot());
	std::vector<t_crowd_pose>	expected[2];
	std::mt19937				random(7);

	snapshot->count = 40000;
	for (int i = 0; i < snapshot->count; i++)
	{
		snapshot->model[i] = random() % 50 < 48 ? MODEL_WALKER : (int)(random() % MODEL_COUNT);
		snapshot->prev[i] = random_pose(random);
		snapshot->curr[i] = random_pose(random);
	}
	for (int m = 0; m < MODEL_COUNT; m++)
		for (int i = 0; i < snapshot->count; i++)
			if (snapshot->model[i] == m)
			{
				expected[0].push_back(crowd_pose(&snapshot->prev[i], snapshot->model[i] == MODEL_WALKER));
				expected[1].push_back(crowd_pose(&snapshot->curr[i], snapshot->model[i] == MODEL_WALKER));
			}
	for (int threads : {1, 4})
	{
		t_workers					workers = {};
		std::vector<t_crowd_pose>	before(snapshot->count), now(snapshot->count);
		int							first[MODEL_COUNT + 1];

		workers.wanted = threads;
		crowd_poses(&workers, snapshot.get(), before.data(), now.data(), first);
		workers_stop(&workers);
		CHECK_EQ(first[0], 0);
		CHECK_EQ(first[MODEL_COUNT], snapshot->count);
		CHECK_EQ(first[1], (int)std::count(snapshot->model, snapshot->model + snapshot->count, (int)MODEL_WALKER));
		CHECK(memcmp(before.data(), expected[0].data(), before.size() * sizeof(t_crowd_pose)) == 0);
		CHECK(memcmp(now.data(), expected[1].data(), now.size() * sizeof(t_crowd_pose)) == 0);
	}
	/* nobody: nothing to write */
	t_workers	workers = {};
	int			first[MODEL_COUNT + 1];
	snapshot->count = 0;
	crowd_poses(&workers, snapshot.get(), NULL, NULL, first);
	CHECK_EQ(first[MODEL_COUNT], 0);
	workers_stop(&workers);
}

/*** The views ***/

typedef struct s_scene
{
	glm::vec3		camera;
	t_frustum		frustum;
	t_entity_view	view;
	t_sun_map		maps[SUN_MAPS];
	t_entity_view	suns[SUN_MAPS];
	glm::vec3		sun;
}	t_scene;

/* The player is in 0 0. The same as Game::updateCrowd */
static t_scene	look_from(glm::vec3 camera, float fog_density)
{
	const glm::mat4		proj = glm::perspective(glm::radians(45.0f), 1440.0f / 900.0f, 0.1f, 16000.0f);
	const glm::mat4		view = glm::lookAt(camera, glm::vec3(0, 1, 0), glm::vec3(0, 1, 0));
	const t_entity_fog	fog = {camera, glm::vec3(0), fog_density};
	const t_sun			sun;
	t_viewer			viewer;
	t_scene				scene;

	scene.camera = camera;
	scene.frustum = frustum_from_matrix(proj * view);
	scene.view = entity_view_camera(view, proj, &scene.frustum, &fog, 900);
	viewer = {camera, glm::normalize(glm::vec3(0, 1, 0) - camera), viewer_spread(proj), 5, 400};
	sun_maps(&sun, &viewer, 4096, scene.maps);
	scene.sun = sun_direction(&sun);
	for (int i = 0; i < SUN_MAPS; i++)
		scene.suns[i] = entity_view_sun(scene.maps[i].matrix, &scene.maps[i].frustum, &fog, scene.sun, scene.maps[i].pixel);
	return scene;
}

TEST(draw_crowd_sees_the_same_as_the_frustum)
{
	const t_scene		scene = look_from(glm::vec3(3, 12, 20), 0);
	const glsl::View	view = shader_view(&scene.view);
	std::mt19937		random(42);
	int					seen = 0;

	for (int i = 0; i < 20000; i++)
	{
		const glm::vec3	center(t_range(-60, 60)(random), 0.8f, t_range(-60, 60)(random));
		const bool		expected = frustum_sees_sphere(&scene.frustum, center, 1);

		CHECK_EQ(glsl::view_detail(view, center, 1, 1.5f) != glsl::NOT_SEEN, expected);
		seen += expected;
	}
	CHECK_GT(seen, 1000);
	CHECK_LT(seen, 19000);
}

TEST(draw_crowd_detail_follows_the_size_on_the_screen)
{
	const t_scene		scene = look_from(glm::vec3(0, 5, 30), 0);
	const glsl::View	view = shader_view(&scene.view);
	const glm::mat4		matrix = scene.view.matrix;
	int					before = DETAIL_FULL, changes = 0;

	/* away from the camera */
	for (float z = 20; z > -800; z -= 1)
	{
		const int		detail = glsl::view_detail(view, glm::vec3(0, 0.7f, z), 1, 1.5f);
		const glm::vec4	feet = matrix * glm::vec4(0, 0, z, 1), head = matrix * glm::vec4(0, 1.5f, z, 1);
		const float		pixels = (head.y / head.w - feet.y / feet.w) * 450;

		REQUIRE(detail != glsl::NOT_SEEN);
		CHECK_LE(before, detail);
		changes += before != detail;
		before = detail;
		if (pixels > 45)
			CHECK_EQ(detail, (int)DETAIL_FULL);
		if (pixels > 16)
			CHECK_NE(detail, (int)DETAIL_IMPOSTOR);
		if (pixels < 12)
			CHECK_EQ(detail, (int)DETAIL_IMPOSTOR);
	}
	CHECK_EQ(changes, 2);

	/* in a shadow map, the distance does not count */
	for (int i = 0; i < SUN_MAPS; i++)
	{
		const glsl::View	sun = shader_view(&scene.suns[i]);
		const float			pixels = 1.5f / scene.maps[i].pixel;

		CHECK_NEAR(sun.pixels * 1.5f, pixels, 0.01);
		for (float z : {0.0f, -10.0f})
		{
			const int detail = glsl::view_detail(sun, glm::vec3(0, 0.7f, z), 1, 1.5f);
			if (detail != glsl::NOT_SEEN)
				CHECK_EQ(detail, pixels >= sun.full ? DETAIL_FULL : pixels >= sun.simple ? DETAIL_SIMPLE : DETAIL_IMPOSTOR);
		}
	}
}

/* Not drawn because of the fog: it has to be nearly all of its color */
TEST(draw_crowd_only_the_fog_hides)
{
	const t_look		look;
	const t_scene		scene = look_from(glm::vec3(0, 10, 40), look.fog_density);
	const glsl::View	view = shader_view(&scene.view);
	const glsl::View	clear = [&]() { const t_scene s = look_from(scene.camera, 0); return shader_view(&s.view); }();
	int					hidden = 0;

	for (float z = 0; z > -600; z -= 1)
	{
		const glm::vec3	center(0, 0.7f, z);
		const float		far = std::min(glm::distance(center, scene.camera), glm::length(center)) * look.fog_density;

		REQUIRE(glsl::view_detail(clear, center, 1, 1.5f) != glsl::NOT_SEEN);
		if (glsl::view_detail(view, center, 1, 1.5f) != glsl::NOT_SEEN)
			continue;
		hidden++;
		CHECK_GT(1 - std::exp(-far * far), 0.999);
	}
	CHECK_GT(hidden, 300);

	/* the camera is far in the fog: somebody hidden could be in front of the player, who is not */
	const t_scene		away = look_from(glm::vec3(0, 300, 300), look.fog_density);
	CHECK(glsl::view_detail(shader_view(&away.view), glm::vec3(0, 0.7f, 140), 1, 1.5f) != glsl::NOT_SEEN);
}

/*
Every visible point of the ground where a walker casts its shadow must find this walker in the map it reads:
the first one that holds the point (sun.glsl).
*/
TEST(draw_crowd_no_shadow_is_missing)
{
	std::mt19937	random(3);
	int				skipped = 0, checked = 0;

	for (const glm::vec3 camera : {glm::vec3(0, 8, 9), glm::vec3(0, 3, 11), glm::vec3(30, 100, 150)})
	{
		const t_scene	scene = look_from(camera, 0);
		const glm::mat4	screen = scene.view.matrix;
		glsl::View		view = shader_view(&scene.view), suns[SUN_MAPS];

		for (int i = 0; i < SUN_MAPS; i++)
			suns[i] = shader_view(&scene.suns[i]);
		for (int n = 0; n < 20000; n++)
		{
			const float		wide = n % 2 ? 40 : 300;
			const glm::vec3	center(t_range(-wide, wide)(random), 0.75f, t_range(-wide, wide)(random));
			bool			drawn[SUN_MAPS] = {};
			bool			shadow = glsl::shadow_seen(view, center, 0.8f, scene.sun);

			/* the loop of shaders/entity_cull */
			for (int i = 0; i < SUN_MAPS && shadow; i++)
			{
				if (glsl::view_detail(suns[i], center, 0.8f, 1.5f) == glsl::NOT_SEEN)
					continue;
				drawn[i] = true;
				shadow = !glsl::shadow_inside(suns[i], center, 0.8f, scene.sun);
			}
			skipped += !drawn[0] || !drawn[1] || !drawn[2] || !drawn[3];

			for (int p = 0; p < 8; p++)
			{
				/* a point of the walker, then where its shadow is */
				const glm::vec3	from = center + glm::vec3(t_range(-0.4f, 0.4f)(random), t_range(-0.7f, 0.7f)(random), 0);
				const glm::vec3	ground = from - scene.sun * (from.y / scene.sun.y);
				const glm::vec4	pixel = screen * glm::vec4(ground, 1);

				if (std::max(std::abs(pixel.x), std::abs(pixel.y)) > pixel.w || pixel.w < 0.1f)
					continue;
				for (int i = 0; i < SUN_MAPS; i++)
				{
					const glm::vec3 map = glm::vec3(scene.maps[i].matrix * glm::vec4(ground, 1));
					if (std::max(std::abs(map.x), std::abs(map.y)) > 1 - 4.0f / 4096 || map.z > 1)
						continue;
					checked++;
					REQUIRE(drawn[i]);
					break;
				}
			}
		}
	}
	test_log("%d shadows checked, %d walkers not in every map", checked, skipped);
	CHECK_GT(checked, 1000);
	CHECK_GT(skipped, 1000);
}

/* From far, the boxes take the same place as the model, with a lot less to compute */
TEST(draw_crowd_simple_models)
{
	for (int m = 0; m < MODEL_COUNT; m++)
	{
		const std::vector<t_entity_vertex>	models[2] = {entity_model(m), entity_model_simple(m)};
		glm::vec3							low[2], high[2];

		for (int i = 0; i < 2; i++)
		{
			low[i] = glm::vec3(1e9f);
			high[i] = glm::vec3(-1e9f);
			for (const t_entity_vertex &vertex : models[i])
			{
				low[i] = glm::min(low[i], vertex.pos);
				high[i] = glm::max(high[i], vertex.pos);
				CHECK_NEAR(glm::length(vertex.normal), 1, 0.001);
			}
		}
		CHECK_LT(glm::length(low[0] - low[1]), 0.06);
		CHECK_LT(glm::length(high[0] - high[1]), 0.06);
		CHECK_LE(models[1].size(), models[0].size());
		if (m != MODEL_BULLET)				// it already was a box
			CHECK_LT(models[1].size() * 4, models[0].size());
	}
}

/* The place of a body in a pose is where the others have their light and their arms */
TEST(draw_crowd_bodies)
{
	using namespace glsl;
	Pose		pose = {glm::vec2(3, 4), 0, glm::packUnorm4x8(glm::vec4(0.5f, (1.5f + 1) / 4, 0.25f, 1))};
	Placed		placed = pose_between(pose, pose, 1);
	float		raise = split_raise(placed.place, 1);
	const float	lean = split_lean(placed.place, placed.anim, raise, 1);

	CHECK_NEAR(placed.place.y, 1.5, 0.02);
	CHECK_NEAR(lean, M_PI / 2, 0.02);
	CHECK_EQ(placed.anim.w, 0.0f);
	CHECK_EQ(raise, 0.0f);
	/* a walker is not changed */
	placed = pose_between(pose, pose, 1);
	raise = split_raise(placed.place, 1);
	CHECK_EQ(split_lean(placed.place, placed.anim, raise, 0), 0.0f);
	CHECK_EQ(placed.place.y, 0.0f);
	CHECK_EQ(raise, 2.0f);
	CHECK_NEAR(placed.anim.w, 0.625, 0.01);
}

/* As FLASH_STAGGER on both sides: it leans until the last tick, and who burns does not */
TEST(draw_crowd_stagger)
{
	CHECK_NEAR(glsl::stagger_lean(1), -glsl::STAGGER_ANGLE, 0.0001);
	CHECK_EQ(glsl::stagger_lean(FLASH_STAGGER), 0.0f);
	CHECK_EQ(glsl::stagger_lean(FLASH_FIRE), 0.0f);
}

/* From a leap to the arms of an attack, to a walker that is in the ground: one number says all of it */
TEST(draw_crowd_rise)
{
	for (float wanted : {-1.0f, -0.5f, 0.0f, 0.5f, 1.0f, 1.25f, 2.0f})
	{
		t_pose				pose = t_pose();
		pose.scale = 1.5f;
		pose.raise = wanted;
		const t_crowd_pose	small = crowd_pose(&pose, true);
		glsl::Placed		placed = placed_at(&small, &small, 1);
		float				raise = glsl::split_raise(placed.place, 1);

		glsl::split_lean(placed.place, placed.anim, raise, 0);
		glsl::split_rise(placed.place, raise, placed.anim.z);
		CHECK_NEAR(raise, wanted < 0 ? -wanted * glsl::LEAP_ARMS : std::min(wanted, 1.0f), 0.007);
		CHECK_NEAR(placed.place.y, (std::max(-wanted, 0.0f) * glsl::LEAP_HEIGHT - std::max(wanted - 1, 0.0f) * 2) * 1.5f, 0.02);
	}
}
