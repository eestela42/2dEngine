#ifndef BOMB_HPP
#define BOMB_HPP

#include <vector>

#include <glm/glm.hpp>

class Bomb
{
public:
	static constexpr float explosionDuration = 0.8f;

	Bomb(const glm::ivec3 &position, float fuseSeconds = 5.0f, int blastRadius = 20);

	// Returns true only on the update that detonates the bomb.
	bool Update(float deltaTime);
	bool HasExploded() const;
	bool IsAnimationFinished() const;
	float GetRemainingFuse() const;
	float GetExplosionProgress() const;
	const glm::ivec3 &GetPosition() const;
	std::vector<glm::ivec3> GetExplosionCells() const;

private:
	glm::ivec3 position;
	float remainingFuse;
	int blastRadius;
	bool exploded = false;
	float explosionElapsed = 0.0f;
};

#endif
