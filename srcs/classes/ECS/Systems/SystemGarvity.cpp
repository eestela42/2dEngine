#include <classes/ECS/Systems/SystemGarvity.hpp>

SystemGarvity::SystemGarvity()
{
	flag_components.set(1);
}

SystemGarvity::~SystemGarvity()
{
}

void SystemGarvity::apply(std::vector<void*> &data)
{
	(void)data;
	glm::vec3 *movements = array<glm::vec3>(1);

	for (unsigned int entity_id : entity_ids)
	{
		if (!hasRequiredFlags(entity_id))
			continue;

		std::bitset<8> *flag_info = getEntityInfo(entity_id);
		glm::vec3 &movement = movements[entity_id];
		if (flag_info->test(0) && movement.z <= 0)
		{
			movement.z = 0;
			continue;
		}
		if (movement.z > -1)
			movement.z -= 0.1;
	}
}

