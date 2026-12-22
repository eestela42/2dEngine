#include <classes/Game/PlayerAnimation.hpp>

#include <algorithm>
#include <cmath>

#define PLACE_SECONDS	0.45f
#define MAX_SPEED		300.0f		// faster is a teleportation

/* Go towards a value, at the same pace whatever the fps */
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
