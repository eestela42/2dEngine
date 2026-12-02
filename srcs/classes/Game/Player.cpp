#include <classes/Game/Player.hpp>

#include <algorithm>
#include <cmath>

#include <classes/World/AChunk.hpp>
#include <classes/ECS/System.hpp>
#include "../../../imgui/imgui.h"

Player::Player(Window *window, Camera &camera)
	: window(window), camera(camera)
{
}

void Player::SetupChunks(std::vector<std::vector<AChunk*>> &tabChunks, std::mutex &tabChunks_mutex)
{
	this->tabChunks = &tabChunks;
	this->tabChunks_mutex = &tabChunks_mutex;
}

void Player::DrawUI()
{
	if (!ImGui::CollapsingHeader("Player"))
		return;

	ImGui::SliderFloat("Movement speed", &speed, 0.01f, 0.5f, "%.2f");
	ImGui::SliderFloat("Collision radius", &collisionRadius, 0.1f, 0.5f, "%.2f");
	ImGui::Text("Position: (%.2f, %.2f, %.2f)", position.x, position.y, position.z);
	ImGui::Text("Dash charges: %d", dashCharges);
	if (ImGui::Button("Explosion test (immediate)"))
		TriggerExplosion();
	if (ImGui::Button("Toggle Auto Move (Q)"))
		autoMove = !autoMove;
	if (ImGui::Button("Toggle Collision"))
		enableColision = !enableColision;
}


void Player::SendInput(const InputFrame &input)
{
	const unsigned char *keyState = input.keyState;

	const bool freeCamera = window->getCursorMode() == GLFW_CURSOR_DISABLED;
	const float speedMultiplier = (keyState[KEY_SPRINT] & KEY_HOLD) ? 20.0f : 1.0f;
	std::lock_guard<std::mutex> lock(positionMutex);
	if (keyState[KEY_DELETE_MORE_BLOCK] & KEY_PRESS)
		bombPlacementRequested = true;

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

		if ((keyState[KEY_DASH] & KEY_PRESS) && dashCharges > 0)
		{
			moveWithCollision(movementDirection, 2.0f, true);
			--dashCharges;
		}
	}

	position.y = 0.0f;
	camera.SetFollowPosition(position);

	if (keyState[KEY_SWITCH_CURSOR_MODE] & KEY_PRESS)
		window->switchCursorMode();
}

void Player::TriggerExplosion()
{
	std::lock_guard<std::mutex> lock(positionMutex);
	explodeAtPosition(glm::ivec3(
		static_cast<int>(std::floor(position.x)),
		static_cast<int>(std::floor(position.y)),
		static_cast<int>(std::floor(position.z))), 20);
}

std::vector<glm::ivec3> Player::TriggerExplosionAt(
	const glm::ivec3 &explosionPosition,
	int explosionRadius)
{
	std::lock_guard<std::mutex> lock(positionMutex);
	return explodeAtPosition(explosionPosition, explosionRadius);
}

void Player::GrantDashCharge()
{
	std::lock_guard<std::mutex> lock(positionMutex);
	dashCharges = std::min(dashCharges + 1, 3);
}

int Player::GetDashCharges()
{
	std::lock_guard<std::mutex> lock(positionMutex);
	return dashCharges;
}

bool Player::ConsumeBombPlacementRequest(glm::ivec3 &bombPosition)
{
	std::lock_guard<std::mutex> lock(positionMutex);
	if (!bombPlacementRequested)
		return false;

	bombPlacementRequested = false;
	const int centerX = static_cast<int>(std::floor(position.x));
	const int centerZ = static_cast<int>(std::floor(position.z));
	const float absDirectionX = std::abs(movementDirection.x);
	const float absDirectionZ = std::abs(movementDirection.z);
	if (absDirectionX > absDirectionZ)
		bombPosition = glm::ivec3(
			centerX + (movementDirection.x > 0.0f ? 1 : -1),
			static_cast<int>(std::floor(position.y)),
			centerZ);
	else
		bombPosition = glm::ivec3(
			centerX,
			static_cast<int>(std::floor(position.y)),
			centerZ + (movementDirection.z > 0.0f ? 1 : -1));
	return true;
}

bool Player::CanPlaceBombAt(const glm::ivec3 &bombPosition) const
{
	bool isFilled = false;
	return tryGetBlockState(bombPosition, isFilled) && !isFilled;
}

std::vector<glm::ivec3> Player::explodeAtPosition(
	const glm::ivec3 &explosionPosition,
	int explosionRadius)
{
	std::vector<glm::ivec3> destroyedBlocks;
	if (!tabChunks || !tabChunks_mutex)
		return destroyedBlocks;

	const int centerX = explosionPosition.x;
	const int centerZ = explosionPosition.z;
	const int blockHeight = explosionPosition.y;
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

			const bool blockDestroyed = chunk->pubChangeBlock(
				blockX - chunkOriginX,
				blockZ - chunkOriginZ,
				blockHeight,
				AIR);
			if (blockDestroyed)
				destroyedBlocks.emplace_back(blockX, blockHeight, blockZ);
			{
				std::lock_guard<std::mutex> lock(*tabChunks_mutex);
				chunk->deleter();
			}
		}
	}
	return destroyedBlocks;
}

bool Player::isBlockFilled(int blockX, int blockZ, int blockHeight) const
{
	bool isFilled = false;
	return tryGetBlockState(glm::ivec3(blockX, blockHeight, blockZ), isFilled) && isFilled;
}

bool Player::tryGetBlockState(const glm::ivec3 &position, bool &isFilled) const
{
	isFilled = false;
	if (!tabChunks || !tabChunks_mutex
		|| position.y < 0 || position.y >= static_cast<int>(AChunk::sizeZ))
		return false;

	const int chunkX = static_cast<int>(std::floor(
		static_cast<float>(position.x) / AChunk::sizeX));
	const int chunkZ = static_cast<int>(std::floor(
		static_cast<float>(position.z) / AChunk::sizeY));
	const int chunkOriginX = chunkX * static_cast<int>(AChunk::sizeX);
	const int chunkOriginZ = chunkZ * static_cast<int>(AChunk::sizeY);

	AChunk *chunk = getChunk(
		*tabChunks,
		*tabChunks_mutex,
		glm::vec3(chunkOriginX, chunkOriginZ, position.y));
	if (!chunk)
		return false;

	isFilled = chunk->pubIsFilled(
		position.x - chunkOriginX,
		position.z - chunkOriginZ,
		position.y);
	{
		std::lock_guard<std::mutex> lock(*tabChunks_mutex);
		chunk->deleter();
	}
	return true;
}

bool Player::findBlockingNormal(
	const glm::vec3 &center,
	const glm::vec3 &previousCenter,
	const glm::vec2 &direction,
	glm::vec2 &normal,
	const glm::ivec2 *ignoredBlock,
	glm::ivec2 *blockingBlock) const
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
			if (ignoredBlock && ignoredBlock->x == blockX && ignoredBlock->y == blockZ)
				continue;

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
				if (blockingBlock)
					*blockingBlock = glm::ivec2(blockX, blockZ);
				foundBlockingBlock = true;
			}
		}
	}
	return foundBlockingBlock;
}

void Player::moveWithCollision(
	const glm::vec3 &direction,
	float distance,
	bool dashThroughOneBlock)
{
	const glm::vec2 horizontalDirection(direction.x, direction.z);
	if (distance <= 0.000001f || glm::length(horizontalDirection) <= 0.000001f)
		return;

	const int steps = static_cast<int>(std::ceil(distance / (collisionRadius * 0.5f)));
	const glm::vec2 step = glm::normalize(horizontalDirection) * distance / static_cast<float>(steps);
	glm::ivec2 ignoredDashBlock(-1);
	bool hasIgnoredDashBlock = false;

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
			glm::ivec2 blockingBlock(-1);
			if (!enableColision || !findBlockingNormal(
				candidate,
				position,
				stepDirection,
				normal,
				hasIgnoredDashBlock ? &ignoredDashBlock : nullptr,
				&blockingBlock))
			{
				position.x += allowedStep.x;
				position.z += allowedStep.y;
				break;
			}

			if (dashThroughOneBlock && !hasIgnoredDashBlock)
			{
				ignoredDashBlock = blockingBlock;
				hasIgnoredDashBlock = true;
				continue;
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
