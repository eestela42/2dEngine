/*
The character of the player: its body follows what the player really does.
*/
#include "framework/test.hpp"

#include <classes/Game/PlayerAnimation.hpp>

#include <cmath>

#define DT	(1 / 60.0f)

/* shaders/entity/animation.glsl itself, compiled in C++ with glm in place of OpenGL */
namespace glsl
{
	using namespace glm;

	#define layout(where)	static
	#define in
	#include "../shaders/entity/animation.glsl"
	#undef layout
	#undef in

	/* where a point of the character goes, in pixels of its skin. limb: see the boxes in EntityRenderer.cpp */
	static vec3	place(const t_body &body, vec3 point, float swing, float joint, float part)
	{
		aLimb = vec3(swing, joint * PLAYER_PIXEL, part);
		iPlace = vec4(body.position, body.yaw);
		iAnim = vec4(body.phase, body.swing, 1, 0);
		iPose = vec4(body.right_arm, body.left_arm, body.lean, body.head);
		return animate(point * PLAYER_PIXEL, 1);
	}
}

static glm::vec3	right_hand(const t_body &body)
{
	return glsl::place(body, glm::vec3(-6, 12, 0), -1, 22, 1);
}

/* some frames of a simulation, with its player animated */
static void	play(Simulation &sim, t_player_anim *anim, int frames, const Simulation::Input &input = {})
{
	for (int i = 0; i < frames; i++)
	{
		sim.frame(input);
		player_anim_update(anim, sim.player().GetPosition(), sim.player().GetMovementDirection(),
			sim.player().GetBombsThrown(), DT);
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
	CHECK_NEAR(player_anim_body(&anim).swing, 0, 0.01);

	play(sim, &anim, 60, hold(KEY_MOVE_RIGHTWARD));
	const t_player_anim walk = anim;
	CHECK_NEAR(walk.speed, 6, 0.1);				// 0.1 block per frame
	CHECK_GT(walk.swing, 0.7);
	CHECK_LT(walk.run, 0.05);

	play(sim, &anim, 60, hold(KEY_MOVE_RIGHTWARD, true));
	CHECK_GT(anim.run, 0.95);
	CHECK_GT(anim.swing, walk.swing);
	CHECK_GT(player_anim_body(&anim).lean, player_anim_body(&walk).lean);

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

TEST(player_anim_throws_each_bomb_once)
{
	Simulation			sim(test_params("open_field.conf"));
	t_player_anim		anim = {};
	Simulation::Input	bomb;
	float				highest = 0;

	REQUIRE(sim.waitForChunks());
	play(sim, &anim, 10);
	bomb.press.push_back(KEY_BOMB);
	play(sim, &anim, 1, bomb);
	CHECK_EQ(sim.player().GetBombsThrown(), 1);
	CHECK_GT(anim.throw_time, 0);
	for (int i = 0; i < 27; i++)
	{
		play(sim, &anim, 1);
		highest = std::min(highest, player_anim_body(&anim).right_arm);
	}
	CHECK_LT(highest, -3);						// the hand went over the head
	play(sim, &anim, 5);
	CHECK_EQ(anim.throw_time, 0);
	CHECK_NEAR(player_anim_body(&anim).right_arm, 0, 0.1);
}

/* the foot that carries the body touches the ground, and nothing goes under it */
TEST(player_anim_feet_stay_on_the_ground)
{
	t_player_anim anim = {};

	for (int i = 0; i < 300; i++)
	{
		player_anim_update(&anim, glm::vec3(i * 0.1f, 0, 0), glm::vec3(1, 0, 0), 0, DT);
		const t_body	body = player_anim_body(&anim);
		const float		angle = LIMB_SWING_ANGLE * body.swing * std::sin(body.phase);
		const float		foot = body.position.y + PLAYER_LEG * (1 - std::cos(angle));
		REQUIRE(foot > -0.001f && foot < 0.01f);
	}
}

/* walking, the soles of both feet go forwards and backwards, one after the other */
TEST(player_anim_shader_walks)
{
	t_player_anim	anim = {};
	float			front = 0, back = 0;

	for (int i = 0; i < 120; i++)
	{
		player_anim_update(&anim, glm::vec3(0, 0, i * 0.1f), glm::vec3(0, 0, 1), 0, DT);
		const t_body	body = player_anim_body(&anim);
		const glm::vec3	right = glsl::place(body, glm::vec3(-2, 0, 0), 1, 12, 0) - body.position;
		const glm::vec3	left = glsl::place(body, glm::vec3(2, 0, 0), -1, 12, 0) - body.position;

		front = std::max(front, right.z - left.z);
		back = std::min(back, right.z - left.z);
		REQUIRE(std::min(right.y, left.y) + body.position.y > -0.05f);
		REQUIRE(std::min(right.y, left.y) + body.position.y < 0.05f);
	}
	test_log("right foot from %.2f to %.2f in front of the left one", back, front);
	CHECK_GT(front, 0.6);
	CHECK_LT(back, -0.6);
}

/* the hand goes over the head, then in front of the body, in the direction it looks at */
TEST(player_anim_shader_throws)
{
	t_player_anim	anim = {};
	const glm::vec3	to(1, 0, 0);
	float			highest = 0, furthest = 0;

	player_anim_update(&anim, glm::vec3(0), to, 0, DT);
	CHECK_NEAR(right_hand(player_anim_body(&anim)).y, 12 * PLAYER_PIXEL, 0.05);
	CHECK_GT(right_hand(player_anim_body(&anim)).z, 0.2);		// looking at +x, the right is +z
	for (int i = 0; i < 28; i++)
	{
		player_anim_update(&anim, glm::vec3(0), to, 1, DT);
		const glm::vec3 hand = right_hand(player_anim_body(&anim));
		highest = std::max(highest, hand.y);
		furthest = std::max(furthest, hand.x);
	}
	test_log("hand up to %.2f high, %.2f in front", highest, furthest);
	CHECK_GT(highest, 30 * PLAYER_PIXEL);
	CHECK_GT(furthest, 0.4);
}

/* a freeze, a teleportation or a frame of 0 second do not break it */
TEST(player_anim_survives_bad_frames)
{
	t_player_anim anim = {};

	for (float dt : {0.0f, 0.1f, 0.0f, 1e-6f, 0.1f, DT})
	{
		player_anim_update(&anim, glm::vec3(dt * 1e6f, 0, 0), glm::vec3(0, 0, -1), 0, dt);
		const t_body body = player_anim_body(&anim);
		CHECK(std::isfinite(body.position.y + body.yaw + body.phase + body.swing + body.lean + body.right_arm));
		CHECK_LT(body.swing, 1.5);
	}
}
