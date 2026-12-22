#ifndef ECS_SYSTEMS_HPP
#define ECS_SYSTEMS_HPP

#include <classes/ECS/ECS.hpp>

typedef struct s_system
{
	const char	*name;
	void		(*run)(t_ecs *ecs);
}	t_system;

/* in the order they run */
extern const t_system	g_systems[];
extern const int		g_system_count;

#endif
