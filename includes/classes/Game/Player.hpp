#ifndef PLAYER_HPP
#define PLAYER_HPP

#include <mutex>
#include <vector>

#include <glm/glm.hpp>

#include <classes/Game/Camera.hpp>
#include <classes/Window.hpp>
#include <interfaces/Interface_Input.hpp>

class AChunk;

class Player : public I_Input
{
public:
	Player(Window *window, Camera &camera);

	void SendInput(const InputFrame &input) override;
	void DrawUI();
	void TriggerExplosion();
	std::vector<glm::ivec3> TriggerExplosionAt(const glm::ivec3 &position, int explosionRadius);
	bool ConsumeBombPlacementRequest(glm::ivec3 &position);
	bool CanPlaceBombAt(const glm::ivec3 &position) const;
	void GrantDashCharge();
	int GetDashCharges();
	glm::vec3 &GetPosition();
	glm::vec3 GetMovementDirection();
	std::mutex &GetPositionMutex();

	void SetupChunks(std::vector<std::vector<AChunk*>> &tabChunks, std::mutex &tabChunks_mutex);


private:
	std::vector<glm::ivec3> explodeAtPosition(const glm::ivec3 &position, int explosionRadius);
	bool tryGetBlockState(const glm::ivec3 &position, bool &isFilled) const;
	bool isBlockFilled(int blockX, int blockZ, int blockHeight) const;
	bool findBlockingNormal(
		const glm::vec3 &center,
		const glm::vec3 &previousCenter,
		const glm::vec2 &direction,
		glm::vec2 &normal,
		const glm::ivec2 *ignoredBlock = nullptr,
		glm::ivec2 *blockingBlock = nullptr) const;
	void moveWithCollision(const glm::vec3 &direction, float distance, bool dashThroughOneBlock = false);

	Window *window;
	Camera &camera;
	float speed = 0.10f;
	float collisionRadius = 0.2f;
	const glm::vec3 worldUp = glm::vec3(0.0f, 1.0f, 0.0f);
	glm::vec3 position = glm::vec3(0.0f);
	glm::vec3 movementDirection = glm::vec3(0.0f, 0.0f, -1.0f);
	std::mutex positionMutex;
	bool autoMove = false;
	bool enableColision = true;
	bool bombPlacementRequested = false;
	int dashCharges = 0;

	//THIS IS TEMPORARY AND SHOULD BE PUT IN THE ECS
	std::vector<std::vector<AChunk*>> *tabChunks = nullptr;
	std::mutex *tabChunks_mutex = nullptr;
};

#endif
