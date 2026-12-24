#ifndef GAS_HPP
#define GAS_HPP

#include <glm/glm.hpp>
#include <cstdint>
#include <vector>

#include <classes/ECS/ECS.hpp>
#include <classes/Frustum.hpp>

/*
Smoke, fire, dust, clouds: everything made of gas.

A gas is made of puffs: soft balls that move, grow and vanish.
shaders/gas looks through each ball, with 3D noise inside: together they look like one volume.

	gas_puff(gas, GAS_STEAM, position, 1);					one puff, 1 block wide
	gas_burst(gas, GAS_DUST, position, 2, 20);				20 puffs thrown in all directions
	gas_source(gas, GAS_SMOKE, position, 1, 15, dt);		a chimney: call it each frame, 15 puffs per second
	gas_explosion(gas, position, 3);						fire, smoke and dust

To add a gas: one name in e_gas, one line in g_gases (Gas.cpp). Nothing else, it is in the menu too.

Only the main thread uses it. No OpenGL here: it is drawn by GasRenderer.hpp.
*/
#define GAS_MAX				4096	// puffs. When it is full, a new one takes the place of another
#define GAS_MAX_CLOUDS		64
#define GAS_CLOUD_PUFFS		10
#define GAS_MAX_POISON		4096	// clouds of poison, the thickest ones
#define GAS_MAX_LOOKS		(GAS_MAX + GAS_MAX_CLOUDS * GAS_CLOUD_PUFFS + GAS_MAX_POISON)
#define GAS_CLOUD_AREA		1000.0f	// blocks: the clouds fill a square of this side around the camera
#define GAS_NOISE_SIZE		32

enum e_gas
{
	GAS_SMOKE,
	GAS_FIRE,
	GAS_DUST,
	GAS_STEAM,
	GAS_TOXIC,
	GAS_CLOUD,
	GAS_COUNT
};

typedef struct s_gas_info
{
	const char	*name;
	glm::vec3	color;
	float		opacity;		// 1: we see through it, 8: solid
	float		glow;			// 0: lit by the sun, 1: burns. It cools down with the age
	float		turbulence;		// 0: smooth ball, 1: torn
	float		life;			// seconds
	float		growth;			// how many times bigger at the end of its life
	float		rise;			// blocks per second it ends up going up
	float		drag;			// how fast it is slowed down by the air
}	t_gas_info;

extern const t_gas_info	g_gases[GAS_COUNT];

typedef struct s_puff
{
	int			type;
	glm::vec3	position;
	glm::vec3	velocity;
	float		radius;			// when it was born
	float		age;
	float		life;
	float		seed;			// 0..1, its own part of the noise
}	t_puff;

/* A ball to draw, same order as the attributes of shaders/gas/vertex_shader.glsl */
typedef struct s_gas_look
{
	glm::vec4	ball;			// center, radius
	glm::vec4	color;			// rgb, opacity
	glm::vec4	shape;			// glow, turbulence, seed, age
}	t_gas_look;

/* The sky (gas.xxx in params.conf) */
typedef struct s_gas_settings
{
	int			clouds = 24;						// GAS_MAX_CLOUDS at most
	float		cloud_height = 160;					// blocks
	glm::vec2	wind = glm::vec2(0.6f, 0.25f);		// x z, blocks per second. It moves all the gas
}	t_gas_settings;

typedef struct s_gas
{
	t_gas_settings	settings;
	int			count;
	t_puff		puffs[GAS_MAX];
	std::vector<t_poison_cloud>	poison;		// of the last snapshot
	float		time;
	uint32_t	random;
	int			explosions_seen;	// see gas_follow_ecs
	int			deaths_seen;
	int			impacts_seen;
}	t_gas;

t_gas	*gas_create(const t_gas_settings *settings);
void	gas_free(t_gas *gas);
void	gas_clear(t_gas *gas);

/* size: the width of a puff when it is born, in blocks */
t_puff	*gas_puff(t_gas *gas, int type, glm::vec3 position, float size);
void	gas_burst(t_gas *gas, int type, glm::vec3 position, float size, int count);
void	gas_source(t_gas *gas, int type, glm::vec3 position, float size, float per_second, float dt);
/* The disc and the cross of a bomb, on the ground at x z */
void	gas_explosion(t_gas *gas, glm::vec2 bomb, const t_blast *blast);

/* The flash of a gun, and a bit of smoke */
void	gas_gunshot(t_gas *gas, glm::vec3 muzzle, glm::vec3 direction);

/* The bombs of the ECS: smoke for the fuses, an explosion for each one that blew up. Dust where a bullet hits a wall */
void	gas_follow_ecs(t_gas *gas, const t_snapshot *snapshot, float dt);

void	gas_update(t_gas *gas, float dt);

/* The balls the frustum sees, the furthest first. looks: room for GAS_MAX_LOOKS. Return how many. */
int		gas_collect(const t_gas *gas, glm::vec3 camera, const t_frustum *frustum, t_gas_look *looks);

/* A cube of noise (0..255), which can be repeated without a visible edge */
std::vector<unsigned char>	gas_noise();

#endif
