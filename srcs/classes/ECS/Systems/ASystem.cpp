#include <classes/ECS/System.hpp>
#include <stdexcept>

ASystem::ASystem()
{
}

ASystem::~ASystem()
{
}

void ASystem::setEntityRegistry(std::vector<Entity> &entities)
{
	entity_registry = &entities;
}

std::bitset<8> *ASystem::getEntityInfo(unsigned int entity_id)
{
	if (!entity_registry)
		throw std::logic_error("System entity registry has not been configured");

	return entity_registry->at(entity_id).getFlagInfoAddr();
}

bool ASystem::hasRequiredFlags(unsigned int entity_id)
{
	if (!entity_registry)
		throw std::logic_error("System entity registry has not been configured");

	const std::bitset<8> entity_flags = entity_registry->at(entity_id).getFlagCompo();
	return (entity_flags & flag_components) == flag_components;
}


std::bitset<8> ASystem::getFlagCompo()
{

	return flag_components;
}

std::bitset<8> ASystem::getFlagInfo()
{
	return flag_info;
}

void ASystem::apply(std::vector<void*> &data)
{
	(void)data;
}

