#ifndef BOMB_MANAGER_HPP
#define BOMB_MANAGER_HPP

#include <memory>
#include <vector>

#include <glm/glm.hpp>

#include <classes/Game/bomb.hpp>

class Player;
class ShaderHandler;
class VertexArrayObject;
class mesh;

enum class BoostType
{
	BombRange,
	BombCapacity,
	Dash
};

struct BoostPickup
{
	glm::ivec3 position;
	BoostType type;
};

class BombManager
{
public:
	BombManager(Player &player, ShaderHandler &shaderHandler);
	~BombManager();

	void Update(float deltaTime);
	void Draw(const glm::mat4 &view, const glm::mat4 &projection);
	void DrawUI();

private:
	bool PlaceBomb(const glm::ivec3 &position);
	void SpawnBoosts(const std::vector<glm::ivec3> &destroyedBlocks);
	void CollectBoosts();
	void DrawAt(const glm::ivec3 &cell, float scale);

	Player &player;
	ShaderHandler &shaderHandler;
	std::unique_ptr<mesh> bombMesh;
	std::unique_ptr<VertexArrayObject> bombVAO;
	unsigned int bombTextureId = 0;
	std::vector<Bomb> bombs;
	std::vector<BoostPickup> boostPickups;
	int bombRange = 20;
	int bombCapacity = 1;
	float animationTime = 0.0f;
	bool placementBlocked = false;
};

#endif
