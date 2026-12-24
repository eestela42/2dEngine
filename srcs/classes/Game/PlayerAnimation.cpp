#include <classes/Game/PlayerAnimation.hpp>

#include <algorithm>
#include <cmath>
#include <glm/gtc/matrix_transform.hpp>

#define PLACE_SECONDS	0.45f
#define MAX_SPEED		300.0f		// faster is a teleportation

/*
Go towards a value, at the same pace whatever the fps. pace: the distance left is divided by e, pace times
per second. 5: slow, 30: nearly at once.
*/
static float	approach(float value, float target, float pace, float dt)
{
	return target + (value - target) * std::exp(-pace * dt);
}

void	player_anim_update(t_player_anim *anim, glm::vec3 position, glm::vec3 direction, int bombs, float dt)
{
	const float	target_yaw = std::atan2(direction.x, direction.z);

	if (!anim->started)
	{
		*anim = t_player_anim();
		anim->started = true;
		anim->position = position;
		anim->bombs = bombs;
		anim->yaw = target_yaw;
		anim->way = glm::vec2(0, 1);
	}
	anim->target_yaw = target_yaw;
	if (dt <= 0)
		return;

	const glm::vec3	moved = position - anim->position;
	float			speed = glm::length(moved) / dt;
	if (speed > MAX_SPEED)
		speed = 0;
	anim->position = position;
	anim->time += dt;
	anim->speed = approach(anim->speed, speed, 15, dt);
	anim->run = approach(anim->run, glm::smoothstep(10.0f, 25.0f, anim->speed), 10, dt);

	/* below 3 blocks per second the steps get smaller, above they get longer and faster */
	const float	moving = std::min(1.0f, anim->speed / 3);
	anim->swing = approach(anim->swing, moving * glm::mix(0.8f, 1.35f, anim->run), 12, dt);
	anim->phase = std::fmod(anim->phase + moving * glm::mix(10.0f, 16.0f, anim->run) * dt, 2 * (float)M_PI);

	/* by the shortest way around the circle */
	const float	turn = std::remainder(target_yaw - anim->yaw, 2 * (float)M_PI);
	anim->yaw = std::remainder(anim->yaw + turn * (1 - std::exp(-14 * dt)), 2 * (float)M_PI);

	anim->place_time = std::max(0.0f, anim->place_time - dt);
	if (bombs != anim->bombs)
		anim->place_time = PLACE_SECONDS;
	anim->bombs = bombs;

	/* walking backwards or to the side while it aims elsewhere, the legs go that way */
	if (speed > 0.1f)
	{
		const float		s = std::sin(anim->yaw), c = std::cos(anim->yaw);
		const glm::vec2	way = glm::vec2(c * moved.x - s * moved.z, s * moved.x + c * moved.z) / (speed * dt);
		anim->way += (way - anim->way) * (1 - std::exp(-12 * dt));
	}
}

void	player_anim_guns(t_player_anim *anim, const t_guns *guns, bool aiming, float dt)
{
	const t_gun_info	*gun = &guns->info[guns->current];
	const bool			shot = anim->armed && guns->shots != anim->shots;

	anim->aim = approach(anim->aim, aiming && guns->reload <= 0 ? 1 : 0, aiming ? 30 : 8, dt);
	anim->recoil = approach(anim->recoil, 0, 12, dt);
	anim->change = approach(anim->change, 0, 10, dt);
	if (shot)
	{
		/* the bullet is already leaving: the gun has to be there */
		anim->aim = 1;
		anim->yaw = anim->target_yaw;
		anim->recoil = 1;
	}
	if (guns->current != anim->gun)
	{
		anim->aim = 0;
		anim->change = 1;
	}
	anim->armed = true;
	anim->gun = guns->current;
	anim->shots = guns->shots;
	anim->reload = guns->reload > 0 ? 1 - guns->reload / gun->reload : 0;
}

/*** The stance: each function adds something to it. In pixels, see Skeleton.hpp ***/

#define STEP			7.0f		// how far a foot goes in front, for a swing of 1
#define STEP_MAX		8.0f
#define TOES			3.7f		// from the ankle to the end of the foot

/* 0: it moves, 1: it stands */
static float	stillness(const t_player_anim *anim)
{
	return 1 - std::min(1.0f, anim->swing / 0.5f);
}

/* 0..1..0 while it puts a bomb down */
static float	bending(const t_player_anim *anim)
{
	return anim->place_time > 0 ? std::sin((float)M_PI * (1 - anim->place_time / PLACE_SECONDS)) : 0;
}

/* A foot is on the ground while it goes back, in the air while it comes to the front */
static void	step(const t_player_anim *anim, t_stance *stance)
{
	const float	size = std::min(STEP_MAX, STEP * anim->swing);
	const float	apart = size * std::sin(anim->phase);

	for (int side = 0; side < SIDE_COUNT; side++)
	{
		const float	phase = anim->phase + (side == SIDE_LEFT ? (float)M_PI : 0);
		const float	front = size * std::sin(phase);
		const float	lift = std::max(0.0f, std::cos(phase)) * size * glm::mix(0.3f, 0.55f, anim->run);

		stance->heel[side] = 0.09f * std::max(0.0f, -front);
		stance->foot[side] = g_joints[side == SIDE_LEFT ? BONE_LEFT_FOOT : BONE_RIGHT_FOOT];
		stance->foot[side].x += front * anim->way.x;
		stance->foot[side].z += front * anim->way.y;
		stance->foot[side].y += std::max(lift, TOES * std::sin(stance->heel[side]));
	}
	/* the hips go down when the feet are apart, or the legs would be too short. Running, it jumps instead */
	stance->drop = 0.25f + (2 * LEG_LENGTH - std::sqrt(4 * LEG_LENGTH * LEG_LENGTH - apart * apart))
		* glm::mix(1.0f, 0.6f, anim->run);
	stance->position.y += 2.5f * PLAYER_PIXEL * anim->run * std::pow(std::sin(anim->phase), 2.0f);
	stance->lean = 0.05f * std::min(1.0f, anim->swing) + 0.25f * anim->run;
}

/* Empty hands: they swing against the legs, with the elbows bent when it runs */
static void	swing_arms(const t_player_anim *anim, t_stance *stance)
{
	const float	breath = 0.06f * stillness(anim) * std::sin(anim->time * 1.8f);
	const float	bend = glm::mix(0.25f, 1.5f, anim->run);

	for (int side = 0; side < SIDE_COUNT; side++)
	{
		const float	out = side == SIDE_LEFT ? 1 : -1;
		const float	angle = breath + 0.8f * out * std::min(1.0f, anim->swing) * std::sin(anim->phase);
		const float	arm = angle - 0.4f * bend, forearm = angle + 0.6f * bend;

		stance->elbow[side] = glm::vec3(0, 0, -1);
		stance->hand[side] = skeleton_shoulder(stance, side) + ARM_LENGTH * glm::vec3(0.12f * out,
			-std::cos(arm) - std::cos(forearm), std::sin(arm) + std::sin(forearm));
	}
}

/* Places the gun, between low and aiming. The hands are not needed for that */
static glm::mat4	place_gun(const t_player_anim *anim, const t_stance *stance)
{
	const t_gun_shape	*shape = &g_guns[anim->gun].shape;
	const float			low = 1 - anim->aim, bend = bending(anim);
	glm::vec3			hand(-4, 17.5f - stance->drop, 4 + 10 * std::sin(stance->lean));
	float				down = 0.43f * low, left = 0.87f * low;

	hand.y += 0.4f * anim->swing * std::sin(2 * anim->phase) - 5 * anim->change;
	hand = glm::mix(hand, shape->hold, anim->aim);
	hand.z -= 1.4f * anim->recoil;
	down -= 0.12f * anim->recoil;
	/* kept away from the hand that puts the bomb down */
	hand = glm::mix(hand, glm::vec3(-7, 11, 5), bend);
	left *= 1 - bend;
	return glm::translate(glm::mat4(1), hand) * glm::rotate(glm::mat4(1), left, glm::vec3(0, 1, 0))
		* glm::rotate(glm::mat4(1), down, glm::vec3(1, 0, 0)) * glm::translate(glm::mat4(1), -shape->right_hand);
}

/* The hands go to the anchor points of the gun */
static void	hold_gun(const t_player_anim *anim, t_stance *stance)
{
	const t_gun_shape	*shape = &g_guns[anim->gun].shape;
	const float			stand = 2.2f * anim->aim * shape->twist * stillness(anim);

	stance->twist = glm::mix(0.35f, shape->twist, anim->aim);
	stance->foot[SIDE_RIGHT].z -= stand;
	stance->foot[SIDE_LEFT].z += stand;
	stance->gun = place_gun(anim, stance);
	stance->hand[SIDE_RIGHT] = glm::vec3(stance->gun * glm::vec4(shape->right_hand, 1));
	stance->hand[SIDE_LEFT] = glm::vec3(stance->gun * glm::vec4(shape->left_hand, 1));
	stance->elbow[SIDE_RIGHT] = glm::vec3(-0.6f, -1, -0.2f);
	stance->elbow[SIDE_LEFT] = glm::vec3(0.4f, -1, -0.2f);
	/* the eyes behind the gun */
	stance->head = glm::mix(stance->head, glm::vec3(0.08f, 0, 0.12f), anim->aim);

	/* the left hand takes a magazine on the belt, comes back, and pushes it */
	if (anim->reload > 0)
	{
		const glm::vec3	belt(4.5f, 12 - stance->drop, 2.5f);
		stance->hand[SIDE_LEFT] = glm::mix(stance->hand[SIDE_LEFT], belt, std::sin((float)M_PI * anim->reload));
		stance->hand[SIDE_LEFT].y += 0.6f * std::sin(6 * (float)M_PI * anim->reload);
	}
}

/* The knees and the back bend, the left hand goes to the ground in front of the feet */
static void	put_bomb(const t_player_anim *anim, t_stance *stance)
{
	const float bend = bending(anim);

	stance->drop += 4 * bend;
	stance->lean += 0.85f * bend;
	stance->head.x += 0.4f * bend;
}

void	player_anim_body(const t_player_anim *anim, t_body *body)
{
	const glm::vec3	bomb(2, 3, 7);
	t_stance		*stance = &body->stance;

	*body = t_body();
	stance->position = anim->position;
	stance->yaw = anim->yaw;
	stance->gun = glm::mat4(1);
	step(anim, stance);
	/* standing, it looks around */
	stance->head.x = 0.3f * stance->lean;
	stance->head.y = stillness(anim) * 0.45f * std::sin(anim->time * 0.7f) * std::abs(std::sin(anim->time * 0.31f));

	put_bomb(anim, stance);
	if (anim->armed)
		hold_gun(anim, stance);
	else
		swing_arms(anim, stance);
	stance->hand[SIDE_LEFT] = glm::mix(stance->hand[SIDE_LEFT], bomb, bending(anim));

	skeleton_pose(stance, body->bones);
	body->gun = anim->armed ? anim->gun : -1;
	if (anim->armed)
		body->muzzle = glm::vec3(body->bones[BONE_GUN] * glm::vec4(g_guns[anim->gun].shape.muzzle, 1));
}
