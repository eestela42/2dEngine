#include <classes/Game/bomb.hpp>

#include <algorithm>
#include <cmath>
#include <stdexcept>

Bomb::Bomb(const glm::ivec3 &position, float fuseSeconds, int blastRadius)
	: position(position), remainingFuse(fuseSeconds), blastRadius(blastRadius)
{
	if (!std::isfinite(fuseSeconds) || fuseSeconds < 0.0f)
		throw std::invalid_argument("Bomb fuse must be a finite, non-negative duration");
	if (blastRadius < 0)
		throw std::invalid_argument("Bomb blast radius must be non-negative");
}

bool Bomb::Update(float deltaTime)
{
	if (!std::isfinite(deltaTime) || deltaTime < 0.0f)
		throw std::invalid_argument("Bomb delta time must be finite and non-negative");
	if (exploded)
	{
		explosionElapsed = std::min(explosionElapsed + deltaTime, explosionDuration);
		return false;
	}

	remainingFuse -= deltaTime;
	if (remainingFuse > 0.0f)
		return false;

	remainingFuse = 0.0f;
	exploded = true;
	return true;
}

bool Bomb::HasExploded() const
{
	return exploded;
}

bool Bomb::IsAnimationFinished() const
{
	return exploded && explosionElapsed >= explosionDuration;
}

float Bomb::GetRemainingFuse() const
{
	return remainingFuse;
}

float Bomb::GetExplosionProgress() const
{
	if (!exploded)
		return 0.0f;
	return std::min(explosionElapsed / explosionDuration, 1.0f);
}

const glm::ivec3 &Bomb::GetPosition() const
{
	return position;
}

std::vector<glm::ivec3> Bomb::GetExplosionCells() const
{
	std::vector<glm::ivec3> cells;
	cells.reserve(1 + static_cast<std::size_t>(blastRadius) * 4);
	cells.push_back(position);

	for (int distance = 1; distance <= blastRadius; ++distance)
	{
		cells.emplace_back(position.x + distance, position.y, position.z);
		cells.emplace_back(position.x - distance, position.y, position.z);
		cells.emplace_back(position.x, position.y, position.z + distance);
		cells.emplace_back(position.x, position.y, position.z - distance);
	}

	return cells;
}
