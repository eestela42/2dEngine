#ifndef SYSTEM_CHASE_HPP
#define SYSTEM_CHASE_HPP

#include <classes/ECS/System.hpp>

class SystemChase : public ASystem
{
public:
	SystemChase();
	~SystemChase();
	void apply(std::vector<void*> &data) override;
};

#endif
