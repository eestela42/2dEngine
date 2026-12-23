#include "stress.hpp"

#include <algorithm>
#include <cmath>

/*** The land ***/

/* -1 when it is outside */
static int	chunk_place(const t_land *land, int chunk_x, int chunk_y)
{
	const int x = chunk_x - land->corner.x, y = chunk_y - land->corner.y;

	if (x < 0 || y < 0 || x >= land->side || y >= land->side)
		return -1;
	return x * land->side + y;
}

static uint32_t	version(void *ctx)
{
	return ((t_land *)ctx)->version;
}

static bool	load(void *ctx, int chunk_x, int chunk_y, t_tile_rows *solid)
{
	const t_land	*land = (const t_land *)ctx;
	const int		place = chunk_place(land, chunk_x, chunk_y);

	*solid = t_tile_rows();
	if (place < 0)
		return land->open;
	*solid = land->chunks[place];
	return !land->missing[place];
}

static void	dig(void *ctx, int chunk_x, int chunk_y, const t_tile_rows *tiles)
{
	t_land		*land = (t_land *)ctx;
	const int	place = chunk_place(land, chunk_x, chunk_y);

	for (int x = 0; place >= 0 && x < TILES_SIZE; x++)
		land->chunks[place].row[x] &= ~tiles->row[x];
	land->version++;
}

void	land_make(t_land *land, glm::vec2 middle, int radius, bool open)
{
	const int half = (radius + TILES_SIZE - 1) / TILES_SIZE;

	land->corner = glm::ivec2(glm::floor(middle / (float)TILES_SIZE)) - half;
	land->side = 2 * half + 1;
	land->open = open;
	land->version = 1;
	land->chunks.assign(land->side * land->side, t_tile_rows());
	land->missing.assign(land->side * land->side, 0);
}

void	land_set(t_land *land, int x, int y, bool solid)
{
	const int		place = chunk_place(land, x >> 4, y >> 4);
	const uint16_t	bit = 1 << (y & 15);

	REQUIRE(place >= 0);
	if (solid)
		land->chunks[place].row[x & 15] |= bit;
	else
		land->chunks[place].row[x & 15] &= ~bit;
	land->version++;
}

bool	land_solid(const t_land *land, int x, int y)
{
	const int place = chunk_place(land, x >> 4, y >> 4);

	return place >= 0 && (land->chunks[place].row[x & 15] >> (y & 15) & 1);
}

bool	land_loaded(const t_land *land, int x, int y)
{
	const int place = chunk_place(land, x >> 4, y >> 4);

	return place < 0 ? land->open : !land->missing[place];
}

void	land_unload(t_land *land, int chunk_x, int chunk_y)
{
	land->missing[chunk_place(land, chunk_x, chunk_y)] = 1;
	land->version++;
}

void	land_stones(t_land *land, float percent, glm::vec2 middle, float clear)
{
	t_dice stones(42);

	for (int x = land->corner.x * TILES_SIZE; x < (land->corner.x + land->side) * TILES_SIZE; x++)
		for (int y = land->corner.y * TILES_SIZE; y < (land->corner.y + land->side) * TILES_SIZE; y++)
			if (dice(&stones, 0, 100) < percent && glm::length(glm::vec2(x, y) + 0.5f - middle) >= clear)
				land_set(land, x, y, true);
}

t_ecs	*land_ecs(t_land *land, glm::vec2 player)
{
	t_ecs *ecs = ecs_create({land, version, load, dig});

	ecs_set_player(ecs, player);
	return ecs;
}

/* where the line enters and leaves the stone, on each axis: it is inside when it is on both */
float	land_ray(const t_land *land, glm::vec2 from, glm::vec2 dir, float distance)
{
	const glm::vec2	to = from + dir * distance;
	const glm::vec2	low = glm::floor(glm::min(from, to)), high = glm::floor(glm::max(from, to));

	for (int x = (int)low.x; x <= (int)high.x; x++)
		for (int y = (int)low.y; y <= (int)high.y; y++)
		{
			float enter = 0, leave = INFINITY;

			if (!land_solid(land, x, y) && land_loaded(land, x, y))
				continue;
			for (int axis = 0; axis < 2; axis++)
			{
				const float side = axis ? y : x;
				const float a = (side - from[axis]) / dir[axis], b = (side + 1 - from[axis]) / dir[axis];

				if (dir[axis] == 0 && (from[axis] < side || from[axis] >= side + 1))
					leave = -1;
				if (dir[axis] == 0)
					continue;
				enter = std::max(enter, std::min(a, b));
				leave = std::min(leave, std::max(a, b));
			}
			if (enter < leave)
				distance = std::min(distance, enter);
		}
	return distance;
}

/*** The entities ***/

float	dice(t_dice *dice, float min, float max)
{
	return min + (max - min) * (float)((*dice)() % 1000003) / 1000003.0f;
}

int	spawn_standing(t_ecs *ecs, glm::vec2 pos)
{
	const int id = ecs_spawn_walker(ecs, pos);

	REQUIRE(id >= 0);
	ecs->chase[id].speed = 0;
	return id;
}

int	spawn_target(t_ecs *ecs, glm::vec2 pos, float hp)
{
	const int id = ecs_spawn(ecs, COMP_POSITION | COMP_COLLIDER | COMP_HEALTH, pos);

	REQUIRE(id >= 0);
	ecs->collider[id].radius = WALKER_RADIUS;
	ecs->health[id].hp = hp;
	return id;
}

void	run_ticks(t_ecs *ecs, int count)
{
	while (count-- > 0)
		ecs_tick(ecs);
}

int	count_misplaced(const t_ecs *ecs, const t_land *land)
{
	int count = 0;

	ECS_EACH(ecs, id, COMP_POSITION | COMP_COLLIDER)
	{
		const glm::vec2	pos = ecs->position[id];
		const float		radius = ecs->collider[id].radius - 0.01f;		// it may touch the stones
		bool			wrong = !std::isfinite(pos.x) || !std::isfinite(pos.y);

		for (int corner = 0; corner < 4 && !wrong; corner++)		// it is smaller than a block: 4 corners are enough
		{
			const int x = (int)std::floor(pos.x + (corner & 1 ? radius : -radius));
			const int y = (int)std::floor(pos.y + (corner & 2 ? radius : -radius));
			wrong = land_solid(land, x, y) || !land_loaded(land, x, y);
		}
		count += wrong;
	}
	return count;
}

/* sorted on x: who is too far on x is not looked at. Nothing to do with a grid */
t_overlaps	measure_overlaps(const t_ecs *ecs)
{
	const float				size = 2 * WALKER_RADIUS;
	std::vector<glm::vec2>	at;
	t_overlaps				found = {};

	ECS_EACH(ecs, id, COMP_POSITION | COMP_CHASE)
		at.push_back(ecs->position[id]);
	std::sort(at.begin(), at.end(), [](glm::vec2 a, glm::vec2 b) { return a.x < b.x; });
	std::vector<float> depth(at.size(), 0);
	for (size_t i = 0; i < at.size(); i++)
		for (size_t j = i + 1; j < at.size() && at[j].x - at[i].x < size; j++)
		{
			const float deep = size - glm::length(at[j] - at[i]);

			if (deep <= 0)
				continue;
			found.pairs += deep > 0.01f;
			found.deep += deep > size / 3;
			depth[i] = std::max(depth[i], deep);
			depth[j] = std::max(depth[j], deep);
		}
	for (const float deep : depth)
	{
		found.worst = std::max(found.worst, deep);
		found.mean += deep / depth.size();
	}
	return found;
}

float	mean_distance(const t_ecs *ecs, glm::vec2 from)
{
	double	total = 0;
	int		count = 0;

	ECS_EACH(ecs, id, COMP_POSITION | COMP_CHASE)
	{
		total += glm::length(ecs->position[id] - from);
		count++;
	}
	return count ? (float)(total / count) : 0;
}
