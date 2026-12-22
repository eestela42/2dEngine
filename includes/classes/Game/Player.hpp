#ifndef PLAYER_HPP
#define PLAYER_HPP

#include <mutex>
#include <vector>

#include <glm/glm.hpp>

#include <classes/ECS/Terrain.hpp>
#include <classes/Game/Camera.hpp>
#include <classes/Game/Guns.hpp>
#include <interfaces/Interface_Input.hpp>

class AChunk;
struct s_ecs;
class Window; /* only a pointer here: the headless build has no Window */
struct Params;

/*
The player: where it is, where it goes, what it holds. How its body moves is in PlayerAnimation.hpp.

It belongs to the main thread, but the chunk thread reads its position to know which chunks to load:
positionMutex is held when it changes.
*/
class Player : public I_Input
{
public:
	Player(Window *window, Camera &camera);

	/* start position, speed and collisions from the parameters */
	void ApplyParams(const Params &params);
	void SetPosition(const glm::vec3 &position);

	/* the keys and the mouse of one frame: moves, shoots, places bombs */
	void SendInput(const InputFrame &input) override;
	void DrawUI();
	/* removes the blocks in a cross around the player */
	void TriggerExplosion();
	/* under its feet */
	void PlaceBomb();
	int GetBombsPlaced() const;
	/* where the bullets go. Without it, the way the player walks */
	void AimAt(const glm::vec3 &point);
	void StopAiming();
	const t_guns &GetGuns() const;
	/* it shot a moment ago: it looks where it aims, not where it walks */
	bool IsAiming() const;
	/* where the body looks: the target when it aims, else the way it walks */
	glm::vec3 GetFacingDirection();
	glm::vec3 &GetPosition();
	glm::vec3 GetMovementDirection();
	std::mutex &GetPositionMutex();

	/* what it collides with, and who receives its bombs and bullets. Both are needed before the first input */
	bool SetupChunks(std::vector<std::vector<AChunk*>> &tabChunks, std::mutex &tabChunks_mutex);
	void SetupECS(s_ecs *ecs);


private:
	void explodeAtPosition();
	void useGuns(const InputFrame &input, bool active);
	glm::vec3 aimDirection() const;
	bool isBlockFilled(int blockX, int blockZ) const;
	/* the side of the block that stops it the most, false when the way is free */
	bool findBlockingNormal(
		const glm::vec3 &center,
		const glm::vec3 &previousCenter,
		const glm::vec2 &direction,
		glm::vec2 &normal) const;
	/* by small steps, sliding along the walls */
	void moveWithCollision(const glm::vec3 &direction, float distance);

	Window *window;
	Camera &camera;
	float speed = 0.10f;		// blocks per frame
	float sprint = 20.0f;		// times faster
	float collisionRadius = 0.2f;
	const glm::vec3 worldUp = glm::vec3(0.0f, 1.0f, 0.0f);
	glm::vec3 position = glm::vec3(0.0f);
	glm::vec3 movementDirection = glm::vec3(0.0f, 0.0f, -1.0f);	// the last one, when it stands
	std::mutex positionMutex;
	int bombsPlaced = 0;
	t_guns guns;
	bool hasAim = false;		// there is something to aim at: aimTarget
	glm::vec3 aimTarget = glm::vec3(0.0f);
	float aimTime = 0.0f;		// seconds left looking at the target
	double wheel = 0.0;			// a touchpad scrolls by small parts
	bool autoMove = false;
	bool enableColision = true;

	//THIS IS TEMPORARY AND SHOULD BE PUT IN THE ECS
	t_chunk_map chunks = {};
	s_ecs *ecs = nullptr;
};

#endif
