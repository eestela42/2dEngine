#ifndef SYSTEM_IS_ON_GROUND_HPP
#define SYSTEM_IS_ON_GROUND_HPP

#include <classes/ECS/System.hpp>

class SystemIsOnGround : public ASystem
{
public:
	SystemIsOnGround();
	~SystemIsOnGround();
	void apply(std::vector<void*> &data) override;
};

#endif
