#include <classes/Game/Ragdoll.hpp>
#include <classes/Game/Skeleton.hpp>

#include <algorithm>
#include <cmath>
#include <glm/gtc/matrix_transform.hpp>

#define STEP			(1 / 60.0f)		// seconds
#define MAX_STEPS		4				// per frame: after a freeze, the bodies are late instead of the game
#define CORRECTIONS		8				// more: stiffer, and slower
#define GRAVITY			14.0f			// blocks per second, each second
#define AIR_DRAG		0.995f			// speed kept at each step
#define SLIDE			0.55f			// speed kept at each step while it touches something
#define QUIET_MOVE		0.003f			// blocks per step: less is not moving
#define QUIET_SECONDS	0.4f
#define FADE_SECONDS	1.0f
#define BLOCK_HEIGHT	1.0f
#define BODY_SIZE		1.2f			// no part is further from the hips

typedef struct s_joint
{
	glm::vec3	place;			// in a standing walker, in its pixels
	float		radius;			// how thick the body is there
	float		walk;			// turns with the walk like the parts of the model: 1, -1, or 0
	float		pivot;			// height it turns around
}	t_joint;

static const t_joint	g_body[JOINT_COUNT] = {
	{{0, 30, 0},			2.6f,	0,	0},		// JOINT_HEAD
	{{-5.5f, 22, 0},		1.9f,	0,	0},		// JOINT_RIGHT_SHOULDER
	{{5.5f, 22, 0},			1.9f,	0,	0},
	{{-1.85f, 12, 0},		2.0f,	0,	0},		// JOINT_RIGHT_HIP
	{{1.85f, 12, 0},		2.0f,	0,	0},
	{{-5.5f, 15, 0},		1.1f,	-1,	22},	// JOINT_RIGHT_ELBOW
	{{5.5f, 15, 0},			1.1f,	1,	22},
	{{-5.5f, 7.5f, 0},		1.0f,	-1,	22},	// JOINT_RIGHT_HAND
	{{5.5f, 7.5f, 0},		1.0f,	1,	22},
	{{-1.85f, 5.8f, 0},		1.4f,	1,	12},	// JOINT_RIGHT_KNEE
	{{1.85f, 5.8f, 0},		1.4f,	-1,	12},
	{{-1.85f, 0.9f, 0},		0.9f,	1,	12},	// JOINT_RIGHT_FOOT
	{{1.85f, 0.9f, 0},		0.9f,	-1,	12},
};

typedef struct s_link
{
	int		a;
	int		b;
	float	shortest;			// compared to a standing walker
	float	longest;
}	t_link;

static const t_link	g_links[] = {
	/* the chest: nothing moves */
	{JOINT_RIGHT_SHOULDER,	JOINT_LEFT_SHOULDER,	1, 1},
	{JOINT_RIGHT_HIP,		JOINT_LEFT_HIP,			1, 1},
	{JOINT_RIGHT_SHOULDER,	JOINT_RIGHT_HIP,		1, 1},
	{JOINT_LEFT_SHOULDER,	JOINT_LEFT_HIP,			1, 1},
	{JOINT_RIGHT_SHOULDER,	JOINT_LEFT_HIP,			1, 1},
	{JOINT_LEFT_SHOULDER,	JOINT_RIGHT_HIP,		1, 1},
	/* the head, on a neck that bends a bit */
	{JOINT_HEAD,			JOINT_RIGHT_SHOULDER,	0.9f, 1.1f},
	{JOINT_HEAD,			JOINT_LEFT_SHOULDER,	0.9f, 1.1f},
	{JOINT_HEAD,			JOINT_RIGHT_HIP,		0.85f, 1.05f},
	{JOINT_HEAD,			JOINT_LEFT_HIP,			0.85f, 1.05f},
	/* the bones of the arms and of the legs */
	{JOINT_RIGHT_SHOULDER,	JOINT_RIGHT_ELBOW,		1, 1},
	{JOINT_LEFT_SHOULDER,	JOINT_LEFT_ELBOW,		1, 1},
	{JOINT_RIGHT_ELBOW,		JOINT_RIGHT_HAND,		1, 1},
	{JOINT_LEFT_ELBOW,		JOINT_LEFT_HAND,		1, 1},
	{JOINT_RIGHT_HIP,		JOINT_RIGHT_KNEE,		1, 1},
	{JOINT_LEFT_HIP,		JOINT_LEFT_KNEE,		1, 1},
	{JOINT_RIGHT_KNEE,		JOINT_RIGHT_FOOT,		1, 1},
	{JOINT_LEFT_KNEE,		JOINT_LEFT_FOOT,		1, 1},
	/* not folded more than a real one, and the legs are not one inside of the other */
	{JOINT_RIGHT_SHOULDER,	JOINT_RIGHT_HAND,		0.4f, 1},
	{JOINT_LEFT_SHOULDER,	JOINT_LEFT_HAND,		0.4f, 1},
	{JOINT_RIGHT_HIP,		JOINT_RIGHT_FOOT,		0.5f, 1},
	{JOINT_LEFT_HIP,		JOINT_LEFT_FOOT,		0.5f, 1},
	{JOINT_RIGHT_SHOULDER,	JOINT_RIGHT_KNEE,		0.5f, 1.1f},
	{JOINT_LEFT_SHOULDER,	JOINT_LEFT_KNEE,		0.5f, 1.1f},
	{JOINT_RIGHT_KNEE,		JOINT_LEFT_KNEE,		0.8f, 3},
	{JOINT_RIGHT_FOOT,		JOINT_LEFT_FOOT,		0.7f, 6},
};

/* The knees only bend to the front, the elbows to the back */
typedef struct s_hinge
{
	int		start;
	int		middle;
	int		end;
	float	front;
}	t_hinge;

static const t_hinge	g_hinges[] = {
	{JOINT_RIGHT_HIP,		JOINT_RIGHT_KNEE,	JOINT_RIGHT_FOOT,	1},
	{JOINT_LEFT_HIP,		JOINT_LEFT_KNEE,	JOINT_LEFT_FOOT,	1},
	{JOINT_RIGHT_SHOULDER,	JOINT_RIGHT_ELBOW,	JOINT_RIGHT_HAND,	-1},
	{JOINT_LEFT_SHOULDER,	JOINT_LEFT_ELBOW,	JOINT_LEFT_HAND,	-1},
};

/* ---------------------------------------------------------------- life */

t_ragdolls	*ragdolls_create(t_terrain terrain, const t_ragdoll_settings *settings)
{
	t_ragdolls *ragdolls = new t_ragdolls();

	tiles_init(&ragdolls->tiles, terrain);
	ragdolls->settings = *settings;
	ragdolls->random = 2463534242u;
	return ragdolls;
}

void	ragdolls_free(t_ragdolls *ragdolls)
{
	delete ragdolls;
}

static float	random_float(t_ragdolls *ragdolls, float min, float max)
{
	ragdolls->random ^= ragdolls->random << 13;
	ragdolls->random ^= ragdolls->random >> 17;
	ragdolls->random ^= ragdolls->random << 5;
	return min + (max - min) * (ragdolls->random % 65536) / 65536.0f;
}

/* A free place, or the one of the oldest */
static t_ragdoll	*new_ragdoll(t_ragdolls *ragdolls)
{
	const int max = std::min(ragdolls->settings.max, RAGDOLL_MAX);

	if (max <= 0)
		return nullptr;
	if (ragdolls->count < max)
		return &ragdolls->list[ragdolls->count++];
	return std::max_element(ragdolls->list, ragdolls->list + ragdolls->count,
		[](const t_ragdoll &a, const t_ragdoll &b) { return a.age < b.age; });
}

#define ARM_JOINT	17			// pixels: only the arms turn around something higher

/* Where the joint of a living walker is, from its feet: the same as shaders/entity/animation.glsl */
static glm::vec3	living_joint(const t_joint *joint, const t_death *death)
{
	const float		walk = joint->walk * std::sin(death->phase) * death->swing * WALKER_SWING_ANGLE;
	const float		angle = joint->pivot > ARM_JOINT ? glm::mix(walk, -WALKER_RAISE_ANGLE, death->raise) : walk;
	const glm::vec3	pivot(0, joint->pivot, 0);
	const glm::mat4	turn = glm::rotate(glm::mat4(1), death->yaw, glm::vec3(0, 1, 0));
	const glm::mat4	limb = glm::rotate(glm::mat4(1), angle, glm::vec3(1, 0, 0));

	return glm::vec3(turn * (limb * glm::vec4(joint->place - pivot, 0) + glm::vec4(pivot, 0)))
		* WALKER_PIXEL * death->scale;
}

/* What makes a death different from the others. All of it is 0 with ragdolls.random = 0 */
typedef struct s_chance
{
	float		force;				// added to 1
	float		turn;				// of the direction, radians
	float		up;					// blocks per second
	float		hit;				// higher: falls on its back. lower: the legs go first
	glm::vec3	spin;				// radians per second
	glm::vec3	limbs[4];			// blocks per second, at the end of each arm and leg
}	t_chance;

static glm::vec3	random_vec3(t_ragdolls *ragdolls, float max)
{
	const float x = random_float(ragdolls, -max, max);
	const float y = random_float(ragdolls, -max, max);
	const float z = random_float(ragdolls, -max, max);

	return glm::vec3(x, y, z);
}

static t_chance	random_chance(t_ragdolls *ragdolls)
{
	const float	much = ragdolls->settings.random;
	t_chance	chance;

	chance.force = std::max(-0.8f, random_float(ragdolls, -0.4f, 0.4f) * much);
	chance.turn = random_float(ragdolls, -0.4f, 0.4f) * much;
	chance.up = random_float(ragdolls, 0, 1.5f) * much;
	chance.hit = random_float(ragdolls, -0.45f, 0.35f) * much;
	chance.spin = random_vec3(ragdolls, 3) * much;
	for (glm::vec3 &limb : chance.limbs)
		limb = random_vec3(ragdolls, 3) * much;
	return chance;
}

/* The speed the limbs add to a joint: half at the elbows and the knees, all at the hands and the feet */
static glm::vec3	limb_speed(const t_chance *chance, int joint)
{
	if (joint < JOINT_RIGHT_ELBOW)
		return glm::vec3(0);
	/* elbows, hands, knees, feet: each one right then left */
	const int	pair = (joint - JOINT_RIGHT_ELBOW) / 2, side = (joint - JOINT_RIGHT_ELBOW) % 2;

	return chance->limbs[pair / 2 * 2 + side] * (pair % 2 ? 1.0f : 0.5f);
}

/* It starts in the pose the walker had. What was hit goes faster than the rest, so the body turns */
void	ragdoll_add(t_ragdolls *ragdolls, const t_death *death)
{
	const t_chance	chance = random_chance(ragdolls);
	t_ragdoll		*body = new_ragdoll(ragdolls);

	if (!body)
		return;
	*body = t_ragdoll();
	body->scale = death->scale;
	body->clothes = death->clothes;
	const glm::vec3	thrown = glm::vec3(glm::rotate(glm::mat4(1), chance.turn, glm::vec3(0, 1, 0))
		* glm::vec4(death->velocity * (1 + chance.force), 0)) + glm::vec3(0, chance.up, 0);
	for (int i = 0; i < JOINT_COUNT; i++)
	{
		const glm::vec3	place = living_joint(&g_body[i], death);
		const float		away = (place.y - death->hit - chance.hit) / 0.45f;
		const float		part = death->hit > 0 ? 0.3f + 0.9f * std::exp(-away * away) : 1;
		const glm::vec3	speed = thrown * part + limb_speed(&chance, i)
			+ glm::cross(chance.spin, place - glm::vec3(0, 0.7f, 0));

		body->now[i] = glm::vec3(death->pos.x, 0, death->pos.y) + place;
		body->before[i] = body->now[i] - speed * STEP;
	}
}

void	ragdolls_blast(t_ragdolls *ragdolls, const t_explosion *explosion)
{
	for (int i = 0; i < ragdolls->count; i++)
	{
		t_ragdoll *body = &ragdolls->list[i];

		for (int j = 0; j < JOINT_COUNT; j++)
		{
			glm::vec2	way;
			const float	power = blast_power(&explosion->blast, explosion->pos, glm::vec2(body->now[j].x, body->now[j].z), &way);

			if (power <= 0)
				continue;
			const glm::vec3 speed = glm::vec3(way.x, 0.7f, way.y) * explosion->push * (0.2f + 0.5f * power)
				* random_float(ragdolls, 0.7f, 1.3f);
			body->before[j] -= speed * STEP;
			body->asleep = false;
			body->quiet = 0;
		}
	}
}

/*
The explosions first: the ones it just killed already have its speed.
*/
void	ragdolls_follow_ecs(t_ragdolls *ragdolls, const t_snapshot *snapshot)
{
	ECS_EACH_NEW(snapshot, explosion, ECS_MAX_EXPLOSIONS, ragdolls->explosions_seen, i)
		ragdolls_blast(ragdolls, &snapshot->explosions[i]);
	ragdolls->explosions_seen = snapshot->explosion_count;

	ECS_EACH_NEW(snapshot, death, ECS_MAX_DEATHS, ragdolls->deaths_seen, i)
		if (!snapshot->deaths[i].has_body)
			ragdoll_add(ragdolls, &snapshot->deaths[i]);
	ragdolls->deaths_seen = snapshot->death_count;
}

/* ---------------------------------------------------------------- moving */

/* Where the chest looks */
static glm::vec3	chest_front(const glm::vec3 *joints)
{
	const glm::vec3	left = joints[JOINT_LEFT_SHOULDER] - joints[JOINT_RIGHT_SHOULDER];
	const glm::vec3	up = joints[JOINT_RIGHT_SHOULDER] + joints[JOINT_LEFT_SHOULDER]
		- joints[JOINT_RIGHT_HIP] - joints[JOINT_LEFT_HIP];
	const glm::vec3	front = glm::cross(left, up);
	const float		length = glm::length(front);

	return length > 1e-6f ? front / length : glm::vec3(0, 1, 0);
}

static void	correct_link(t_ragdoll *body, const t_link *link)
{
	const float		size = glm::distance(g_body[link->a].place, g_body[link->b].place) * WALKER_PIXEL * body->scale;
	const glm::vec3	way = body->now[link->b] - body->now[link->a];
	const float		distance = std::max(glm::length(way), 1e-5f);
	const float		wanted = glm::clamp(distance, size * link->shortest, size * link->longest);
	const glm::vec3	half = way / distance * (distance - wanted) * 0.5f;

	body->now[link->a] += half;
	body->now[link->b] -= half;
}

static void	correct_hinge(t_ragdoll *body, const t_hinge *hinge, glm::vec3 front)
{
	const glm::vec3	straight = (body->now[hinge->start] + body->now[hinge->end]) * 0.5f;
	const float		bend = glm::dot(body->now[hinge->middle] - straight, front) * hinge->front;

	if (bend < 0)
		body->now[hinge->middle] -= front * hinge->front * bend * 0.5f;
}

static bool	is_solid(t_tiles *tiles, float x, float z)
{
	return tiles_under_box(tiles, glm::vec2(x, z), 0) & TILE_SOLID;
}

/* Inside of a block: it goes out by the closest free side, or by the top if it came from there */
static void	leave_block(t_tiles *tiles, glm::vec3 *now, glm::vec3 before, float radius)
{
	const float	x = std::floor(now->x), z = std::floor(now->z);
	const float	top = BLOCK_HEIGHT + radius;
	const float	ways[4] = {now->x - x, x + 1 - now->x, now->z - z, z + 1 - now->z};
	const bool	free[4] = {!is_solid(tiles, x - 0.5f, z + 0.5f), !is_solid(tiles, x + 1.5f, z + 0.5f),
		!is_solid(tiles, x + 0.5f, z - 0.5f), !is_solid(tiles, x + 0.5f, z + 1.5f)};
	int			side = -1;

	for (int i = 0; i < 4; i++)
		if (free[i] && (side < 0 || ways[i] < ways[side]))
			side = i;
	if (side < 0 || before.y >= BLOCK_HEIGHT || BLOCK_HEIGHT - now->y < ways[side])
		now->y = top;
	else if (side == 0)
		now->x = x - radius;
	else if (side == 1)
		now->x = x + 1 + radius;
	else if (side == 2)
		now->z = z - radius;
	else
		now->z = z + 1 + radius;
}

/* true when it touches the ground or a block */
static bool	correct_ground(t_tiles *tiles, glm::vec3 *now, glm::vec3 before, float radius)
{
	bool touches = false;

	if (now->y < BLOCK_HEIGHT + radius)
	{
		const float	r = radius;
		const bool	beside = now->y < BLOCK_HEIGHT;

		if (is_solid(tiles, now->x, now->z))
		{
			leave_block(tiles, now, before, radius);
			touches = true;
		}
		else if (beside)
		{
			/* close to a block: it stays at one radius of it */
			if (is_solid(tiles, now->x - r, now->z))
				now->x = std::floor(now->x) + r, touches = true;
			else if (is_solid(tiles, now->x + r, now->z))
				now->x = std::floor(now->x) + 1 - r, touches = true;
			if (is_solid(tiles, now->x, now->z - r))
				now->z = std::floor(now->z) + r, touches = true;
			else if (is_solid(tiles, now->x, now->z + r))
				now->z = std::floor(now->z) + 1 - r, touches = true;
		}
	}
	if (now->y < radius)
	{
		now->y = radius;
		touches = true;
	}
	return touches;
}

static void	step(t_tiles *tiles, t_ragdoll *body)
{
	bool		touches[JOINT_COUNT] = {};
	glm::vec3	start[JOINT_COUNT];
	float		moved = 0;

	for (int i = 0; i < JOINT_COUNT; i++)
	{
		start[i] = body->now[i];
		body->now[i] += (body->now[i] - body->before[i]) * AIR_DRAG - glm::vec3(0, GRAVITY * STEP * STEP, 0);
	}
	for (int pass = 0; pass < CORRECTIONS; pass++)
	{
		const glm::vec3 front = chest_front(body->now);

		for (const t_link &link : g_links)
			correct_link(body, &link);
		for (const t_hinge &hinge : g_hinges)
			correct_hinge(body, &hinge, front);
		for (int i = 0; i < JOINT_COUNT; i++)
			touches[i] |= correct_ground(tiles, &body->now[i], start[i], g_body[i].radius * WALKER_PIXEL * body->scale);
	}
	for (int i = 0; i < JOINT_COUNT; i++)
	{
		moved = std::max(moved, glm::distance(body->now[i], start[i]));
		/* what touches slides less and less, and does not bounce */
		body->before[i] = touches[i] ? body->now[i] - (body->now[i] - start[i]) * SLIDE : start[i];
	}
	body->quiet = moved < QUIET_MOVE ? body->quiet + STEP : 0;
	body->asleep = body->quiet > QUIET_SECONDS;
	if (body->asleep)
		std::copy(body->now, body->now + JOINT_COUNT, body->before);
}

/* The blocks changed: the bodies that lie on them may have to fall */
static void	wake_bodies_on_blocks(t_ragdolls *ragdolls)
{
	for (int i = 0; i < ragdolls->count; i++)
	{
		t_ragdoll *body = &ragdolls->list[i];

		if (!body->asleep || std::none_of(body->now, body->now + JOINT_COUNT,
			[](const glm::vec3 &joint) { return joint.y > BLOCK_HEIGHT; }))
			continue;
		body->asleep = false;
		body->quiet = 0;
	}
}

void	ragdolls_update(t_ragdolls *ragdolls, float dt)
{
	const uint32_t	stamp = ragdolls->tiles.stamp;
	int				steps;

	ragdolls->late += dt;
	steps = (int)(ragdolls->late / STEP);
	ragdolls->late -= steps * STEP;
	steps = std::min(steps, MAX_STEPS);
	tiles_refresh(&ragdolls->tiles);
	if (ragdolls->tiles.stamp != stamp)
		wake_bodies_on_blocks(ragdolls);
	for (int i = 0; i < ragdolls->count; i++)
	{
		t_ragdoll *body = &ragdolls->list[i];

		body->age += dt;
		if (body->age >= ragdolls->settings.seconds + FADE_SECONDS)
		{
			*body = ragdolls->list[--ragdolls->count];
			i--;
			continue;
		}
		for (int s = 0; s < steps && !body->asleep; s++)
			step(&ragdolls->tiles, body);
	}
}

/* ---------------------------------------------------------------- looking at it */

/* A bone of the model, from the joint it starts at to the next one */
static glm::mat4	bone_matrix(const t_ragdoll *body, glm::vec3 rest, glm::vec3 start, glm::vec3 end, glm::vec3 front)
{
	return bone_between(glm::vec3(0), start, end, front) * glm::scale(glm::mat4(1), glm::vec3(body->scale))
		* glm::translate(glm::mat4(1), -rest * WALKER_PIXEL);
}

/* blend: between the last two steps, or it would not be smooth at more than 60 fps */
static void	pose_ragdoll(const t_ragdoll *body, float blend, t_ragdoll_look *look)
{
	const struct { int bone, start, end; } limbs[] = {
		{WALKER_RIGHT_ARM,		JOINT_RIGHT_SHOULDER,	JOINT_RIGHT_ELBOW},
		{WALKER_RIGHT_FOREARM,	JOINT_RIGHT_ELBOW,		JOINT_RIGHT_HAND},
		{WALKER_LEFT_ARM,		JOINT_LEFT_SHOULDER,	JOINT_LEFT_ELBOW},
		{WALKER_LEFT_FOREARM,	JOINT_LEFT_ELBOW,		JOINT_LEFT_HAND},
		{WALKER_RIGHT_LEG,		JOINT_RIGHT_HIP,		JOINT_RIGHT_KNEE},
		{WALKER_RIGHT_SHIN,		JOINT_RIGHT_KNEE,		JOINT_RIGHT_FOOT},
		{WALKER_LEFT_LEG,		JOINT_LEFT_HIP,			JOINT_LEFT_KNEE},
		{WALKER_LEFT_SHIN,		JOINT_LEFT_KNEE,		JOINT_LEFT_FOOT},
	};
	glm::vec3	joints[JOINT_COUNT];

	for (int i = 0; i < JOINT_COUNT; i++)
		joints[i] = glm::mix(body->before[i], body->now[i], blend);
	const glm::vec3	front = chest_front(joints);
	const glm::vec3	neck = (joints[JOINT_RIGHT_SHOULDER] + joints[JOINT_LEFT_SHOULDER]) * 0.5f;
	const glm::vec3	hips = (joints[JOINT_RIGHT_HIP] + joints[JOINT_LEFT_HIP]) * 0.5f;

	look->bones[WALKER_CHEST] = bone_matrix(body, glm::vec3(0, 22, 0), neck, hips, front);
	look->bones[WALKER_HEAD] = bone_matrix(body, g_body[JOINT_HEAD].place, joints[JOINT_HEAD], neck, front);
	for (const auto &limb : limbs)
		look->bones[limb.bone] = bone_matrix(body, g_body[limb.start].place, joints[limb.start], joints[limb.end], front);
}

int	ragdolls_collect(const t_ragdolls *ragdolls, const t_frustum *frustum, t_ragdoll_look *looks)
{
	const float	blend = ragdolls->late / STEP;
	int			count = 0;

	for (int i = 0; i < ragdolls->count; i++)
	{
		const t_ragdoll *body = &ragdolls->list[i];

		if (!frustum_sees_sphere(frustum, body->now[JOINT_RIGHT_HIP], BODY_SIZE * body->scale))
			continue;
		pose_ragdoll(body, blend, &looks[count]);
		looks[count++].effect = glm::vec4(body->clothes, 0, 0,
			glm::clamp((body->age - ragdolls->settings.seconds) / FADE_SECONDS, 0.0f, 1.0f));
	}
	return count;
}
