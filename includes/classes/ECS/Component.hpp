#ifndef COMPONENT_HPP
#define COMPONENT_HPP

#include <vector>
#include <cstring>



class Component
{
	private :
		unsigned int id;
		unsigned int data_size;
		std::vector<unsigned char> values;
	
	public :
		Component(unsigned int id, unsigned int data_size);
		~Component();
		
		unsigned int addComponent(void* value);
		void removeComponent(unsigned int index);
		unsigned int getDataSize() const { return data_size; }
		
		void* getComponent(unsigned int index);
		std::vector<unsigned char>* getComponents();

		unsigned int getId() {return id;};
		void print();
};






#endif 