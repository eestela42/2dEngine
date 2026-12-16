#ifndef SYSTEM_GARVITY_HPP
#define SYSTEM_GARVITY_HPP

#include <classes/ECS/System.hpp>

class SystemGarvity : public ASystem
{
public:
	SystemGarvity();
	~SystemGarvity();
	void apply(std::vector<void*> &data) override;
};

#endif
