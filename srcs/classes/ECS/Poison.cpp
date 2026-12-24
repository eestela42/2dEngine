#include <classes/ECS/Poison.hpp>
#include <classes/ECS/ECS.hpp>

#include <algorithm>
#include <cstring>

#define POISON_CHUNKS	(POISON_SIDE / TILES_SIZE)

void	poison_clear(t_poison *poison)
{
	poison->on = false;
	std::fill(std::begin(poison->cells), std::end(poison->cells), 0);
}

static void	read_walls(t_poison *poison, t_tiles *tiles)
{
	for (int cx = 0; cx < POISON_CHUNKS; cx++)
	for (int cy = 0; cy < POISON_CHUNKS; cy++)
	{
		const t_tile_rows *chunk = tiles_of_chunk(tiles, poison->corner.x / TILES_SIZE + cx, poison->corner.y / TILES_SIZE + cy);

		for (int x = 0; x < TILES_SIZE; x++)
		{
			uint16_t *open = &poison->open[(cx * TILES_SIZE + x) * POISON_SIDE + cy * TILES_SIZE];
			for (int y = 0; y < TILES_SIZE; y++)
				open[y] = chunk && !(chunk->row[x] >> y & 1) ? 0xffff : 0;
		}
	}
	for (int i = 0; i < POISON_SIDE; i++)
		for (int border : {i, (POISON_SIDE - 1) * POISON_SIDE + i, i * POISON_SIDE, i * POISON_SIDE + POISON_SIDE - 1})
			poison->open[border] = 0;
	for (int i = 0; i < POISON_SIDE * POISON_SIDE; i++)
		poison->cells[i] &= poison->open[i];
}

/* The window follows the player from chunk to chunk: what is in it stays where it is in the world */
static void	follow(t_poison *poison, t_tiles *tiles, glm::vec2 player)
{
	const glm::ivec2	corner = (glm::ivec2(glm::floor(player / (float)TILES_SIZE)) - POISON_CHUNKS / 2) * TILES_SIZE;
	const glm::ivec2	move = corner - poison->corner;

	if (move == glm::ivec2(0) && poison->stamp == tiles->stamp)
		return;
	if (move != glm::ivec2(0) && poison->on)
	{
		std::copy(std::begin(poison->cells), std::end(poison->cells), poison->next);
		for (int x = 0; x < POISON_SIDE; x++)
			for (int y = 0; y < POISON_SIDE; y++)
			{
				const glm::ivec2 from = glm::ivec2(x, y) + move;
				const bool inside = from.x >= 0 && from.y >= 0 && from.x < POISON_SIDE && from.y < POISON_SIDE;
				poison->cells[x * POISON_SIDE + y] = inside ? poison->next[from.x * POISON_SIDE + from.y] : 0;
			}
	}
	poison->corner = corner;
	poison->stamp = tiles->stamp;
	read_walls(poison, tiles);
}

void	poison_add(t_poison *poison, t_tiles *tiles, glm::vec2 player, glm::vec2 center, float radius)
{
	follow(poison, tiles, player);
	const glm::ivec2	first = glm::max(glm::ivec2(glm::floor(center - radius)) - poison->corner, 0);
	const glm::ivec2	last = glm::min(glm::ivec2(glm::floor(center + radius)) - poison->corner, POISON_SIDE - 1);

	for (int x = first.x; x <= last.x; x++)
		for (int y = first.y; y <= last.y; y++)
		{
			const int i = x * POISON_SIDE + y;
			if (!poison->open[i] || glm::distance(glm::vec2(poison->corner + glm::ivec2(x, y)) + 0.5f, center) > radius)
				continue;
			poison->cells[i] = std::min(poison->cells[i] + POISON_FULL, POISON_MOST);
			poison->on = true;
		}
}

void	poison_tick(t_poison *poison, t_tiles *tiles, glm::vec2 player, float seconds)
{
	if (!poison->on)
		return;
	follow(poison, tiles, player);
	const int	fade = (int)std::min(65535.0f, 65536 * ECS_DT / std::max(seconds, ECS_DT));
	const int	S = POISON_SIDE;
	int			any = 0;

	for (int x = 1; x < S - 1; x++)
	{
		const uint16_t	*cell = &poison->cells[x * S], *open = &poison->open[x * S];
		uint16_t		*next = &poison->next[x * S];

		/* no branch: the compiler does many blocks at once. An 8th of the difference to each side: a block never gives more than half */
		for (int y = 1; y < S - 1; y++)
		{
			const int a = cell[y];
			const int sum = a + ((((cell[y - 1] - a) / 8) & -(open[y - 1] & 1)) + (((cell[y + 1] - a) / 8) & -(open[y + 1] & 1))
				+ (((cell[y - S] - a) / 8) & -(open[y - S] & 1)) + (((cell[y + S] - a) / 8) & -(open[y + S] & 1)));
			const int left = std::max(0, sum - (sum * fade >> 16) - 1) & -(open[y] & 1);
			next[y] = (uint16_t)left;
			any |= left;
		}
	}
	/* follow uses next too: its border is not always 0 */
	for (int i = 0; i < S; i++)
		poison->next[i] = poison->next[(S - 1) * S + i] = poison->next[i * S] = poison->next[i * S + S - 1] = 0;
	std::memcpy(poison->cells, poison->next, sizeof(poison->cells));
	poison->on = any != 0;
}

void	poison_clouds(const t_poison *poison, std::vector<t_poison_cloud> *clouds)
{
	clouds->clear();
	if (!poison->on)
		return;
	for (int x = 0; x < POISON_SIDE; x += POISON_CLOUD)
		for (int y = 0; y < POISON_SIDE; y += POISON_CLOUD)
		{
			int			sum = 0;
			glm::vec2	middle(0);

			for (int i = 0; i < POISON_CLOUD * POISON_CLOUD; i++)
			{
				const glm::ivec2	cell(x + i / POISON_CLOUD, y + i % POISON_CLOUD);
				const int			amount = poison->cells[cell.x * POISON_SIDE + cell.y];
				sum += amount;
				middle += (glm::vec2(cell) + 0.5f) * (float)amount;
			}
			if (sum > POISON_FULL / 16)
				clouds->push_back({middle / (float)sum + glm::vec2(poison->corner), (float)sum / (POISON_FULL * POISON_CLOUD * POISON_CLOUD)});
		}
}
