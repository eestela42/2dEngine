#include <classes/ECS/Systems/SystemIsOnGround.hpp>
#include <classes/ECS/Systems/SystemUtils.hpp>

SystemIsOnGround::SystemIsOnGround()
{
	flag_components.set(0);
	flag_info.set(0);
}

SystemIsOnGround::~SystemIsOnGround()
{
}

void SystemIsOnGround::apply(std::vector<void*> &data)
{
	glm::vec3 *positions = array<glm::vec3>(0);
	std::vector<std::vector<AChunk*>> *tabChunks = static_cast<std::vector<std::vector<AChunk*>>*>(data[0]);
	std::mutex *tabChunks_mutex = static_cast<std::mutex*>(data[1]);

	for (unsigned int entity_id : entity_ids)
	{
		if (!hasRequiredFlags(entity_id))
			continue;

		std::bitset<8> *flag_info = getEntityInfo(entity_id);
		glm::vec3 &pos = positions[entity_id];
		AChunk *chunk = getChunk(*tabChunks, *tabChunks_mutex, pos);

		if (!chunk)
		{
			flag_info->reset(0);
			continue;
		}

		glm::vec3 modPos = getModPos(pos);
		bool isFilled = chunk->pubIsFilled(modPos.x, modPos.y, modPos.z - 1);

		if (isFilled)
			flag_info->set(0);
		else
			flag_info->reset(0);

		tabChunks_mutex->lock();
		chunk->deleter();
		tabChunks_mutex->unlock();
	}

}


