#ifndef RAGDOLL_HPP
#define RAGDOLL_HPP

#include <glm/glm.hpp>
#include <classes/ECS/ECS.hpp>
#include <classes/Game/EntityModels.hpp>
#include <classes/Frustum.hpp>

/*
The bodies of the dead walkers: they fall, tumble, lie on the ground and on the blocks, and the bombs throw them.

A body is a set of points (its joints) that fall freely, and of links that keep the distance between two of them.
There is no angle and no rotation to compute: a point is moved, then the links are corrected a few times.

Only for the eyes: the ECS has already forgotten them. The main thread owns them.

	each frame: ragdolls_follow_ecs(ragdolls, snapshot);		the new dead, the explosions
	            ragdolls_update(ragdolls, dt);
	            count = ragdolls_collect(ragdolls, frustum, looks);	what the renderer needs

No OpenGL here, EntityRenderer draws them.
*/
#define RAGDOLL_MAX		512

enum e_joint
{
	JOINT_HEAD,
	JOINT_RIGHT_SHOULDER,
	JOINT_LEFT_SHOULDER,
	JOINT_RIGHT_HIP,
	JOINT_LEFT_HIP,
	JOINT_RIGHT_ELBOW,
	JOINT_LEFT_ELBOW,
	JOINT_RIGHT_HAND,
	JOINT_LEFT_HAND,
	JOINT_RIGHT_KNEE,
	JOINT_LEFT_KNEE,
	JOINT_RIGHT_FOOT,
	JOINT_LEFT_FOOT,
	JOINT_COUNT
};

typedef struct s_ragdoll_settings
{
	int		max = 256;			// bodies at once, the oldest leaves its place. RAGDOLL_MAX at most
	float	seconds = 10;		// before it disappears
	float	random = 1;			// how different two deaths are. 0: always the same, 2: wild
}	t_ragdoll_settings;

typedef struct s_ragdoll
{
	glm::vec3	now[JOINT_COUNT];
	glm::vec3	before[JOINT_COUNT];	// one step ago: the speed is the difference
	float		scale;
	int			clothes;				// see clothes_of
	float		age;
	float		quiet;					// seconds without moving
	bool		asleep;					// it lies there, nothing to compute
}	t_ragdoll;

typedef struct s_ragdolls
{
	t_ragdoll_settings	settings;
	int					count;
	t_ragdoll			list[RAGDOLL_MAX];
	t_tiles				tiles;			// the blocks they fall on
	float				late;			// time not computed yet, less than one step
	uint32_t			random;
	int					deaths_seen;	// see ragdolls_follow_ecs
	int					explosions_seen;
}	t_ragdolls;

/* For the renderer. The same in shaders/ragdoll/bones.glsl */
typedef struct s_ragdoll_look
{
	glm::mat4	bones[WALKER_BONES];
	glm::vec4	effect;					// x: the clothes. w: 0 visible, 1 gone
}	t_ragdoll_look;

t_ragdolls	*ragdolls_create(t_terrain terrain, const t_ragdoll_settings *settings);
void		ragdolls_free(t_ragdolls *ragdolls);

void		ragdoll_add(t_ragdolls *ragdolls, const t_death *death);
/* throws the bodies that are already there */
void		ragdolls_blast(t_ragdolls *ragdolls, const t_explosion *explosion);
void		ragdolls_follow_ecs(t_ragdolls *ragdolls, const t_snapshot *snapshot);
void		ragdolls_update(t_ragdolls *ragdolls, float dt);
/* The bodies the frustum sees. looks: room for RAGDOLL_MAX. Return how many */
int			ragdolls_collect(const t_ragdolls *ragdolls, const t_frustum *frustum, t_ragdoll_look *looks);

#endif
