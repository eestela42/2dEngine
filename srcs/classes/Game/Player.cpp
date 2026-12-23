#include <classes/Game/Player.hpp>

#include <algorithm>
#include <cmath>

#include <classes/World/AChunk.hpp>
#include <classes/ECS/ECS.hpp>
#ifndef HEADLESS
# include <classes/Window.hpp>
# include "../../../imgui/imgui.h"
#endif

Player::Player(Window *window, Camera &camera, const t_player_settings &settings, const t_gun_info *guns)
	: window(window), camera(camera), settings(settings)
{
	guns_init(&this->guns, guns);
	health = settings.health;
	SetPosition(glm::vec3(settings.start.x, 0.0f, settings.start.y));
}

void Player::SetPosition(const glm::vec3 &newPosition)
{
	std::lock_guard<std::mutex> lock(positionMutex);
	position = newPosition;
	camera.SetFollowPosition(position);
}

bool Player::SetupChunks(std::vector<std::vector<AChunk*>> &tabChunks, std::mutex &tabChunks_mutex)
{
	chunks.tab = &tabChunks;
	chunks.mutex = &tabChunks_mutex;
	return true;
}

void Player::SetupECS(t_ecs *ecs)
{
	this->ecs = ecs;
}

#define HEAL_WAIT	3		// seconds

void Player::FollowECS(const t_snapshot *snapshot, const t_ecs_settings &walkers, float dt)
{
	const float damage = (float)(snapshot->blows - blowsSeen) / BLOW_UNIT * walkers.walker_damage
		+ (float)(snapshot->spit_hits - spitHitsSeen) * walkers.spit_damage
		+ (float)(snapshot->puddle_hits - puddleHitsSeen) * ECS_DT * walkers.puddle_damage
		+ (float)(snapshot->burst_hits - burstHitsSeen) / BLOW_UNIT * walkers.burst_damage;

	blowsSeen = snapshot->blows;
	spitHitsSeen = snapshot->spit_hits;
	puddleHitsSeen = snapshot->puddle_hits;
	burstHitsSeen = snapshot->burst_hits;
	unhurtTime = damage > 0 ? 0 : unhurtTime + dt;
	health -= damage;
	if (unhurtTime > HEAL_WAIT)
		health = std::min(settings.health, health + settings.heal * dt);
	if (health > 0 || damage <= 0)
		return;
	deaths++;
	health = settings.health;
	SetPosition(glm::vec3(settings.start.x, 0.0f, settings.start.y));
}

float Player::GetHealth() const
{
	return health;
}

float Player::GetMaxHealth() const
{
	return settings.health;
}

int Player::GetDeaths() const
{
	return deaths;
}

/*
Put a bomb under the feet of the player. It is an entity, the ECS does the rest.
*/
void Player::PlaceBomb()
{
	if (!ecs)
		return;
	std::lock_guard<std::mutex> lock(positionMutex);
	bombsPlaced += ecs_send_bomb(ecs, glm::vec2(position.x, position.z));
}

/* since the start, for the animation */
int Player::GetBombsPlaced() const
{
	return bombsPlaced;
}

void Player::AimAt(const glm::vec3 &point)
{
	hasAim = true;
	aimTarget = point;
}

void Player::StopAiming()
{
	hasAim = false;
}

const t_guns &Player::GetGuns() const
{
	return guns;
}

bool Player::IsAiming() const
{
	return aimTime > 0.0f;
}

glm::vec3 Player::aimDirection() const
{
	const glm::vec3 way(aimTarget.x - position.x, 0.0f, aimTarget.z - position.z);

	if (!hasAim || glm::length(way) < 0.05f)
		return movementDirection;
	return glm::normalize(way);
}

glm::vec3 Player::GetFacingDirection()
{
	std::lock_guard<std::mutex> lock(positionMutex);
	return IsAiming() ? aimDirection() : movementDirection;
}

/*
active: false when the keys and the wheel are for the free camera. A reload still goes on.
*/
void Player::useGuns(const InputFrame &input, bool active)
{
	const unsigned char *keyState = input.keyState;
	t_trigger trigger = {};

	aimTime = std::max(0.0f, aimTime - input.dt);
	if (active)
	{
		wheel += input.scrollY;
		const int steps = static_cast<int>(wheel);
		wheel -= steps;
		guns_scroll(&guns, -steps);		// down: the next one
		trigger.held = keyState[KEY_SHOOT] & KEY_HOLD;
		trigger.pressed = keyState[KEY_SHOOT] & KEY_PRESS;
		trigger.reload = keyState[KEY_RELOAD] & KEY_PRESS;
	}
	if (trigger.held || trigger.pressed)
		aimTime = 0.6f;
	if (!guns_update(&guns, &trigger, input.dt) || !ecs)
		return;
	const glm::vec3 direction = aimDirection();
	const t_shot shot = guns_shot(&guns, glm::vec2(position.x, position.z), glm::vec2(direction.x, direction.z));
	ecs_send_shot(ecs, &shot);
}

void Player::DrawUI()
{
#ifndef HEADLESS
	if (!ImGui::CollapsingHeader("Player"))
		return;

	ImGui::SliderFloat("Movement speed", &settings.speed, 0.01f, 0.5f, "%.2f");
	ImGui::SliderFloat("Collision radius", &settings.collision_radius, 0.1f, 0.5f, "%.2f");
	ImGui::Text("Position: (%.2f, %.2f, %.2f)", position.x, position.y, position.z);
	ImGui::SliderFloat("Sprint", &settings.sprint, 1, 40, "x %.1f");
	if (ImGui::TreeNode("Gun in the hands"))
	{
		t_gun_info &gun = guns.info[guns.current];

		ImGui::Text("%s", gun.name);
		ImGui::SliderFloat("Seconds between shots", &gun.delay, 0.01f, 2);
		ImGui::SliderFloat("Reload", &gun.reload, 0.01f, 5, "%.2f s");
		ImGui::SliderFloat("Damage", &gun.damage, 0, 300, "%.0f");
		ImGui::SliderInt("Bullets", &gun.bullets, 1, 64);
		ImGui::SliderFloat("Spread", &gun.spread, 0, 1);
		ImGui::DragFloatRange2("Goes through", &gun.pierce.from, &gun.pierce.to, 0.1f, 0, 100, "%.0f", "to %.0f");
		ImGui::SliderFloat("of the bullets", &gun.pierce.percent, 1, 100, "%.0f %%");
		ImGui::Checkbox("Automatic", &gun.automatic);
		ImGui::TreePop();
	}
	if (ImGui::Button("Explosion (E)"))
		TriggerExplosion();
	if (ImGui::Button("Place bomb (B)"))
		PlaceBomb();
	if (ImGui::Button("Toggle Auto Move (Q)"))
		autoMove = !autoMove;
	if (ImGui::Button("Toggle Collision"))
		settings.collision = !settings.collision;
#endif
}


void Player::SendInput(const InputFrame &input)
{
	const unsigned char *keyState = input.keyState;

#ifdef HEADLESS
	const bool freeCamera = false;
#else
	const bool freeCamera = window && window->getCursorMode() == GLFW_CURSOR_DISABLED;
#endif
	const float speedMultiplier = (keyState[KEY_SPRINT] & KEY_HOLD) ? settings.sprint : 1.0f;
	if (keyState[KEY_EXPLOSION] & KEY_PRESS)
		TriggerExplosion();
	if (keyState[KEY_BOMB] & KEY_PRESS)
		PlaceBomb();
	std::lock_guard<std::mutex> lock(positionMutex);

	if (!freeCamera)
	{
		const glm::vec3 &cameraDirection = camera.GetDirection();
		glm::vec3 horizontalForward(cameraDirection.x, 0.0f, cameraDirection.z);
		if (glm::length(horizontalForward) > 0.0001f)
			horizontalForward = glm::normalize(horizontalForward);
		else
			horizontalForward = glm::normalize(glm::vec3(
				std::cos(glm::radians(-90.0f)), 0.0f, std::sin(glm::radians(-90.0f))));

		const glm::vec3 horizontalRight = glm::normalize(glm::cross(horizontalForward, worldUp));
		glm::vec2 inputVector(0.0f);

		if (keyState[KEY_MOVE_FORWARD] & KEY_HOLD)
			inputVector.y += 1.0f;
		if (keyState[KEY_MOVE_BACKWARD] & KEY_HOLD)
			inputVector.y -= 1.0f;
		if (keyState[KEY_MOVE_RIGHTWARD] & KEY_HOLD)
			inputVector.x += 1.0f;
		if (keyState[KEY_MOVE_LEFTWARD] & KEY_HOLD)
			inputVector.x -= 1.0f;

		if (glm::length(inputVector) > 1.0f)
			inputVector = glm::normalize(inputVector);

		glm::vec3 movementVector =
			horizontalRight * inputVector.x + horizontalForward * inputVector.y;
		if (keyState[KEY_AUTO_MOVE] & KEY_PRESS)
			autoMove = !autoMove;
		if (autoMove)
			movementVector += 2.0f * horizontalForward;

		const float movementMagnitude = glm::length(movementVector);
		if (movementMagnitude > 0.000001f)
		{
			const glm::vec3 direction = movementVector / movementMagnitude;
			movementDirection = direction;
			const float distance = settings.speed * speedMultiplier * movementMagnitude;
			moveWithCollision(direction, distance);
		}
	}

	useGuns(input, !freeCamera);

	position.y = 0.0f;
	camera.SetFollowPosition(position);

#ifndef HEADLESS
	if (window && (keyState[KEY_SWITCH_CURSOR_MODE] & KEY_PRESS))
		window->switchCursorMode();
#endif
}

void Player::TriggerExplosion()
{
	std::lock_guard<std::mutex> lock(positionMutex);
	explodeAtPosition();
}

/*
Remove the blocks in a cross around the player.
*/
void Player::explodeAtPosition()
{
	if (!chunks.tab)
		return;

	const int centerX = static_cast<int>(std::floor(position.x));
	const int centerZ = static_cast<int>(std::floor(position.z));
	constexpr int explosionRadius = 20;

	for (int offset = -explosionRadius; offset <= explosionRadius; ++offset)
	{
		chunk_map_set(&chunks, centerX + offset, centerZ, AIR);
		chunk_map_set(&chunks, centerX, centerZ + offset, AIR);
	}
}

bool Player::isBlockFilled(int blockX, int blockZ) const
{
	return chunks.tab && chunk_map_get(&chunks, blockX, blockZ) != AIR;
}

bool Player::findBlockingNormal(
	const glm::vec3 &center,
	const glm::vec3 &previousCenter,
	const glm::vec2 &direction,
	glm::vec2 &normal) const
{
	const int minBlockX = static_cast<int>(std::floor(center.x - settings.collision_radius));
	const int maxBlockX = static_cast<int>(std::floor(center.x + settings.collision_radius));
	const int minBlockZ = static_cast<int>(std::floor(center.z - settings.collision_radius));
	const int maxBlockZ = static_cast<int>(std::floor(center.z + settings.collision_radius));
	const float radiusSquared = settings.collision_radius * settings.collision_radius;
	float mostInward = -0.000001f;
	bool foundBlockingBlock = false;

	for (int blockX = minBlockX; blockX <= maxBlockX; ++blockX)
	{
		for (int blockZ = minBlockZ; blockZ <= maxBlockZ; ++blockZ)
		{
			const float closestX = std::max(
				static_cast<float>(blockX),
				std::min(center.x, static_cast<float>(blockX + 1)));
			const float closestZ = std::max(
				static_cast<float>(blockZ),
				std::min(center.z, static_cast<float>(blockZ + 1)));
			const glm::vec2 difference(center.x - closestX, center.z - closestZ);
			const float distanceSquared = glm::dot(difference, difference);
			if (distanceSquared >= radiusSquared || !isBlockFilled(blockX, blockZ))
				continue;

			glm::vec2 contactNormal;
			if (distanceSquared > 0.000001f)
			{
				contactNormal = glm::normalize(difference);
			}
			else
			{
				const glm::vec2 previousDifference(
					previousCenter.x - std::max(
						static_cast<float>(blockX),
						std::min(previousCenter.x, static_cast<float>(blockX + 1))),
					previousCenter.z - std::max(
						static_cast<float>(blockZ),
						std::min(previousCenter.z, static_cast<float>(blockZ + 1))));
				if (glm::dot(previousDifference, previousDifference) > 0.000001f)
				{
					contactNormal = glm::normalize(previousDifference);
				}
				else
				{
					const float distances[] = {
						previousCenter.x - blockX,
						blockX + 1.0f - previousCenter.x,
						previousCenter.z - blockZ,
						blockZ + 1.0f - previousCenter.z
					};
					const glm::vec2 normals[] = {
						glm::vec2(-1.0f, 0.0f),
						glm::vec2(1.0f, 0.0f),
						glm::vec2(0.0f, -1.0f),
						glm::vec2(0.0f, 1.0f)
					};
					int nearestSide = 0;
					for (int side = 1; side < 4; ++side)
					{
						if (distances[side] < distances[nearestSide])
							nearestSide = side;
					}
					contactNormal = normals[nearestSide];
				}
			}

			const float intoWall = glm::dot(direction, contactNormal);
			if (intoWall < mostInward)
			{
				mostInward = intoWall;
				normal = contactNormal;
				foundBlockingBlock = true;
			}
		}
	}
	return foundBlockingBlock;
}

void Player::moveWithCollision(const glm::vec3 &direction, float distance)
{
	const glm::vec2 horizontalDirection(direction.x, direction.z);
	if (distance <= 0.000001f || glm::length(horizontalDirection) <= 0.000001f)
		return;

	const int steps = static_cast<int>(std::ceil(distance / (settings.collision_radius * 0.5f)));
	const glm::vec2 step = glm::normalize(horizontalDirection) * distance / static_cast<float>(steps);

	for (int i = 0; i < steps; ++i)
	{
		glm::vec2 allowedStep = step;
		for (int attempt = 0; attempt < 3; ++attempt)
		{
			const glm::vec3 candidate = position + glm::vec3(allowedStep.x, 0.0f, allowedStep.y);
			glm::vec2 normal;
			const float allowedDistance = glm::length(allowedStep);
			if (allowedDistance <= 0.000001f)
				break;
			const glm::vec2 stepDirection = allowedStep / allowedDistance;
			if (!settings.collision || !findBlockingNormal(candidate, position, stepDirection, normal))
			{
				position.x += allowedStep.x;
				position.z += allowedStep.y;
				break;
			}

			const float intoWall = glm::dot(allowedStep, normal);
			const glm::vec2 slideStep = allowedStep - normal * intoWall;
			if (glm::dot(slideStep, slideStep) <= 0.000001f)
				break;
			allowedStep = slideStep;
		}
	}
}

glm::vec3 &Player::GetPosition()
{
	return position;
}

glm::vec3 Player::GetMovementDirection()
{
	std::lock_guard<std::mutex> lock(positionMutex);
	return movementDirection;
}

std::mutex &Player::GetPositionMutex()
{
	return positionMutex;
}
