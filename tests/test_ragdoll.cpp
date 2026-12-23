/*
The bodies of the dead walkers: they fall, stay whole, and stay out of the blocks.
*/
#include "framework/test.hpp"

#include <classes/Game/Ragdoll.hpp>
#include <memory>
#include <set>

#define DT	(1 / 60.0f)

/* a ground with a few blocks */
typedef std::set<std::pair<int, int>>	t_blocks;

static t_terrain	terrain_of(t_blocks *blocks)
{
	return {blocks, [](void *) { return 1u; },
		[](void *ctx, int chunk_x, int chunk_y, t_tile_rows *solid) {
			*solid = {};
			for (const auto &block : *(t_blocks *)ctx)
				if (block.first >> 4 == chunk_x && block.second >> 4 == chunk_y)
					solid->row[block.first & 15] |= 1 << (block.second & 15);
			return true;
		},
		[](void *, int, int, const t_tile_rows *) {}};
}

static std::unique_ptr<t_ragdolls, void (*)(t_ragdolls *)>	new_ragdolls(t_blocks *blocks, t_ragdoll_settings settings = {})
{
	return {ragdolls_create(terrain_of(blocks), &settings), ragdolls_free};
}

static t_death	shot_dead(glm::vec2 pos, float yaw, glm::vec2 velocity)
{
	return {pos, yaw, 1.2f, 0.9f, 1, glm::vec3(velocity.x, 1.5f, velocity.y), BULLET_HEIGHT};
}

static float	bone(const t_ragdoll *body, int a, int b)
{
	return glm::distance(body->now[a], body->now[b]);
}

/* shot from every side: it lies down, away from the gun, then stops */
TEST(ragdoll_falls_and_lies_down)
{
	for (int i = 0; i < 24; i++)
	{
		t_blocks	blocks;
		auto		ragdolls = new_ragdolls(&blocks);
		const float	angle = i * 0.26f;
		const glm::vec2	dir(std::cos(angle), std::sin(angle));
		const t_death	death = shot_dead(glm::vec2(0.5f), i * 1.7f, dir * 5.0f);
		int			frames = 0;

		ragdoll_add(ragdolls.get(), &death);
		const t_ragdoll	*body = &ragdolls->list[0];
		CHECK_NEAR(body->now[JOINT_HEAD].y, 30 * WALKER_PIXEL, 0.01);
		const float	arm = bone(body, JOINT_RIGHT_SHOULDER, JOINT_RIGHT_ELBOW), shin = bone(body, JOINT_LEFT_KNEE, JOINT_LEFT_FOOT);
		for (; frames < 60 * 8 && !body->asleep; frames++)
		{
			ragdolls_update(ragdolls.get(), DT);
			for (const glm::vec3 &joint : body->now)
			{
				REQUIRE(std::isfinite(joint.x + joint.y + joint.z));
				REQUIRE(joint.y > 0.03f && joint.y < 2.5f);
			}
			REQUIRE(std::abs(bone(body, JOINT_RIGHT_SHOULDER, JOINT_RIGHT_ELBOW) - arm) < 0.06f);
			REQUIRE(std::abs(bone(body, JOINT_LEFT_KNEE, JOINT_LEFT_FOOT) - shin) < 0.06f);
		}
		const glm::vec3	hips = body->now[JOINT_RIGHT_HIP];
		if (i % 6 == 0)
			test_log("still after %.1f s, head at %.2f, hips moved by %.2f", frames * DT, body->now[JOINT_HEAD].y,
				glm::dot(glm::vec2(hips.x, hips.z) - 0.5f, dir));
		CHECK(body->asleep);
		CHECK_LT(body->now[JOINT_HEAD].y, 0.6);
		CHECK_GT(glm::dot(glm::vec2(hips.x, hips.z) - 0.5f, dir), 0.2);
	}
}

/* the same shot many times. return how far from each other the bodies end, in blocks: hips, then hands from their hips */
static glm::vec2	spread_of(float random)
{
	t_blocks			blocks;
	t_ragdoll_settings	settings;
	settings.random = random;
	auto				ragdolls = new_ragdolls(&blocks, settings);
	const t_death		death = shot_dead(glm::vec2(0.5f), 1, glm::vec2(5, 0));
	glm::vec2			spread(0);

	for (int i = 0; i < 40; i++)
		ragdoll_add(ragdolls.get(), &death);
	for (int i = 0; i < 60 * 8; i++)
		ragdolls_update(ragdolls.get(), DT);
	const glm::vec3 *first = ragdolls->list[0].now;
	for (int i = 0; i < ragdolls->count; i++)
	{
		const glm::vec3 *now = ragdolls->list[i].now;

		CHECK(ragdolls->list[i].asleep);
		CHECK_LT(now[JOINT_HEAD].y, 0.7);
		if (random <= 1)								// still away from the gun, a wild one can do anything
			CHECK_GT(now[JOINT_RIGHT_HIP].x, 0.5);
		spread.x = std::max(spread.x, glm::distance(now[JOINT_RIGHT_HIP], first[JOINT_RIGHT_HIP]));
		spread.y = std::max(spread.y, glm::distance(now[JOINT_LEFT_HAND] - now[JOINT_LEFT_HIP],
			first[JOINT_LEFT_HAND] - first[JOINT_LEFT_HIP]));
	}
	test_log("random %.0f: hips %.2f, hands %.2f", random, spread.x, spread.y);
	return spread;
}

TEST(ragdoll_two_deaths_are_different)
{
	const glm::vec2	same = spread_of(0), normal = spread_of(1), wild = spread_of(2);

	CHECK_EQ(same, glm::vec2(0));
	CHECK_GT(normal.x, 0.5);
	CHECK_GT(normal.y, 0.3);
	CHECK_GT(wild.x, normal.x);
}

/* thrown at a wall, it does not go inside. Thrown up, it can lie on it */
TEST(ragdoll_stays_out_of_the_blocks)
{
	t_blocks	blocks;
	auto		ragdolls = new_ragdolls(&blocks);
	int			on_top = 0;

	for (int z = -4; z <= 5; z++)
		for (int x = 3; x <= 5; x++)
			blocks.insert({x, z});
	for (int i = 0; i < 60; i++)
	{
		t_death death = shot_dead(glm::vec2(1.5f, 0.5f), i, glm::vec2(9, i % 7 - 3));
		death.velocity.y = i % 10;
		death.hit = i % 2 * BULLET_HEIGHT;
		ragdoll_add(ragdolls.get(), &death);
	}
	for (int frame = 0; frame < 60 * 6; frame++)
	{
		ragdolls_update(ragdolls.get(), DT);
		for (int i = 0; i < ragdolls->count; i++)
			for (const glm::vec3 &joint : ragdolls->list[i].now)
				REQUIRE(joint.y > 0.99f || !blocks.count({(int)std::floor(joint.x), (int)std::floor(joint.z)}));
	}
	for (int i = 0; i < ragdolls->count; i++)
		on_top += ragdolls->list[i].now[JOINT_RIGHT_HIP].y > 1;
	test_log("%d bodies of %d on the wall", on_top, ragdolls->count);
	CHECK_GT(on_top, 0);
	CHECK_LT(on_top, 60);
}

/* the block under a body is destroyed: it must not stay in the air */
TEST(ragdoll_falls_when_its_block_is_gone)
{
	static uint32_t		version = 1;
	t_blocks			blocks;
	t_terrain			terrain = terrain_of(&blocks);
	t_ragdoll_settings	settings;

	terrain.version = [](void *) { return version; };
	for (int x = -3; x <= 3; x++)
		for (int z = -3; z <= 3; z++)
			blocks.insert({x, z});
	std::unique_ptr<t_ragdolls, void (*)(t_ragdolls *)>	ragdolls(ragdolls_create(terrain, &settings), ragdolls_free);
	const t_death	death = shot_dead(glm::vec2(0.5f), 1, glm::vec2(0));

	ragdoll_add(ragdolls.get(), &death);
	t_ragdoll *body = &ragdolls->list[0];
	for (int i = 0; i < JOINT_COUNT; i++)
	{
		body->now[i].y += 1;
		body->before[i].y += 1;
	}
	for (int i = 0; i < 60 * 5; i++)
		ragdolls_update(ragdolls.get(), DT);
	REQUIRE(body->asleep);
	CHECK_GT(body->now[JOINT_LEFT_HIP].y, 1);
	blocks.clear();
	version++;
	for (int i = 0; i < 60 * 3; i++)
		ragdolls_update(ragdolls.get(), DT);
	CHECK_LT(body->now[JOINT_LEFT_HIP].y, 0.5);
}

/* a bomb throws the bodies that are already on the ground, in its disc and in its cross */
TEST(ragdoll_is_thrown_by_a_bomb)
{
	t_blocks			blocks;
	auto				ragdolls = new_ragdolls(&blocks);
	const t_explosion	bomb = {glm::vec2(0.5f), {3.5f, 8, 3}, 12};
	const glm::vec2		places[3] = {{2, 1.5f}, {7.5f, 0.5f}, {7.5f, 7.5f}};
	glm::vec3			before[3];
	float				highest[3] = {};

	for (const glm::vec2 &place : places)
	{
		const t_death death = shot_dead(place, 1, glm::vec2(0));
		ragdoll_add(ragdolls.get(), &death);
	}
	for (int i = 0; i < 60 * 6; i++)
		ragdolls_update(ragdolls.get(), DT);
	for (int i = 0; i < 3; i++)
		before[i] = ragdolls->list[i].now[JOINT_LEFT_HIP];
	ragdolls_blast(ragdolls.get(), &bomb);
	for (int frame = 0; frame < 60 * 3; frame++)
	{
		ragdolls_update(ragdolls.get(), DT);
		for (int i = 0; i < 3; i++)
			highest[i] = std::max(highest[i], ragdolls->list[i].now[JOINT_LEFT_HIP].y);
	}
	for (int i = 0; i < 3; i++)
		test_log("%.1f %.1f: %.2f high, moved by %.2f", places[i].x, places[i].y, highest[i],
			glm::distance(ragdolls->list[i].now[JOINT_LEFT_HIP], before[i]));
	CHECK_GT(highest[0], 0.5);
	CHECK_GT(ragdolls->list[1].now[JOINT_LEFT_HIP].x, before[1].x + 0.5f);
	CHECK_EQ(ragdolls->list[2].now[JOINT_LEFT_HIP], before[2]);			// not in the corner
}

TEST(ragdoll_the_oldest_leaves_and_they_disappear)
{
	t_blocks			blocks;
	t_ragdoll_settings	settings;

	settings.max = 5;
	settings.seconds = 2;
	auto				ragdolls = new_ragdolls(&blocks, settings);
	const t_death		death = shot_dead(glm::vec2(0), 0, glm::vec2(3, 0));
	t_ragdoll_look		looks[5];
	const t_frustum		all = frustum_from_matrix(glm::scale(glm::mat4(1), glm::vec3(0.001f)));

	for (int i = 0; i < 12; i++)
	{
		ragdoll_add(ragdolls.get(), &death);
		ragdolls_update(ragdolls.get(), DT);
	}
	CHECK_EQ(ragdolls->count, 5);
	for (int i = 0; i < 5; i++)
		CHECK_LT(ragdolls->list[i].age, 5.5 * DT);
	for (int i = 0; i < 60 * 2.5f; i++)
		ragdolls_update(ragdolls.get(), DT);
	REQUIRE(ragdolls_collect(ragdolls.get(), &all, looks) == 5);
	CHECK_GT(looks[0].effect.w, 0.3);				// half gone
	for (int i = 0; i < 60; i++)
		ragdolls_update(ragdolls.get(), DT);
	CHECK_EQ(ragdolls->count, 0);

	settings.max = 0;
	auto none = new_ragdolls(&blocks, settings);
	ragdoll_add(none.get(), &death);
	CHECK_EQ(none->count, 0);
}

/* the first image of the body is the last one of the walker: no jump */
TEST(ragdoll_starts_like_the_walker)
{
	t_blocks		blocks;
	auto			ragdolls = new_ragdolls(&blocks);
	const t_death	death = {glm::vec2(3, -2), 0.8f, 0, 0, 1, glm::vec3(0), 0};
	const t_frustum	all = frustum_from_matrix(glm::scale(glm::mat4(1), glm::vec3(0.001f)));
	t_ragdoll_look	look;
	float			away = 0;

	ragdoll_add(ragdolls.get(), &death);
	std::copy(ragdolls->list[0].now, ragdolls->list[0].now + JOINT_COUNT, ragdolls->list[0].before);
	REQUIRE(ragdolls_collect(ragdolls.get(), &all, &look) == 1);
	for (const t_entity_vertex &vertex : entity_model(MODEL_WALKER))
	{
		const float		s = std::sin(death.yaw), c = std::cos(death.yaw);
		const glm::vec3	alive(3 + c * vertex.pos.x + s * vertex.pos.z, vertex.pos.y, -2 + c * vertex.pos.z - s * vertex.pos.x);
		away = std::max(away, glm::distance(alive, glm::vec3(look.bones[(int)vertex.limb.z] * glm::vec4(vertex.pos, 1))));
	}
	test_log("at most %.3f blocks away", away);
	CHECK_LT(away, 0.03);
}

/* the whole way: a click, a dead walker, a body. No death is missed when snapshots are skipped */
TEST(ragdoll_of_a_walker_shot_in_the_game)
{
	Simulation	sim(test_params("open_field.conf", "walkers.speed = 0 0\nentity = 5 0\nentity = 7 0"));
	t_blocks	blocks;
	auto		ragdolls = new_ragdolls(&blocks);
	float		blend;

	REQUIRE(sim.waitForChunks());
	sim.shootAt(glm::vec2(5, 0));
	sim.frames(3);
	sim.explode();
	sim.frames(60);
	CHECK_GT(sim.ecs().death_count, 0);
	CHECK_EQ(sim.entityCount(), 2 - sim.ecs().death_count);
	ragdolls_follow_ecs(ragdolls.get(), ecs_read_snapshot(&sim.ecs(), &blend));
	ragdolls_follow_ecs(ragdolls.get(), ecs_read_snapshot(&sim.ecs(), &blend));		// once
	CHECK_EQ(ragdolls->count, sim.ecs().death_count);
}
