#ifndef SYSTEM_MOVE_HPP
#define SYSTEM_MOVE_HPP

#include <classes/ECS/System.hpp>

class SystemMove : public ASystem
{
public:
	SystemMove();
	~SystemMove();
	void apply(std::vector<void*> &data) override;
};

#endif
