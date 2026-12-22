#ifndef SYSTEM_HPP
#define SYSTEM_HPP

#include <bitset>
#include <algorithm>
#include <stdexcept>
#include <vector>
#include <classes/ECS/Entity.hpp>

class ASystem
{
	protected :
		std::vector<Entity> *entity_registry = nullptr;

		std::bitset<8> *getEntityInfo(unsigned int entity_id);
		bool hasRequiredFlags(unsigned int entity_id);

		template <typename T>
		T *array(unsigned int component_id)
		{
			auto component = std::find(component_ids.begin(), component_ids.end(), component_id);
			if (component == component_ids.end())
				throw std::logic_error("System does not store the requested component");

			const std::size_t component_index = static_cast<std::size_t>(component - component_ids.begin());
			if (component_index >= component_arrays.size() || component_index >= component_sizes.size())
				throw std::logic_error("System component array is not configured");

			std::vector<unsigned char> *values = component_arrays[component_index];
			if (component_sizes[component_index] != sizeof(T) || values->size() % sizeof(T) != 0)
				throw std::logic_error("System component array has an incompatible data size");
			return reinterpret_cast<T*>(values->data());
		}

	public :
		std::bitset<8> flag_components;	// pos:0 movement:1
		std::bitset<8> flag_info; 		//tabChunk:0

		ASystem();
		virtual ~ASystem();

		std::vector<unsigned int> entity_ids;
		std::vector<unsigned int> component_ids;
		std::vector<unsigned int> component_sizes;
		std::vector<std::vector<unsigned char>*> component_arrays;

		void setEntityRegistry(std::vector<Entity> &entities);
		
		std::bitset<8> getFlagCompo();
		std::bitset<8> getFlagInfo();

		virtual void apply(std::vector<void*> &data);
};

#endif

