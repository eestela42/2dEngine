#include <classes/Game/PlayerAnimation.hpp>

#include <algorithm>
#include <cmath>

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
	}
	if (dt <= 0)
		return;

	float speed = glm::length(position - anim->position) / dt;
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
}

void	player_anim_guns(t_player_anim *anim, const t_guns *guns, bool aiming, float dt)
{
	const t_gun_info *gun = &guns->info[guns->current];

	anim->recoil = approach(anim->recoil, 0, 12, dt);
	if (anim->armed && guns->shots != anim->shots)
		anim->recoil = 1;
	if (guns->current != anim->gun)
		anim->aim = 0;			// it comes from below
	anim->armed = true;
	anim->gun = guns->current;
	anim->shots = guns->shots;
	anim->aim = approach(anim->aim, aiming && guns->reload <= 0 ? 1 : 0, aiming ? 30 : 8, dt);
	anim->reload = guns->reload > 0 ? 1 - guns->reload / gun->reload : 0;
}

/* The arms hold the gun: they swing less, and not at all when it aims, whatever the body does */
static void	hold_gun(const t_player_anim *anim, t_body *body)
{
	/*
	-PI/2 is an arm straight in front. The shader adds to it the swing of the walk and the lean of the body:
	they are removed here, so the gun stays level.
	*/
	const bool	two_hands = g_guns[anim->gun].two_hands;
	const float	hold = glm::mix(0.75f, 1.0f, anim->aim);
	const float	swing = LIMB_SWING_ANGLE * body->swing * std::sin(body->phase);
	const float	angle = glm::mix(-0.8f, -(float)M_PI_2, anim->aim) - 0.3f * anim->recoil - body->lean;
	float		left = angle;

	/* the left hand goes to the belt, comes back with a magazine, and pushes it */
	if (anim->reload > 0)
		left += 0.7f * std::sin((float)M_PI * anim->reload) + 0.2f * std::sin(6 * (float)M_PI * anim->reload);
	body->right_arm = glm::mix(body->right_arm, angle + swing, hold);
	if (two_hands || anim->reload > 0)
		body->left_arm = glm::mix(body->left_arm, left - swing, hold);
	body->head *= 1 - anim->aim;
}

t_body	player_anim_body(const t_player_anim *anim)
{
	const float	still = 1 - std::min(1.0f, anim->swing / 0.5f);
	const float	leg = LIMB_SWING_ANGLE * anim->swing * std::sin(anim->phase);
	t_body		body;

	body.position = anim->position;
	body.yaw = anim->yaw;
	body.phase = anim->phase;
	body.swing = anim->swing;

	/* it goes down when the legs are apart, so the feet stay on the ground. Running, it jumps from foot to foot */
	body.position.y -= PLAYER_LEG * (1 - std::cos(leg));
	body.position.y += 0.15f * anim->run * std::abs(std::cos(anim->phase));
	body.lean = 0.05f * std::min(1.0f, anim->swing) + 0.2f * anim->run;

	/* standing: it breathes, and looks around */
	body.right_arm = still * 0.06f * std::sin(anim->time * 1.8f);
	body.left_arm = -body.right_arm;
	body.head = still * 0.45f * std::sin(anim->time * 0.7f) * std::abs(std::sin(anim->time * 0.31f));

	body.gun = anim->armed ? anim->gun : -1;
	if (anim->armed)
		hold_gun(anim, &body);

	/* bends forward, the hands down in front, then stands up */
	if (anim->place_time > 0)
	{
		const float bend = std::sin((float)M_PI * (1 - anim->place_time / PLACE_SECONDS));

		body.lean += 0.5f * bend;
		body.right_arm -= 1.2f * bend;
		body.left_arm -= 1.2f * bend;
		body.head *= 1 - bend;
	}
	return body;
}
