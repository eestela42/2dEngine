#include <classes/ECS/Systems/SystemChase.hpp>
#include <classes/ECS/Systems/SystemUtils.hpp>

#include <algorithm>

SystemChase::SystemChase()
{
	flag_components.set(0);
	flag_components.set(1);
	flag_info.set(0);
	flag_info.set(2);
}

SystemChase::~SystemChase()
{
}

void SystemChase::apply(std::vector<void*> &data)
{
	glm::vec3 *positions = array<glm::vec3>(0);
	glm::vec3 *movements = array<glm::vec3>(1);
	std::vector<std::vector<AChunk*>> *tabChunks = static_cast<std::vector<std::vector<AChunk*>>*>(data[0]);
	std::mutex *tabChunks_mutex = static_cast<std::mutex*>(data[1]);
	glm::vec3 playerPos = *static_cast<glm::vec3*>(data[2]);

	for (unsigned int entity_id : entity_ids)
	{
		if (!hasRequiredFlags(entity_id))
			continue;

		const glm::vec3 pos = positions[entity_id];
		glm::vec3 &movement = movements[entity_id];
		movement.x = 0;
		movement.y = 0;

		AChunk *chunk = getChunk(*tabChunks, *tabChunks_mutex, pos);
		if (!chunk)
			continue;

		/* 0.5 block toward the player, or less to stop on it:
		   normalizing a zero vector made the position NaN for good */
		glm::vec3 direction = playerPos - pos;
		direction.z = 0;
		const float distance = glm::length(direction);
		if (distance > 0.0001f)
		{
			direction *= std::min(0.5f, distance) / distance;
			movement.x = direction.x;
			movement.y = direction.y;
		}

		tabChunks_mutex->lock();
		chunk->deleter();
		tabChunks_mutex->unlock();
	}
}



