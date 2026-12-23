#include <classes/Game/Gas.hpp>
#include <classes/Game/Guns.hpp>

#include <algorithm>
#include <cmath>
#include <utility>

#define FIRE_DELAY	0.018f		// seconds for the fire of a cross to go one block further

const t_gas_info	g_gases[GAS_COUNT] = {
	/* name		color					opacity	glow	turb.	life	growth	rise	drag */
	{"Smoke",	{0.42f, 0.40f, 0.39f},	3,		0,		0.85f,	3.5f,	2.6f,	1.3f,	2.2f},
	{"Fire",	{0.25f, 0.20f, 0.18f},	5,		1,		0.80f,	0.7f,	1.8f,	2.0f,	4.0f},
	{"Dust",	{0.55f, 0.45f, 0.33f},	2,		0,		0.70f,	2.5f,	2.5f,	0.1f,	2.5f},
	{"Steam",	{1.10f, 1.10f, 1.10f},	1.5f,	0,		0.70f,	2.0f,	3.0f,	2.2f,	1.5f},
	{"Toxic",	{0.35f, 0.65f, 0.12f},	2,		0,		0.75f,	7.0f,	3.0f,	0.15f,	1.5f},
	{"Cloud",	{1.35f, 1.35f, 1.38f},	2.5f,	0,		0.90f,	20.0f,	1.3f,	0.0f,	1.0f},
};

/* ---------------------------------------------------------------- random */

static float	random_float(t_gas *gas, float min, float max)
{
	gas->random ^= gas->random << 13;
	gas->random ^= gas->random >> 17;
	gas->random ^= gas->random << 5;
	return min + (max - min) * (gas->random >> 8) / (float)(1 << 24);
}

static glm::vec3	random_direction(t_gas *gas)
{
	const float	y = random_float(gas, -1, 1);
	const float	angle = random_float(gas, 0, 2 * (float)M_PI);
	const float	side = std::sqrt(1 - y * y);

	return glm::vec3(side * std::cos(angle), y, side * std::sin(angle));
}

/* always the same number, 0..1, for the same input */
static float	hash(uint32_t n)
{
	n = (n ^ 61) ^ (n >> 16);
	n *= 9;
	n ^= n >> 4;
	n *= 0x27d4eb2d;
	n ^= n >> 15;
	return (n >> 8) / (float)(1 << 24);
}

/* ---------------------------------------------------------------- life */

t_gas	*gas_create(const t_gas_settings *settings)
{
	t_gas *gas = new t_gas();

	gas->settings = *settings;
	gas->random = 2463534242u;
	return gas;
}

void	gas_free(t_gas *gas)
{
	delete gas;
}

void	gas_clear(t_gas *gas)
{
	gas->count = 0;
}

void	gas_update(t_gas *gas, float dt)
{
	gas->time += dt;
	for (int i = 0; i < gas->count; i++)
	{
		t_puff				*puff = &gas->puffs[i];
		const t_gas_info	*info = &g_gases[puff->type];

		puff->age += dt;
		if (puff->age < 0)
			continue;
		if (puff->age >= puff->life)
		{
			gas->puffs[i--] = gas->puffs[--gas->count];
			continue;
		}
		/* the air brings it to the speed of the wind, exact for any dt */
		const glm::vec3 target = glm::vec3(gas->settings.wind.x, info->rise, gas->settings.wind.y);
		puff->velocity = target + (puff->velocity - target) * std::exp(-info->drag * dt);
		puff->position += puff->velocity * dt;
	}
}

/* ---------------------------------------------------------------- making gas */

t_puff	*gas_puff(t_gas *gas, int type, glm::vec3 position, float size)
{
	const int	id = gas->count < GAS_MAX ? gas->count++ : (int)random_float(gas, 0, GAS_MAX - 1);
	t_puff		*puff = &gas->puffs[id];

	puff->type = type;
	puff->position = position;
	puff->velocity = random_direction(gas) * 0.3f * size;
	puff->radius = size * 0.5f * random_float(gas, 0.8f, 1.2f);
	puff->age = 0;
	puff->life = g_gases[type].life * random_float(gas, 0.7f, 1.3f);
	puff->seed = random_float(gas, 0, 1);
	return puff;
}

void	gas_burst(t_gas *gas, int type, glm::vec3 position, float size, int count)
{
	for (int i = 0; i < count; i++)
	{
		const glm::vec3	direction = random_direction(gas);
		t_puff			*puff = gas_puff(gas, type, position + direction * size * 0.3f, size);

		puff->velocity = direction * size * random_float(gas, 1, 4);
		puff->velocity.y = std::abs(puff->velocity.y);
	}
}

void	gas_source(t_gas *gas, int type, glm::vec3 position, float size, float per_second, float dt)
{
	/* 0.3 puff to make: one puff, 3 times out of 10 */
	const int count = (int)(per_second * dt + random_float(gas, 0, 1));

	for (int i = 0; i < count; i++)
		gas_puff(gas, type, position + random_direction(gas) * size * 0.2f, size);
}

static void	explosion_disc(t_gas *gas, glm::vec3 position, float radius)
{
	const glm::vec3	center = position + glm::vec3(0, radius * 0.25f, 0);

	gas_burst(gas, GAS_FIRE, center, radius * 0.9f, 16);
	gas_burst(gas, GAS_SMOKE, center, radius * 0.8f, 18);
	/* the dust runs along the ground */
	for (int i = 0; i < 16; i++)
	{
		const float		angle = 2 * (float)M_PI * (i + random_float(gas, 0, 1)) / 16;
		const glm::vec3	direction(std::cos(angle), 0.05f, std::sin(angle));
		t_puff			*puff = gas_puff(gas, GAS_DUST, position + direction * radius * 0.4f, radius * 0.5f);
		puff->velocity = direction * radius * random_float(gas, 2, 3.5f);
	}
}

/* The fire runs from the bomb to the end of each arm */
static void	explosion_cross(t_gas *gas, glm::vec2 middle, const t_blast *blast)
{
	const glm::vec2	ways[4] = {{1, 0}, {-1, 0}, {0, 1}, {0, -1}};
	const float		half = blast_half_width(blast);

	for (const glm::vec2 &way : ways)
		for (int block = 1; block <= (int)blast->length; block++)
			for (int type : {GAS_FIRE, GAS_FIRE, GAS_SMOKE})
			{
				const glm::vec2	side = glm::vec2(way.y, way.x) * random_float(gas, -0.6f, 0.6f) * half;
				const glm::vec2	at = middle + way * (float)block + side;
				t_puff			*puff = gas_puff(gas, type, glm::vec3(at.x, 0.4f, at.y), 0.6f + half);

				puff->velocity += glm::vec3(way.x, random_float(gas, 0.2f, 1), way.y) * 2.0f;
				puff->age = -FIRE_DELAY * block;		// not born yet: it is not drawn
			}
}

void	gas_explosion(t_gas *gas, glm::vec2 bomb, const t_blast *blast)
{
	explosion_disc(gas, glm::vec3(bomb.x, 0, bomb.y), blast->radius);
	explosion_cross(gas, blast_middle(bomb), blast);
}

void	gas_gunshot(t_gas *gas, glm::vec3 muzzle, glm::vec3 direction)
{
	t_puff *flash = gas_puff(gas, GAS_FIRE, muzzle, 0.35f);
	t_puff *smoke = gas_puff(gas, GAS_SMOKE, muzzle, 0.2f);

	flash->velocity = direction * 3.0f;
	flash->life = 0.1f;
	smoke->velocity = direction * 2.0f;
	smoke->life = 0.5f;
}

/* A chain can kill hundreds of them at once: only some of them make gas, or there would be no room for the rest */
static void	burst_walkers(t_gas *gas, const t_snapshot *snapshot)
{
	int left = 40;

	ECS_EACH_NEW(snapshot, death, ECS_MAX_DEATHS, gas->deaths_seen, i)
	{
		if (!snapshot->deaths[i].burst || left-- <= 0)
			continue;
		const glm::vec3 center(snapshot->deaths[i].pos.x, 0.7f, snapshot->deaths[i].pos.y);
		gas_burst(gas, GAS_FIRE, center, BURST_RADIUS * 0.6f, 3);
		gas_burst(gas, GAS_SMOKE, center, BURST_RADIUS * 0.5f, 1);
	}
	gas->deaths_seen = snapshot->death_count;
}

void	gas_follow_ecs(t_gas *gas, const t_snapshot *snapshot, float dt)
{
	for (int i = 0; i < snapshot->count; i++)
		if (snapshot->model[i] == MODEL_BOMB)
		{
			const glm::vec2 pos = snapshot->curr[i].pos;
			gas_source(gas, GAS_SMOKE, glm::vec3(pos.x, 0.65f, pos.y), 0.18f, 30, dt);
		}

	ECS_EACH_NEW(snapshot, explosion, ECS_MAX_EXPLOSIONS, gas->explosions_seen, i)
		gas_explosion(gas, snapshot->explosions[i].pos, &snapshot->explosions[i].blast);
	gas->explosions_seen = snapshot->explosion_count;

	gas->poison = snapshot->poison;
	if (gas->poison.size() > GAS_MAX_POISON)
	{
		std::nth_element(gas->poison.begin(), gas->poison.begin() + GAS_MAX_POISON, gas->poison.end(),
			[](const t_poison_cloud &a, const t_poison_cloud &b) { return a.amount > b.amount; });
		gas->poison.resize(GAS_MAX_POISON);
	}

	burst_walkers(gas, snapshot);
	ECS_EACH_NEW(snapshot, impact, ECS_MAX_IMPACTS, gas->impacts_seen, i)
	{
		const t_impact *impact = &snapshot->impacts[i];
		if (!impact->wall)
			continue;				// the walker turns red
		for (int puff = 0; puff < 3; puff++)
			gas_puff(gas, GAS_DUST, glm::vec3(impact->pos.x, GUN_HEIGHT, impact->pos.y), 0.3f)->life = 0.5f;
	}
	gas->impacts_seen = snapshot->impact_count;
}

/* ---------------------------------------------------------------- looking at it */

static t_gas_look	puff_look(const t_puff *puff)
{
	const t_gas_info	*info = &g_gases[puff->type];
	const float			age = puff->age / puff->life;
	const float			appear = std::min(1.0f, age * 12);
	t_gas_look			look;

	look.ball = glm::vec4(puff->position, puff->radius * glm::mix(1.0f, info->growth, std::sqrt(std::max(0.0f, age))));
	look.color = glm::vec4(info->color, info->opacity * appear * (1 - age));
	look.shape = glm::vec4(info->glow * (1 - age), info->turbulence, puff->seed, puff->age);
	return look;
}

/*
The clouds are not puffs: their place only depends on the time.
They go around in a square centered on the camera, invisible when they jump from one side to the other.
*/
static t_gas_look	cloud_look(const t_gas *gas, glm::vec3 camera, int cloud, int part)
{
	const t_gas_info	*info = &g_gases[GAS_CLOUD];
	const uint32_t		id = cloud * 1000 + part * 10 + 7;
	const glm::vec2		drift = gas->settings.wind * 4.0f * gas->time;
	const glm::vec2		start = glm::vec2(hash(cloud * 2 + 100001), hash(cloud * 2 + 100002)) * GAS_CLOUD_AREA;
	const glm::vec2		eye(camera.x, camera.z);
	const glm::vec2		from_eye = glm::mod(start + drift - eye, GAS_CLOUD_AREA) - GAS_CLOUD_AREA / 2;
	const float			edge = std::max(std::abs(from_eye.x), std::abs(from_eye.y)) / (GAS_CLOUD_AREA / 2);
	/* long and flat, the biggest balls in the middle */
	const float			along = hash(id) * 2 - 1;
	const float			radius = glm::mix(38.0f, 20.0f, std::abs(along)) * (0.8f + 0.4f * hash(id + 1));
	const glm::vec3		offset(along * 50, hash(id + 2) * 8 + radius * 0.35f, (hash(id + 3) * 2 - 1) * 24);
	t_gas_look			look;

	look.ball = glm::vec4(glm::vec3(eye.x + from_eye.x, gas->settings.cloud_height, eye.y + from_eye.y) + offset, radius);
	look.color = glm::vec4(info->color, info->opacity * glm::clamp((0.95f - edge) * 6, 0.0f, 1.0f));
	look.shape = glm::vec4(0, info->turbulence, hash(id + 4), gas->time * 0.15f);
	return look;
}

/* On the ground, where the poison of the ECS is: who is in this gas is hurt */
static t_gas_look	poison_look(const t_gas *gas, const t_poison_cloud *cloud)
{
	const t_gas_info	*info = &g_gases[GAS_TOXIC];
	const glm::ivec2	block = glm::ivec2(glm::floor(cloud->pos / (float)POISON_CLOUD));
	const float			seed = hash(block.x * 7919 + block.y);
	t_gas_look			look;

	look.ball = glm::vec4(cloud->pos.x, 0.6f + 0.4f * seed, cloud->pos.y, POISON_CLOUD * (0.9f + 0.3f * seed));
	look.color = glm::vec4(info->color, info->opacity * 0.6f * std::min(1.0f, cloud->amount));
	look.shape = glm::vec4(0, info->turbulence, seed, gas->time);
	return look;
}

int	gas_collect(const t_gas *gas, glm::vec3 camera, const t_frustum *frustum, t_gas_look *looks)
{
	static t_gas_look				seen[GAS_MAX_LOOKS];
	static std::pair<float, int>	order[GAS_MAX_LOOKS];		// distance, index in seen
	const int						clouds = std::min(gas->settings.clouds, GAS_MAX_CLOUDS);
	int								count = 0;
	const auto						add = [&](const t_gas_look &look)
	{
		const glm::vec3 center(look.ball);

		if (look.color.a <= 0.001f || !frustum_sees_sphere(frustum, center, look.ball.w))
			return;
		order[count] = {-glm::length(center - camera), count};
		seen[count++] = look;
	};

	for (int i = 0; i < gas->count; i++)
		add(puff_look(&gas->puffs[i]));
	for (const t_poison_cloud &cloud : gas->poison)
		add(poison_look(gas, &cloud));
	for (int cloud = 0; cloud < clouds; cloud++)
		for (int part = 0; part < GAS_CLOUD_PUFFS; part++)
			add(cloud_look(gas, camera, cloud, part));

	/* what is behind must be drawn before what is in front */
	std::sort(order, order + count);
	for (int i = 0; i < count; i++)
		looks[i] = seen[order[i].second];
	return count;
}

/* ---------------------------------------------------------------- noise */

/* random values on a grid of period^3 points, smoothly mixed between them */
static float	value_noise(glm::vec3 at, int period)
{
	const glm::ivec3	cell(at);
	const glm::vec3		part = at - glm::vec3(cell);
	const glm::vec3		mix = part * part * (3.0f - 2.0f * part);
	float				sum = 0;

	for (int i = 0; i < 8; i++)
	{
		const glm::ivec3	side(i & 1, i >> 1 & 1, i >> 2 & 1);
		const glm::ivec3	corner = (cell + side) % period;
		const glm::vec3		weight = glm::mix(1.0f - mix, mix, glm::vec3(side));
		sum += hash((corner.z * period + corner.y) * period + corner.x + period * 65536)
			* weight.x * weight.y * weight.z;
	}
	return sum;
}

std::vector<unsigned char>	gas_noise()
{
	const int					size = GAS_NOISE_SIZE;
	std::vector<unsigned char>	noise(size * size * size);

	for (int z = 0; z < size; z++)
		for (int y = 0; y < size; y++)
			for (int x = 0; x < size; x++)
			{
				const glm::vec3	at = glm::vec3(x, y, z) / (float)size;
				const float		value = value_noise(at * 4.0f, 4) * 0.55f + value_noise(at * 8.0f, 8) * 0.3f
					+ value_noise(at * 16.0f, 16) * 0.15f;
				/* more contrast: the average of random numbers is never far from 0.5 */
				noise[(z * size + y) * size + x] = (unsigned char)(255 * glm::smoothstep(0.2f, 0.8f, value));
			}
	return noise;
}
