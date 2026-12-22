#include <classes/ECS/ECS.hpp>
#include <classes/ECS/Systems/SystemChase.hpp>
#include <classes/ECS/Systems/SystemGarvity.hpp>
#include <classes/ECS/Systems/SystemGetChunk.hpp>
#include <classes/ECS/Systems/SystemIsOnGround.hpp>
#include <classes/ECS/Systems/SystemMove.hpp>
#include <glm/glm.hpp>
#include <algorithm>
#include <stdexcept>


ECS::ECS(std::vector<std::vector<AChunk*>> 	&tabChunks, std::mutex &tabChunks_mutex,
			glm::vec3 &playerPos, std::mutex &playerPos_mutex,
			bool &endThread, std::mutex &endThread_mutex,
			std::vector<unsigned char> **entityPos, std::mutex &entityPos_mutex)

		: tabChunks(tabChunks), 	tabChunks_mutex(tabChunks_mutex),
		playerPos(playerPos), 		playerPos_mutex(playerPos_mutex),
		endThread(endThread), 		endThread_mutex(endThread_mutex),
		entityPos(entityPos), 		entityPos_mutex(entityPos_mutex)
{
	/*
	Activate the system and components we want
	*/
	
	// systems.push_back(new SystemGetChunk());
	// systems.push_back(new SystemIsOnGround());
	systems.push_back(new SystemChase());
	// systems.push_back(new SystemGarvity());
	systems.push_back(new SystemMove());

	// position
	components.push_back(new Component(0, sizeof(glm::vec3)));
	//movement
	components.push_back(new Component(1, sizeof(glm::vec3)));
	*entityPos = components[0]->getComponents();
}

ECS::~ECS()
{
	for (ASystem *system : systems)
		delete system;
	for (Component *component : components)
		delete component;
}

void ECS::printAll()
{
	int i = 0;
	for (auto entity : entities)
	{
		std::cout << "Entity : " << i++ << std::endl;
		for (auto compo : components)
		{
			std::cout << "Component : " << i << std::endl;
			std::vector<id> compo_id = entity.getComponents();
			bool found = false;
			for (auto id : compo_id)
			{
				if (id.type == compo->getId())
				{
					found = true;
					glm::vec3 *pos = (glm::vec3*)compo->getComponent(id.value);
					std::cout << "value : " << (*pos).x << " "  << (*pos).y << " " << (*pos).z << std::endl;
				}
			}
			if (!found)
				std::cout << "not found" << std::endl;
			i++;
		}
	}
}

void ECS::addEntity()
{
	Entity entity;
	glm::vec3 tmp_pos(0, 0, 0);
	entity.addComponent(0, components[0]->addComponent(&tmp_pos));

	glm::vec3 tmp_mov(0, 0, 0);
	entity.addComponent(1, components[1]->addComponent(&tmp_mov));
	entities.push_back(entity);
	if (systems_setup)
	{
		const unsigned int entity_id = static_cast<unsigned int>(entities.size() - 1);
		for (ASystem *system : systems)
		{
			if ((entity.getFlagCompo() & system->flag_components) == system->flag_components)
				system->entity_ids.push_back(entity_id);
		}
	}
}

void ECS::addEntity(int x, int y, int z)
{
	Entity entity;
	glm::vec3 tmp_pos(x, y, z);
	entity.addComponent(0, components[0]->addComponent(&tmp_pos));

	glm::vec3 tmp_mov(0, 0, 0);
	entity.addComponent(1, components[1]->addComponent(&tmp_mov));
	entities.push_back(entity);
	if (systems_setup)
	{
		const unsigned int entity_id = static_cast<unsigned int>(entities.size() - 1);
		for (ASystem *system : systems)
		{
			if ((entity.getFlagCompo() & system->flag_components) == system->flag_components)
				system->entity_ids.push_back(entity_id);
		}
	}
}

void ECS::removeEntity(int index)
{
	if (index < 0 || static_cast<std::size_t>(index) >= entities.size())
		throw std::out_of_range("ECS::removeEntity index is out of range");

	const std::vector<id> removed_components = entities[index].getComponents();
	std::vector<Component*> component_types;
	component_types.reserve(removed_components.size());
	for (const id &component_id : removed_components)
	{
		auto component = std::find_if(components.begin(), components.end(),
			[&component_id](Component *candidate) { return candidate->getId() == component_id.type; });
		if (component == components.end())
			throw std::logic_error("Entity contains an unregistered component");
		component_types.push_back(*component);
	}

	for (std::size_t i = 0; i < removed_components.size(); ++i)
	{
		const id &component_id = removed_components[i];
		Component *component = component_types[i];
		component->removeComponent(component_id.value);
		for (Entity &entity : entities)
			entity.shiftComponentOffset(component_id.type, component_id.value, component->getDataSize());
	}

	entities.erase(entities.begin() + index);
	for (ASystem *system : systems)
	{
		auto &entity_ids = system->entity_ids;
		entity_ids.erase(std::remove(entity_ids.begin(), entity_ids.end(), static_cast<unsigned int>(index)),
			entity_ids.end());
		for (unsigned int &entity_id : entity_ids)
		{
			if (entity_id > static_cast<unsigned int>(index))
				--entity_id;
		}
	}
}

void ECS::setupSystems()
{
	for (ASystem *system : systems)
	{
		system->setEntityRegistry(entities);
		system->entity_ids.clear();
		system->component_ids.clear();
		system->component_sizes.clear();
		system->component_arrays.clear();

		for (unsigned int component_id = 0; component_id < system->flag_components.size(); ++component_id)
		{
			if (!system->flag_components.test(component_id))
				continue;

			auto component = std::find_if(components.begin(), components.end(),
				[component_id](Component *candidate) { return candidate->getId() == component_id; });
			if (component == components.end())
				throw std::logic_error("ECS system requires an unregistered component");

			system->component_ids.push_back(component_id);
			system->component_sizes.push_back((*component)->getDataSize());
			system->component_arrays.push_back((*component)->getComponents());
		}

		for (unsigned int entity_id = 0; entity_id < entities.size(); ++entity_id)
		{
			const std::bitset<8> entity_flags = entities[entity_id].getFlagCompo();
			if ((entity_flags & system->flag_components) == system->flag_components)
			{
				for (std::size_t component_index = 0; component_index < system->component_ids.size(); ++component_index)
				{
					const unsigned int component_id = system->component_ids[component_index];
					const int component_offset = entities[entity_id].getComponent(component_id);
					const std::size_t expected_offset =
						static_cast<std::size_t>(entity_id) * system->component_sizes[component_index];
					if (component_offset < 0 || static_cast<std::size_t>(component_offset) != expected_offset)
						throw std::logic_error("System component arrays must be indexed by entity ID");
				}
				system->entity_ids.push_back(entity_id);
			}
		}
	}
	systems_setup = true;
}

void ECS::setTicksPerSecond(int ticks)
{
	ticksPerSecond = ticks > 0 ? ticks : 1;
}

void ECS::update()
{
	std::chrono::steady_clock::time_point begin = std::chrono::steady_clock::now();
	std::chrono::steady_clock::time_point lastFrame = std::chrono::steady_clock::now();

	int nbr = 0;
	int nbrTick = ticksPerSecond;
	int timeSleepToTick = 1000 / nbrTick;


	/*
	The loop runs while the thread is up
	*/
	endThread_mutex.lock();
	while (!endThread)
	{
		endThread_mutex.unlock();
		if (std::chrono::steady_clock::now() - lastFrame < std::chrono::milliseconds(timeSleepToTick))
		{
			//sleep remainign time
			std::this_thread::sleep_for(std::chrono::milliseconds(timeSleepToTick) - ( std::chrono::steady_clock::now() - lastFrame));
		}
		lastFrame = std::chrono::steady_clock::now();

		if (PROFILER_ON)
			Profiler::StartTracking("ECS cycle");
		nbr++;

		/*
		This is where the logic happens
		*/
		cycle();
		
		
		if (false && std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - begin).count() >= 1000)
		{
			std::cout << "ECS cycles : " << nbr << std::endl;
			nbr = 0;
			begin = std::chrono::steady_clock::now();
		}
		if (PROFILER_ON)
			Profiler::StopTracking("ECS cycle");
		// return ;
		endThread_mutex.lock();
	}
	endThread_mutex.unlock();

}

/*
Prepare shared data needed by a system, such as chunks or player position.
*/
void ECS::prepareData(ASystem &system, std::vector<void*> &data,
					glm::vec3 &cp_playerPose,
					std::unordered_map<glm::ivec2, AChunk*, IVec2Hash, IVec2Equal> &chunks_needed)
{
	data.clear();

	for (unsigned int info_id = 0; info_id < system.flag_info.size(); ++info_id)
	{
		if (!system.flag_info.test(info_id))
			continue;
		if (info_id == 0)
		{
			data.push_back(static_cast<void*>(&tabChunks));
			data.push_back(static_cast<void*>(&tabChunks_mutex));
		}
		else if (info_id == 1)
			data.push_back(static_cast<void*>(&entityPos_mutex));
		else if (info_id == 2)
			data.push_back(static_cast<void*>(&cp_playerPose));
		else if (info_id == 3)
			data.push_back(static_cast<void*>(&chunks_needed));
	}
}

void ECS::cycle()
{
	playerPos_mutex.lock();
	glm::vec3 cp_playerPose = playerPos;
	playerPos_mutex.unlock();

	std::vector<const char *> systemeNames = {"SystemGetChunk", "SystemIsOnGround", "SystemChase", "SystemGarvity", "SystemMove"};

	
	/*
	child pornography player pos
	*/
	cp_playerPose = {cp_playerPose.x, cp_playerPose.z, cp_playerPose.y};
	
	int y = 0;
	if (!systems_setup)
		setupSystems();
	for (auto system : systems)
	{
		if (PROFILER_ON)
			Profiler::StartTracking(systemeNames[y]);
		std::vector<void*> data;
		prepareData(*system, data, cp_playerPose, chunks_needed);
		system->apply(data);
		if (PROFILER_ON)
			Profiler::StopTracking(systemeNames[y]);
		y++;
	}
	// tabChunks_mutex.lock();
	// for (auto chunk : chunks_needed)
	// {
	// 	chunk.second->deleter();
	// 	chunk.second = NULL;
	// }
	// chunks_needed.clear();
	// tabChunks_mutex.unlock();
}


