#include <classes/Game/BombManager.hpp>

#include <algorithm>
#include <cmath>
#include <random>
#include <stdexcept>

#include <classes/Game/Player.hpp>
#include <classes/Game/mesh.hpp>
#include <classes/ShaderHandler.hpp>
#include <classes/Texture/TextureLoader.hpp>
#include <classes/ElementBufferObject.hpp>
#include <classes/VAO/VertexArrayObject.hpp>
#include <classes/VertexBufferObject.hpp>
#include "../../../imgui/imgui.h"

BombManager::BombManager(Player &player, ShaderHandler &shaderHandler)
	: player(player), shaderHandler(shaderHandler)
{
	bombMesh.reset(new mesh("object3d/bomb.obj"));
	if (!bombMesh->hasTexture || bombMesh->materialRanges.empty()
		|| bombMesh->materialRanges.front().texturePath.empty())
		throw std::runtime_error("Bomb model is missing its diffuse texture");

	bombTextureId = TextureLoader::LoadTexture(
		bombMesh->materialRanges.front().texturePath).id;
	glBindTexture(GL_TEXTURE_2D, bombTextureId);
	glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
	glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
	glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
	glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
	glBindTexture(GL_TEXTURE_2D, 0);

	bombVAO.reset(new VertexArrayObject(
		new VertexBufferObject(bombMesh->dataStruct),
		new ElementBufferObject(bombMesh->shapeAssemblyData),
		shaderHandler.GetShader("model_texture")));
}

BombManager::~BombManager()
{
	if (bombTextureId)
		glDeleteTextures(1, &bombTextureId);
}

void BombManager::Update(float deltaTime)
{
	animationTime += deltaTime;

	glm::ivec3 requestedPosition;
	if (player.ConsumeBombPlacementRequest(requestedPosition))
		PlaceBomb(requestedPosition);

	for (Bomb &bomb : bombs)
	{
		if (!bomb.Update(deltaTime))
			continue;

		const std::vector<glm::ivec3> destroyedBlocks =
			player.TriggerExplosionAt(bomb.GetPosition(), bombRange);
		SpawnBoosts(destroyedBlocks);
	}

	CollectBoosts();
	bombs.erase(
		std::remove_if(
			bombs.begin(),
			bombs.end(),
			[](const Bomb &bomb)
			{
				return bomb.IsAnimationFinished();
			}),
		bombs.end());
}

void BombManager::Draw(const glm::mat4 &view, const glm::mat4 &projection)
{
	if (bombs.empty() && boostPickups.empty())
		return;

	shaderHandler.Use("model_texture");
	Shader *shader = Shader::GetActiveShader();
	shader->Setmat4("view", view);
	shader->Setmat4("proj", projection);
	shader->SetInt("useTexture", 1);
	shader->SetBool("useSolidColor", false);
	shader->SetTexture("ourTexture", bombTextureId, GL_TEXTURE0);
	bombVAO->Bind();

	for (const Bomb &bomb : bombs)
	{
		if (!bomb.HasExploded())
		{
			DrawAt(bomb.GetPosition(), 0.8f);
			continue;
		}

		const float progress = bomb.GetExplosionProgress();
		const std::vector<glm::ivec3> cells = bomb.GetExplosionCells();
		const std::size_t visibleCellCount = std::min(
			cells.size(),
			static_cast<std::size_t>(1 + 4 * static_cast<int>(
				progress * static_cast<float>(cells.size() - 1) / 4.0f)));

		shader->SetBool("useSolidColor", true);
		shader->SetFloat4(
			"solidColor", 1.0f, 0.35f + 0.45f * progress, 0.02f, 1.0f - progress);
		glEnable(GL_BLEND);
		glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
		glDepthMask(GL_FALSE);
		for (std::size_t i = 0; i < visibleCellCount; ++i)
			DrawAt(cells[i], 0.9f);
		glDepthMask(GL_TRUE);
		glDisable(GL_BLEND);
		shader->SetBool("useSolidColor", false);
	}

	shader->SetInt("useTexture", 0);
	shader->SetBool("useSolidColor", true);
	for (const BoostPickup &pickup : boostPickups)
	{
		glm::vec3 color;
		switch (pickup.type)
		{
			case BoostType::BombRange:
				color = glm::vec3(1.0f, 0.35f, 0.1f);
				break;
			case BoostType::BombCapacity:
				color = glm::vec3(0.2f, 0.55f, 1.0f);
				break;
			case BoostType::Dash:
				color = glm::vec3(0.2f, 1.0f, 0.35f);
				break;
		}

		const float bob = std::sin(
			animationTime * 4.0f + pickup.position.x + pickup.position.z) * 0.1f;
		const glm::vec3 center(
			static_cast<float>(pickup.position.x) + 0.5f,
			static_cast<float>(pickup.position.y) + 0.55f + bob,
			static_cast<float>(pickup.position.z) + 0.5f);
		const glm::mat4 model = glm::translate(glm::mat4(1.0f), center)
			* glm::scale(glm::mat4(1.0f), glm::vec3(0.45f));
		shader->Setmat4("model", model);
		shader->SetFloat4("solidColor", color.r, color.g, color.b, 1.0f);
		glDrawElements(
			GL_TRIANGLES,
			static_cast<GLsizei>(bombVAO->GetIndicesSize()),
			GL_UNSIGNED_INT,
			nullptr);
	}

	shader->SetBool("useSolidColor", false);
	shader->SetInt("useTexture", 1);
	bombVAO->Unbind();
}

void BombManager::DrawUI()
{
	ImGui::Text(
		"Bomb range: %d | Capacity: %d | Dash charges: %d",
		bombRange, bombCapacity, player.GetDashCharges());

	if (ImGui::Button("Place test bomb"))
	{
		const glm::vec3 position = player.GetPosition();
		const glm::vec3 direction = player.GetMovementDirection();
		const int cellX = static_cast<int>(std::floor(position.x))
			+ (direction.x > 0.3f ? 1 : direction.x < -0.3f ? -1 : 0);
		const int cellZ = static_cast<int>(std::floor(position.z))
			+ (direction.z > 0.3f ? 1 : direction.z < -0.3f ? -1 : 0);
		PlaceBomb(glm::ivec3(
			cellX, static_cast<int>(std::floor(position.y)), cellZ));
	}

	ImGui::Text("Bombs on map: %zu", bombs.size());
	for (std::size_t i = 0; i < bombs.size(); ++i)
	{
		if (bombs[i].HasExploded())
			ImGui::Text("Bomb %zu: explosion", i + 1);
		else
			ImGui::Text("Bomb %zu: %.1f s", i + 1, bombs[i].GetRemainingFuse());
	}
	if (placementBlocked)
		ImGui::Text("Bomb placement blocked (wall, occupied cell, or capacity).");
	ImGui::Text("Boosts on map: %zu", boostPickups.size());
}

bool BombManager::PlaceBomb(const glm::ivec3 &position)
{
	const int activeBombCount = static_cast<int>(std::count_if(
		bombs.begin(),
		bombs.end(),
		[](const Bomb &bomb)
		{
			return !bomb.HasExploded();
		}));
	if (activeBombCount >= bombCapacity)
	{
		placementBlocked = true;
		return false;
	}

	const bool occupied = std::any_of(
		bombs.begin(),
		bombs.end(),
		[&position](const Bomb &bomb)
		{
			return bomb.GetPosition() == position;
		});
	if (occupied || !player.CanPlaceBombAt(position))
	{
		placementBlocked = true;
		return false;
	}

	bombs.emplace_back(position, 5.0f, bombRange);
	placementBlocked = false;
	return true;
}

void BombManager::SpawnBoosts(const std::vector<glm::ivec3> &destroyedBlocks)
{
	static std::mt19937 randomEngine(std::random_device{}());
	std::uniform_int_distribution<int> dropChance(0, 99);
	std::uniform_int_distribution<int> boostType(0, 2);

	for (const glm::ivec3 &position : destroyedBlocks)
	{
		if (dropChance(randomEngine) >= 20)
			continue;
		boostPickups.push_back({
			position,
			static_cast<BoostType>(boostType(randomEngine))
		});
	}
}

void BombManager::CollectBoosts()
{
	const glm::vec3 playerPosition = player.GetPosition();
	const float pickupDistanceSquared = 0.65f * 0.65f;
	for (auto pickup = boostPickups.begin(); pickup != boostPickups.end();)
	{
		const float dx = playerPosition.x - (pickup->position.x + 0.5f);
		const float dz = playerPosition.z - (pickup->position.z + 0.5f);
		if (dx * dx + dz * dz > pickupDistanceSquared)
		{
			++pickup;
			continue;
		}

		switch (pickup->type)
		{
			case BoostType::BombRange:
				bombRange = std::min(bombRange + 2, 40);
				break;
			case BoostType::BombCapacity:
				bombCapacity = std::min(bombCapacity + 1, 5);
				break;
			case BoostType::Dash:
				player.GrantDashCharge();
				break;
		}
		pickup = boostPickups.erase(pickup);
	}
}

void BombManager::DrawAt(const glm::ivec3 &cell, float scale)
{
	const glm::vec3 center(
		static_cast<float>(cell.x) + 0.5f,
		static_cast<float>(cell.y) + 0.5f,
		static_cast<float>(cell.z) + 0.5f);
	const glm::mat4 model = glm::translate(glm::mat4(1.0f), center)
		* glm::scale(glm::mat4(1.0f), glm::vec3(scale));
	Shader::GetActiveShader()->Setmat4("model", model);
	glDrawElements(
		GL_TRIANGLES,
		static_cast<GLsizei>(bombVAO->GetIndicesSize()),
		GL_UNSIGNED_INT,
		nullptr);
}
