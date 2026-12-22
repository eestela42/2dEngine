/*
The guns of the player: the wheel, the magazines, and what the bullets do in the game.
*/
#include "framework/test.hpp"

#include <classes/Game/Guns.hpp>
#include <glm/gtc/matrix_transform.hpp>

/* how many shots go out while the trigger is held */
static int	hold_trigger(t_guns *guns, float seconds, int fps)
{
	t_trigger	trigger = {true, true, false};
	int			shots = 0;

	for (int i = 0; i < (int)(seconds * fps + 0.5f); i++)
	{
		shots += guns_update(guns, &trigger, 1.0f / fps);
		trigger.pressed = false;
	}
	return shots;
}

static t_guns	with_gun(int gun)
{
	t_guns guns;

	guns_init(&guns);
	guns_scroll(&guns, gun);
	guns.wait = 0;
	return guns;
}

TEST(guns_wheel_goes_around)
{
	t_guns guns;

	guns_init(&guns);
	for (int i = 0; i < GUN_COUNT; i++)
	{
		CHECK_EQ(guns.current, i);
		CHECK_EQ(guns.ammo[i], g_guns[i].info.magazine);
		guns_scroll(&guns, 1);
	}
	CHECK_EQ(guns.current, 0);
	guns_scroll(&guns, -1);
	CHECK_EQ(guns.current, GUN_COUNT - 1);
	guns_scroll(&guns, -2 * GUN_COUNT - 1);
	CHECK_EQ(guns.current, GUN_COUNT - 2);
}

TEST(guns_only_automatic_ones_shoot_when_held)
{
	for (int i = 0; i < GUN_COUNT; i++)
	{
		t_guns guns = with_gun(i);
		const int shots = hold_trigger(&guns, 1, 60);
		if (g_guns[i].info.automatic)
			CHECK_GT(shots, 5);
		else
			CHECK_EQ(shots, 1);
	}
}

TEST(guns_fire_rate_does_not_depend_on_the_fps)
{
	const int expected = (int)(2 / g_guns[GUN_RIFLE].info.delay);

	for (int fps : {30, 60, 144, 1000})
	{
		t_guns guns = with_gun(GUN_RIFLE);
		const int shots = hold_trigger(&guns, 2, fps);
		test_log("%d fps: %d shots", fps, shots);
		CHECK_NEAR(shots, expected, 1);
	}
}

TEST(guns_empty_magazine_reloads_alone)
{
	const t_gun_info	*rifle = &g_guns[GUN_RIFLE].info;
	t_guns				guns = with_gun(GUN_RIFLE);
	const float			empty = rifle->magazine * rifle->delay;

	CHECK_EQ(hold_trigger(&guns, empty + rifle->reload * 0.8f, 60), rifle->magazine);
	CHECK_EQ(guns.ammo[GUN_RIFLE], 0);
	CHECK_GT(guns.reload, 0);
	CHECK_GT(hold_trigger(&guns, rifle->reload * 0.4f, 60), 0);
}

TEST(guns_reload_by_hand)
{
	t_guns			guns = with_gun(GUN_PISTOL);
	const t_trigger	reload = {false, false, true};

	guns_update(&guns, &reload, 0.01f);
	CHECK_EQ(guns.reload, 0);						// already full
	hold_trigger(&guns, 0.5f, 60);
	guns_update(&guns, &reload, 0.01f);
	CHECK_GT(guns.reload, 0);

	/* another gun: the reload is lost, not the rounds left */
	guns_scroll(&guns, 1);
	guns_scroll(&guns, -1);
	CHECK_EQ(guns.reload, 0);
	CHECK_EQ(guns.ammo[GUN_PISTOL], g_guns[GUN_PISTOL].info.magazine - 1);

	guns_update(&guns, &reload, 0.01f);
	hold_trigger(&guns, g_guns[GUN_PISTOL].info.reload + 0.1f, 60);
	CHECK_EQ(guns.ammo[GUN_PISTOL], g_guns[GUN_PISTOL].info.magazine);
}

/* a point of the ground, seen by the camera, is found again from its place on the screen */
TEST(guns_mouse_aims_at_what_it_shows)
{
	const glm::mat4	matrix = glm::perspective(glm::radians(45.0f), 1.6f, 0.1f, 16000.0f)
		* glm::lookAt(glm::vec3(3, 20, 18), glm::vec3(0), glm::vec3(0, 1, 0));
	glm::vec3		found;

	for (const glm::vec3 &point : {glm::vec3(0, GUN_HEIGHT, 0), glm::vec3(-6, GUN_HEIGHT, 4), glm::vec3(5, GUN_HEIGHT, -9)})
	{
		const glm::vec4 clip = matrix * glm::vec4(point, 1);
		REQUIRE(aim_point(matrix, glm::vec2(clip) / clip.w, GUN_HEIGHT, &found));
		CHECK_NEAR(glm::length(found - point), 0, 0.01);
	}
	const glm::mat4 up = glm::perspective(glm::radians(45.0f), 1.6f, 0.1f, 16000.0f)
		* glm::lookAt(glm::vec3(0, 5, 0), glm::vec3(5, 9, 0), glm::vec3(0, 1, 0));
	CHECK(!aim_point(up, glm::vec2(0), GUN_HEIGHT, &found));
}

/* ---------------------------------------------------------------- in the game */

TEST(guns_player_shoots_a_walker)
{
	Simulation sim(test_params("open_field.conf", "entity = 8 6"));

	REQUIRE(sim.waitForChunks());
	for (int shot = 0; shot < 3; shot++)			// 3 x 34
	{
		CHECK_EQ(ecs_count(&sim.ecs(), COMP_HEALTH), 1);
		sim.shootAt(sim.entityPositions().at(0));
		CHECK(sim.player().IsAiming());
		sim.frames(24);
	}
	CHECK_EQ(ecs_count(&sim.ecs(), COMP_HEALTH), 0);
	CHECK_EQ(sim.player().GetGuns().ammo[GUN_PISTOL], g_guns[GUN_PISTOL].info.magazine - 3);
	sim.frames(60);
	CHECK(!sim.player().IsAiming());
	CHECK_EQ(sim.entityCount(), 0);
}

TEST(guns_wall_protects_a_walker)
{
	Simulation sim(test_params("open_field.conf", "entity = 8.5 0.5"));

	REQUIRE(sim.waitForChunks());
	for (int z = -3; z <= 3; z++)
		sim.setBlock(4, z, STONE);
	sim.shootAt(glm::vec2(8.5f, 0.5f));
	sim.frames(24);
	CHECK_EQ(sim.ecs().impact_count, 1);
	CHECK(sim.ecs().impacts[0].wall);
	CHECK_NEAR(sim.ecs().impacts[0].pos.x, 4, 0.01);
	CHECK(sim.isBlock(4, 0));						// a bullet does not dig
	CHECK_EQ(ecs_count(&sim.ecs(), COMP_HEALTH), 1);
}

TEST(guns_wheel_and_reload_keys)
{
	Simulation sim(test_params("open_field.conf"));

	REQUIRE(sim.waitForChunks());
	sim.nextGun();
	sim.nextGun();
	CHECK_EQ(sim.player().GetGuns().current, GUN_SHOTGUN);
	sim.frames(20);
	sim.shootAt(glm::vec2(10, 0));
	sim.frames(3);
	CHECK_EQ(sim.entityCount(MODEL_BULLET), g_guns[GUN_SHOTGUN].info.bullets);
	CHECK_EQ(sim.player().GetGuns().ammo[GUN_SHOTGUN], g_guns[GUN_SHOTGUN].info.magazine - 1);
	sim.reload();
	CHECK_GT(sim.player().GetGuns().reload, 0);
	sim.frames(60 * 3);
	CHECK_EQ(sim.player().GetGuns().ammo[GUN_SHOTGUN], g_guns[GUN_SHOTGUN].info.magazine);
}

/* the first image of the bullet is on the muzzle, then it goes down to its own height */
TEST(guns_bullet_is_drawn_from_the_muzzle)
{
	for (int gun = 0; gun < GUN_COUNT; gun++)
	{
		Simulation	sim(test_params("open_field.conf"));
		float		blend;

		REQUIRE(sim.waitForChunks());
		for (int i = 0; i < gun; i++)
			sim.nextGun();
		sim.frames(20);
		sim.shootAt(sim.playerPosition() + glm::vec2(20, 0));
		for (int i = 0; i < 6 && sim.entityCount(MODEL_BULLET) == 0; i++)
			sim.frames(1);				// until the tick that makes it
		const t_snapshot	*snapshot = ecs_read_snapshot(&sim.ecs(), &blend);
		const glm::vec3		muzzle = gun_muzzle(gun, glm::vec2(1, 0));
		int					bullets = 0;

		for (int i = 0; i < snapshot->count; i++)
		{
			if (snapshot->model[i] != MODEL_BULLET)
				continue;
			bullets++;
			CHECK_NEAR(snapshot->prev[i].pos.x - sim.playerPosition().x, muzzle.x, 0.01);
			CHECK_NEAR(snapshot->prev[i].pos.y - sim.playerPosition().y, muzzle.z, 0.01);
			CHECK_NEAR(snapshot->prev[i].height, muzzle.y, 0.01);
			CHECK_NEAR(snapshot->curr[i].height, BULLET_HEIGHT, 0.01);
		}
		CHECK_EQ(bullets, g_guns[gun].info.bullets);
	}
}
