/*
The character of the player: its body follows what the player really does.
*/
#include "framework/test.hpp"

#include <classes/Game/PlayerAnimation.hpp>

#include <algorithm>
#include <cmath>

#define DT	(1 / 60.0f)

/* shaders/player/bones.glsl itself, compiled in C++ with glm in place of OpenGL */
namespace glsl
{
	using namespace glm;

	#define layout(where)	static
	#define in
	#define uniform			static
	#include "../shaders/player/bones.glsl"
	#undef layout
	#undef in
	#undef uniform
	static_assert(BONES == BONE_COUNT, "BONES in bones.glsl");
}

/* where a point of a bone goes in the world. point: in pixels, like the parts of PlayerModel.cpp */
static glm::vec3	place(const t_body &body, int bone, glm::vec3 point)
{
	std::copy(body.bones, body.bones + BONE_COUNT, glsl::bones);
	glsl::aLimb = glm::vec3(0, 0, bone);
	return glsl::on_bone(point, 1);
}

/* the end of the arm: the middle of the glove */
static glm::vec3	hand(const t_body &body, int side)
{
	const int forearm = side == SIDE_LEFT ? BONE_LEFT_FOREARM : BONE_RIGHT_FOREARM;

	return place(body, forearm, g_joints[forearm] - glm::vec3(0, ARM_LENGTH, 0));
}

/* 180: straight */
static float	elbow_angle(const t_body &body, int side)
{
	const int		arm = side == SIDE_LEFT ? BONE_LEFT_ARM : BONE_RIGHT_ARM;
	const glm::vec3	elbow = place(body, arm + 1, g_joints[arm + 1]);
	const glm::vec3	up = place(body, arm, g_joints[arm]) - elbow, down = hand(body, side) - elbow;

	return glm::degrees(std::acos(glm::clamp(glm::dot(glm::normalize(up), glm::normalize(down)), -1.0f, 1.0f)));
}

static t_body	body_of(const t_player_anim &anim)
{
	t_body body;

	player_anim_body(&anim, &body);
	return body;
}

/* some frames of a simulation, with its player animated */
static void	play(Simulation &sim, t_player_anim *anim, int frames, const Simulation::Input &input = {})
{
	for (int i = 0; i < frames; i++)
	{
		sim.frame(input);
		player_anim_update(anim, sim.player().GetPosition(), sim.player().GetMovementDirection(),
			sim.player().GetBombsPlaced(), DT);
	}
}

static Simulation::Input	hold(int key, bool sprint = false)
{
	Simulation::Input input;

	input.hold.push_back(key);
	if (sprint)
		input.hold.push_back(KEY_SPRINT);
	return input;
}

TEST(player_anim_stands_walks_runs_and_stops)
{
	Simulation		sim(test_params("open_field.conf"));
	t_player_anim	anim = {};

	REQUIRE(sim.waitForChunks());
	play(sim, &anim, 30);
	CHECK_NEAR(anim.swing, 0, 0.01);

	play(sim, &anim, 60, hold(KEY_MOVE_RIGHTWARD));
	const t_player_anim walk = anim;
	CHECK_NEAR(walk.speed, 6, 0.1);				// 0.1 block per frame
	CHECK_GT(walk.swing, 0.7);
	CHECK_LT(walk.run, 0.05);

	play(sim, &anim, 60, hold(KEY_MOVE_RIGHTWARD, true));
	CHECK_GT(anim.run, 0.95);
	CHECK_GT(anim.swing, walk.swing);
	CHECK_GT(body_of(anim).stance.lean, body_of(walk).stance.lean);

	play(sim, &anim, 60);
	CHECK_NEAR(anim.swing, 0, 0.02);
	CHECK_NEAR(anim.run, 0, 0.02);
}

TEST(player_anim_does_not_walk_against_a_wall)
{
	Simulation		sim(test_params("open_field.conf"));
	t_player_anim	anim = {};

	REQUIRE(sim.waitForChunks());
	for (int z = -3; z <= 3; z++)
		sim.setBlock(2, z, STONE);
	play(sim, &anim, 90, hold(KEY_MOVE_RIGHTWARD));
	CHECK_LT(sim.playerPosition().x, 2);
	CHECK_NEAR(anim.swing, 0, 0.05);
	CHECK_NEAR(anim.yaw, M_PI_2, 0.05);			// but it looks at it
}

/* a quarter turn, and never the long way around */
TEST(player_anim_turns_by_the_shortest_way)
{
	t_player_anim	anim = {};
	const auto		direction = [](float yaw) { return glm::vec3(std::sin(yaw), 0, std::cos(yaw)); };

	player_anim_update(&anim, glm::vec3(0), direction(3), 0, DT);
	CHECK_NEAR(anim.yaw, 3, 0.001);
	for (int i = 0; i < 60; i++)
	{
		player_anim_update(&anim, glm::vec3(0), direction(-3), 0, DT);
		REQUIRE(std::abs(anim.yaw) > 2.9);		// through pi, not through 0
	}
	CHECK_NEAR(anim.yaw, -3, 0.01);
}

TEST(player_anim_puts_each_bomb_down_once)
{
	Simulation			sim(test_params("open_field.conf"));
	t_player_anim		anim = {};
	Simulation::Input	bomb;
	float				bent = 0;

	REQUIRE(sim.waitForChunks());
	play(sim, &anim, 10);
	bomb.press.push_back(KEY_BOMB);
	play(sim, &anim, 1, bomb);
	CHECK_EQ(sim.player().GetBombsPlaced(), 1);
	CHECK_GT(anim.place_time, 0);
	for (int i = 0; i < 27; i++)
	{
		play(sim, &anim, 1);
		bent = std::max(bent, body_of(anim).stance.lean);
	}
	CHECK_GT(bent, 0.45);
	play(sim, &anim, 5);
	CHECK_EQ(anim.place_time, 0);
	CHECK_NEAR(body_of(anim).stance.lean, 0, 0.01);
}

/* walking, the soles go forwards and backwards one after the other, on the ground and never under it */
TEST(player_anim_walks_on_the_ground)
{
	for (float step : {0.0f, 0.02f, 0.1f, 0.6f})
	{
		t_player_anim	anim = {};
		float			front = 0, back = 0, lowest = 10, highest = -10;

		for (int i = 0; i < 180; i++)
		{
			player_anim_update(&anim, glm::vec3(0, 0, i * step), glm::vec3(0, 0, 1), 0, DT);
			if (i < 60)
				continue;
			const t_body	body = body_of(anim);
			float			sole = 10;

			for (int foot : {BONE_RIGHT_FOOT, BONE_LEFT_FOOT})
				for (float z : {-1.9f, 3.7f})
					sole = std::min(sole, place(body, foot, glm::vec3(g_joints[foot].x, 0, z)).y);
			lowest = std::min(lowest, sole);
			highest = std::max(highest, sole);
			const float apart = place(body, BONE_RIGHT_FOOT, g_joints[BONE_RIGHT_FOOT]).z
				- place(body, BONE_LEFT_FOOT, g_joints[BONE_LEFT_FOOT]).z;
			front = std::max(front, apart);
			back = std::min(back, apart);
		}
		test_log("%.2f per frame: right foot from %.2f to %.2f, soles from %.3f to %.3f", step, back, front, lowest, highest);
		CHECK_GT(lowest, -0.01);
		CHECK_LT(highest, step > 0.5f ? 0.25 : 0.03);		// running, it jumps
		CHECK_NEAR(front, -back, 0.05);
		if (step >= 0.1f)
			CHECK_GT(front, 0.5);
	}
}

/* it looks at +x but goes to its right: the legs too */
TEST(player_anim_legs_follow_the_way)
{
	t_player_anim	anim = {};
	float			sideways = 0, forwards = 0;

	for (int i = 0; i < 120; i++)
	{
		player_anim_update(&anim, glm::vec3(0, 0, i * 0.1f), glm::vec3(1, 0, 0), 0, DT);
		if (i < 60)
			continue;
		const t_body	body = body_of(anim);
		const glm::vec3	apart = place(body, BONE_RIGHT_FOOT, glm::vec3(0)) - place(body, BONE_LEFT_FOOT, glm::vec3(0));
		sideways = std::max(sideways, std::abs(apart.z));
		forwards = std::max(forwards, std::abs(apart.x));
	}
	CHECK_GT(sideways, 0.4);
	CHECK_LT(forwards, 0.2);
}

/* with or without a gun, the left hand goes to the ground in front of the feet, and the knees bend */
TEST(player_anim_puts_the_bomb_on_the_ground)
{
	for (bool armed : {false, true})
	{
		t_player_anim	anim = {};
		t_guns			guns;
		glm::vec3		lowest(10);

		guns_init(&guns);
		for (int i = 0; i < 88; i++)
		{
			player_anim_update(&anim, glm::vec3(0), glm::vec3(1, 0, 0), i >= 60, DT);
			if (armed)
				player_anim_guns(&anim, &guns, false, DT);
			const glm::vec3 left = hand(body_of(anim), SIDE_LEFT);
			if (left.y < lowest.y)
				lowest = left;
		}
		test_log("hand down to %.2f, %.2f in front", lowest.y, lowest.x);
		CHECK_LT(lowest.y, 0.25);
		CHECK_GT(lowest.x, 0.3);
	}
}

/* a freeze, a teleportation or a frame of 0 second do not break it */
TEST(player_anim_survives_bad_frames)
{
	t_player_anim	anim = {};
	t_guns			guns;

	guns_init(&guns);
	for (float dt : {0.0f, 0.1f, 0.0f, 1e-6f, 0.1f, DT})
	{
		player_anim_update(&anim, glm::vec3(dt * 1e6f, 0, 0), glm::vec3(0, 0, -1), 0, dt);
		player_anim_guns(&anim, &guns, true, dt);
		const t_body body = body_of(anim);
		for (const glm::mat4 &bone : body.bones)
			for (int i = 0; i < 16; i++)
				CHECK(std::isfinite(bone[i / 4][i % 4]));
		CHECK_LT(anim.swing, 1.5);
	}
}

/* ---------------------------------------------------------------- guns */

/*
What a new gun has to respect. A hand too far from its anchor: bring hold closer to the player, bring left_hand
closer to right_hand, or turn the chest more (twist).
*/
TEST(player_gun_hands_are_on_the_anchors)
{
	for (float step : {0.0f, 0.1f, 0.6f})
		for (int gun = 0; gun < GUN_COUNT; gun++)
			for (bool aiming : {false, true})
			{
				const t_gun_shape	*shape = &g_guns[gun].shape;
				t_player_anim		anim = {};
				t_guns				guns;
				float				right = 0, left = 0;

				guns_init(&guns);
				guns_scroll(&guns, gun);
				for (int i = 0; i < 180; i++)
				{
					player_anim_update(&anim, glm::vec3(i * step, 0, 0), glm::vec3(1, 0, 0), 0, DT);
					player_anim_guns(&anim, &guns, aiming, DT);
					if (i < 90)
						continue;
					const t_body body = body_of(anim);
					REQUIRE(body.gun == gun);
					right = std::max(right, glm::distance(hand(body, SIDE_RIGHT), place(body, BONE_GUN, shape->right_hand)));
					left = std::max(left, glm::distance(hand(body, SIDE_LEFT), place(body, BONE_GUN, shape->left_hand)));
				}
				test_log("%s %s, %.1f per frame: right hand at %.3f, left at %.3f, elbows %.0f and %.0f",
					g_guns[gun].info.name, aiming ? "aims" : "low", step, right, left,
					elbow_angle(body_of(anim), SIDE_RIGHT), elbow_angle(body_of(anim), SIDE_LEFT));
				CHECK_LT(right, 0.02);
				CHECK_LT(left, 0.02);
			}
}

/* standing, walking and running: the gun is level, and the shot is drawn from its muzzle */
TEST(player_gun_shoots_from_its_muzzle)
{
	for (float step : {0.0f, 0.1f, 0.6f})
		for (int gun = 0; gun < GUN_COUNT; gun++)
			for (const glm::vec2 &direction : {glm::vec2(1, 0), glm::vec2(0.6f, -0.8f)})
			{
				const t_gun_shape	*shape = &g_guns[gun].shape;
				t_player_anim		anim = {};
				t_guns				guns;
				t_body				body = {};
				float				away = 0;

				guns_init(&guns);
				guns_scroll(&guns, gun);
				/* the first shot too, when the gun was low and the player looked elsewhere */
				for (int i = 0; i < 120; i++)
				{
					const bool		shoots = i >= 60;
					const glm::vec3	position(i * step, 0, 0);

					guns.shots += i % 20 == 0 && shoots;
					player_anim_update(&anim, position, shoots ? glm::vec3(direction.x, 0, direction.y) : glm::vec3(0, 0, 1), 0, DT);
					player_anim_guns(&anim, &guns, shoots, DT);
					if (i % 20 || !shoots)
						continue;
					const t_shot shot = guns_shot(&guns, glm::vec2(position.x, position.z), direction);
					body = body_of(anim);
					away = std::max(away, glm::distance(position + shot.muzzle, body.muzzle));
					CHECK_NEAR(glm::distance(body.muzzle, place(body, BONE_GUN, shape->muzzle)), 0, 0.001);
				}
				for (int i = 0; i < 60; i++)
					player_anim_guns(&anim, &guns, true, DT);
				body = body_of(anim);
				const glm::vec3 barrel = place(body, BONE_GUN, glm::vec3(0, 0, 10)) - place(body, BONE_GUN, glm::vec3(0));
				test_log("%s, %.1f per frame: bullet at %.3f from the muzzle", g_guns[gun].info.name, step, away);
				CHECK_LT(away, 0.35);
				CHECK_NEAR(barrel.y, 0, 0.01);
				CHECK_GT(glm::dot(glm::normalize(glm::vec2(barrel.x, barrel.z)), direction), 0.99);
			}
}

TEST(player_gun_recoils_and_reloads)
{
	t_player_anim	anim = {};
	t_guns			guns;
	const auto		frames = [&](int count, bool aiming) {
		for (int i = 0; i < count; i++)
		{
			player_anim_update(&anim, glm::vec3(0), glm::vec3(1, 0, 0), 0, DT);
			player_anim_guns(&anim, &guns, aiming, DT);
		}
		return body_of(anim);
	};

	guns_init(&guns);
	CHECK_EQ(body_of(anim).gun, -1);
	const glm::vec3 aiming = frames(60, true).muzzle;
	guns.shots++;
	const glm::vec3 kick = frames(1, true).muzzle;
	CHECK_GT(kick.y, aiming.y + 0.01);					// up and back
	CHECK_LT(kick.x, aiming.x - 0.03);
	CHECK_NEAR(glm::distance(frames(60, true).muzzle, aiming), 0, 0.01);

	/* in the middle of a reload, the gun is low and the left hand is at the belt */
	guns.reload = guns.info[guns.current].reload / 2;
	const t_body reload = frames(60, true);
	CHECK_NEAR(anim.reload, 0.5, 0.01);
	CHECK_LT(reload.muzzle.y, aiming.y - 0.15);
	CHECK_NEAR(hand(reload, SIDE_LEFT).y, 12 * PLAYER_PIXEL, 0.1);

	/* it never goes through the ground */
	guns.reload = 0;
	CHECK_GT(frames(60, false).muzzle.y, 0.3);
}
