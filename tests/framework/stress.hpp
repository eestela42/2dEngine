#ifndef STRESS_HPP
#define STRESS_HPP

#include "test.hpp"

#include <classes/ECS/ECS.hpp>
#include <random>
#include <vector>

/*
What the stress_ tests share: a big land made by the test, and checks that do not use the engine:
no grid, no tiles_ray, no blast_power. They are slow and simple, so they still say the truth after
the engine is optimized.

make test-many builds them with room for more entities: STRESS_MANY is 1, and only the big tests are there.
*/
#define STRESS_MANY		(ECS_MAX_ENTITIES > 20000)

#define WALKER_RADIUS	0.35f
#define PLAYER_ROOM		(0.3f + WALKER_RADIUS)		// between the player and a walker that touches them
#define BULLET_ROOM		(0.1f + WALKER_RADIUS)
#define FAR_AWAY		glm::vec2(400.5f, 0.5f)		// a player that nobody meets

/*** The land ***/

typedef struct s_land
{
	glm::ivec2					corner;		// its first chunk
	int							side;		// chunks
	bool						open;		// around it: empty ground, or chunks that are not loaded
	uint32_t					version;
	std::vector<t_tile_rows>	chunks;
	std::vector<char>			missing;	// not loaded
}	t_land;

void		land_make(t_land *land, glm::vec2 middle, int radius, bool open);		// blocks, rounded up to chunks
void		land_set(t_land *land, int x, int y, bool solid);
bool		land_solid(const t_land *land, int x, int y);
bool		land_loaded(const t_land *land, int x, int y);
void		land_unload(t_land *land, int chunk_x, int chunk_y);
/* stones at random, but not at less than clear blocks from this place */
void		land_stones(t_land *land, float percent, glm::vec2 middle, float clear);
t_ecs		*land_ecs(t_land *land, glm::vec2 player);

/* How far a ray goes before a stone, by looking at every stone around */
float		land_ray(const t_land *land, glm::vec2 from, glm::vec2 dir, float distance);

/*** The entities ***/

typedef std::mt19937	t_dice;

float		dice(t_dice *dice, float min, float max);
/* a walker that does not walk: only the others can move it */
int			spawn_standing(t_ecs *ecs, glm::vec2 pos);
/* nothing moves it, not even a bullet */
int			spawn_target(t_ecs *ecs, glm::vec2 pos, float hp);
void		run_ticks(t_ecs *ecs, int count);

/* How many entities are in a stone, in a chunk that is not loaded, or nowhere (NaN) */
int			count_misplaced(const t_ecs *ecs, const t_land *land);

typedef struct s_overlaps
{
	int		pairs;			// that touch by more than 1% of a block
	int		deep;			// by more than a third of their size
	float	worst;			// blocks
	float	mean;			// for each walker, how deep its worst neighbour is
}	t_overlaps;

t_overlaps	measure_overlaps(const t_ecs *ecs);

/* How far the walkers are from there */
float		mean_distance(const t_ecs *ecs, glm::vec2 from);

#endif
