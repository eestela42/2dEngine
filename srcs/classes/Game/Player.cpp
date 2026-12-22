#include <classes/Game/Player.hpp>

#include <algorithm>
#include <cmath>

#include <classes/Params.hpp>
#include <classes/World/AChunk.hpp>
#include <classes/ECS/Terrain.hpp>
#ifndef HEADLESS
# include <classes/Window.hpp>
# include "../../../imgui/imgui.h"
#endif

Player::Player(Window *window, Camera &camera)
	: window(window), camera(camera)
{
}

void Player::ApplyParams(const Params &params)
{
	speed = params.player_speed;
	collisionRadius = params.player_collision_radius;
	enableColision = params.player_collision;
	SetPosition(glm::vec3(params.player_start.x, 0.0f, params.player_start.y));
}

void Player::SetPosition(const glm::vec3 &newPosition)
{
	std::lock_guard<std::mutex> lock(positionMutex);
	position = newPosition;
	camera.SetFollowPosition(position);
}

bool Player::SetupChunks(std::vector<std::vector<AChunk*>> &tabChunks, std::mutex &tabChunks_mutex)
{
	this->tabChunks = &tabChunks;
	this->tabChunks_mutex = &tabChunks_mutex;
	return true;
}

void Player::SetupECS(t_ecs *ecs)
{
	this->ecs = ecs;
}

/*
Throw a bomb in front of the player. It is an entity, the ECS does the rest.
*/
void Player::DropBomb()
{
	if (!ecs)
		return;
	std::lock_guard<std::mutex> lock(positionMutex);
	t_command command = t_command();
	command.type = CMD_BOMB;
	command.pos = glm::vec2(position.x, position.z);
	command.dir = glm::vec2(movementDirection.x, movementDirection.z) * 14.0f;
	ecs_send(ecs, command);
}

void Player::DrawUI()
{
#ifndef HEADLESS
	if (!ImGui::CollapsingHeader("Player"))
		return;

	ImGui::SliderFloat("Movement speed", &speed, 0.01f, 0.5f, "%.2f");
	ImGui::SliderFloat("Collision radius", &collisionRadius, 0.1f, 0.5f, "%.2f");
	ImGui::Text("Position: (%.2f, %.2f, %.2f)", position.x, position.y, position.z);
	if (ImGui::Button("Explosion (E)"))
		TriggerExplosion();
	if (ImGui::Button("Throw bomb (B)"))
		DropBomb();
	if (ImGui::Button("Toggle Auto Move (Q)"))
		autoMove = !autoMove;
	if (ImGui::Button("Toggle Collision"))
		enableColision = !enableColision;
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
	const float speedMultiplier = (keyState[KEY_SPRINT] & KEY_HOLD) ? 20.0f : 1.0f;
	if (keyState[KEY_DELETE_MORE_BLOCK] & KEY_PRESS)
		TriggerExplosion();
	if (keyState[KEY_BOMB] & KEY_PRESS)
		DropBomb();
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
		if (keyState[KEY_DELETE_ONE_BLOCK] & KEY_PRESS)
			autoMove = !autoMove;
		if (autoMove)
			movementVector += 2.0f * horizontalForward;

		const float movementMagnitude = glm::length(movementVector);
		if (movementMagnitude > 0.000001f)
		{
			const glm::vec3 direction = movementVector / movementMagnitude;
			movementDirection = direction;
			const float distance = speed * speedMultiplier * movementMagnitude;
			moveWithCollision(direction, distance);
		}
	}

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

void Player::explodeAtPosition()
{
	if (!tabChunks || !tabChunks_mutex)
		return;

	const int centerX = static_cast<int>(std::floor(position.x));
	const int centerZ = static_cast<int>(std::floor(position.z));
	const int blockHeight = static_cast<int>(std::floor(position.y));
	constexpr int explosionRadius = 20;
	const int chunkSizeX = static_cast<int>(AChunk::sizeX);
	const int chunkSizeZ = static_cast<int>(AChunk::sizeY);

	for (int offset = -explosionRadius; offset <= explosionRadius; ++offset)
	{
		const int blockPositions[2][2] = {
			{centerX + offset, centerZ},
			{centerX, centerZ + offset}
		};
		const int positionCount = offset == 0 ? 1 : 2;
		for (int i = 0; i < positionCount; ++i)
		{
			const int blockX = blockPositions[i][0];
			const int blockZ = blockPositions[i][1];
			const int chunkOriginX = static_cast<int>(std::floor(
				static_cast<float>(blockX) / chunkSizeX)) * chunkSizeX;
			const int chunkOriginZ = static_cast<int>(std::floor(
				static_cast<float>(blockZ) / chunkSizeZ)) * chunkSizeZ;

			AChunk *chunk = getChunk(
				*tabChunks,
				*tabChunks_mutex,
				glm::vec3(blockX, blockZ, blockHeight));
			if (!chunk)
				continue;

			chunk->pubChangeBlock(
				blockX - chunkOriginX,
				blockZ - chunkOriginZ,
				blockHeight,
				AIR);
			{
				std::lock_guard<std::mutex> lock(*tabChunks_mutex);
				chunk->deleter();
			}
		}
	}
}

bool Player::isBlockFilled(int blockX, int blockZ, int blockHeight) const
{
	if (!tabChunks || !tabChunks_mutex
		|| blockHeight < 0 || blockHeight >= static_cast<int>(AChunk::sizeZ))
		return false;

	const int chunkX = static_cast<int>(std::floor(
		static_cast<float>(blockX) / AChunk::sizeX));
	const int chunkZ = static_cast<int>(std::floor(
		static_cast<float>(blockZ) / AChunk::sizeY));
	const int chunkOriginX = chunkX * static_cast<int>(AChunk::sizeX);
	const int chunkOriginZ = chunkZ * static_cast<int>(AChunk::sizeY);

	AChunk *chunk = getChunk(
		*tabChunks,
		*tabChunks_mutex,
		glm::vec3(chunkOriginX, chunkOriginZ, blockHeight));
	if (!chunk)
		return false;

	const bool filled = chunk->pubIsFilled(
		blockX - chunkOriginX,
		blockZ - chunkOriginZ,
		blockHeight);
	{
		std::lock_guard<std::mutex> lock(*tabChunks_mutex);
		chunk->deleter();
	}
	return filled;
}

bool Player::findBlockingNormal(
	const glm::vec3 &center,
	const glm::vec3 &previousCenter,
	const glm::vec2 &direction,
	glm::vec2 &normal) const
{
	const int blockHeight = static_cast<int>(std::floor(center.y));
	const int minBlockX = static_cast<int>(std::floor(center.x - collisionRadius));
	const int maxBlockX = static_cast<int>(std::floor(center.x + collisionRadius));
	const int minBlockZ = static_cast<int>(std::floor(center.z - collisionRadius));
	const int maxBlockZ = static_cast<int>(std::floor(center.z + collisionRadius));
	const float radiusSquared = collisionRadius * collisionRadius;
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
			if (distanceSquared >= radiusSquared || !isBlockFilled(blockX, blockZ, blockHeight))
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

	const int steps = static_cast<int>(std::ceil(distance / (collisionRadius * 0.5f)));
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
			if (!enableColision || !findBlockingNormal(candidate, position, stepDirection, normal))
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
