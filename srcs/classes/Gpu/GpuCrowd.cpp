#include <classes/Gpu/GpuCrowd.hpp>
#include <classes/Gpu/Compute.hpp>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstddef>
#include <cstdio>
#include <cstring>
#include <glm/gtc/packing.hpp>

#define FAR_FIRST	(FLOW_SIDE(FLOW_MAX_RADIUS) * FLOW_SIDE(FLOW_MAX_RADIUS))		// in BUF_FLOW

#define SHADERS		"shaders/crowd/"
#define SUM_EACH	64			// numbers for one invocation of grid_sum.glsl
#define HP_UNIT		1024
#define HP_MOST		1000000000	// two of them are still an int
#define GIANT_CELL	4			// blocks, see common.glsl
#define BURST_CELLS	(BURST_SIDE * BURST_SIDE)
#define DEAD_SIZE	48			// bytes of Dead in common.glsl
#define BODIES_MORE	65536		// deaths that the CPU does not know yet
#define FOUND_SIZE	144			// bytes of Found in bullet.glsl
#define SPIT_FLOATS	6			// Spit in spit.glsl. All at 0: its place is free
#define NOBODY		(-2147483647)
#define SUM_LOWER	9			// its bindings: the ones of the cells and of the bodies
#define SUM_UPPER	10

const char	*const g_pass_names[PASS_COUNT] = {
	"spawn", "walk", "count", "sum", "scatter", "push", "leave", "bullet", "finish", "body", "spit", "events"
};

/* The bytes of the structs of common.glsl */
typedef struct s_gpu_chase
{
	float		speed;
	float		detour_time;
	glm::vec2	detour_dir;
	float		stuck_time;
	float		squeeze;
	float		radius;
	uint32_t	hit;
}	t_gpu_chase;

typedef struct s_gpu_health
{
	int			hp;
	float		hurt_time;
	uint32_t	fall;
	uint32_t	birth;
}	t_gpu_health;

typedef struct s_gpu_body
{
	glm::vec2	pos;
	float		radius;
	uint32_t	who;
}	t_gpu_body;

static double	now_us()
{
	return std::chrono::duration<double, std::micro>(std::chrono::steady_clock::now().time_since_epoch()).count();
}

/*** Life ***/

static GLuint	make_buffer(size_t size, const void *data)
{
	GLuint			buffer;
	const uint32_t	zero = 0;

	glCreateBuffers(1, &buffer);
	glNamedBufferStorage(buffer, size, data, GL_DYNAMIC_STORAGE_BIT);
	if (!data)
		glClearNamedBufferData(buffer, GL_R32UI, GL_RED_INTEGER, GL_UNSIGNED_INT, &zero);
	return buffer;
}

/* The walkers of the ECS take the first slots, in the order of their ids */
static bool	is_walker(const t_ecs *ecs, int id)
{
	return ecs_has(ecs, id, COMP_POSITION | COMP_CHASE | COMP_HEALTH);
}

/* As make_pose in common.glsl, without what lasts less than a tick */
static t_gpu_pose	pose_of(const t_ecs *ecs, int id)
{
	const t_render	*render = &ecs->render[id];
	const glm::vec2	turns = glm::vec2(ecs->rotation[id].yaw, render->phase) / (float)M_PI;

	return {ecs->position[id], glm::packSnorm2x16(turns), glm::packUnorm4x8(glm::vec4(render->swing, 0, render->scale / 4, 1.0f / 3))};
}

/* Never 0, or it would be dead */
static int	hp_units(float hp)
{
	return (int)glm::clamp(hp * HP_UNIT, 1.0f, (float)HP_MOST);
}

static void	take_walkers(t_gpu_crowd *crowd, const t_ecs *ecs)
{
	const int					room = crowd->tick.capacity;
	std::vector<glm::vec2>		positions(room), velocities(room);
	std::vector<glm::vec4>		anims(room);
	std::vector<t_gpu_chase>	chases(room);
	std::vector<t_gpu_health>	healths(room, {NOBODY, 0, 0, 0});
	std::vector<uint32_t>		free_slots(room);
	int							count = 0;

	for (int i = 0; i < room; i++)
		free_slots[i] = i;
	for (int id = 0; id < ecs->end && count < room; id++)
	{
		if (!is_walker(ecs, id))
			continue;
		positions[count] = ecs->position[id];
		velocities[count] = ecs->velocity[id].v;
		anims[count] = glm::vec4(ecs->rotation[id].yaw, ecs->rotation[id].target, ecs->render[id].phase, ecs->render[id].swing);
		chases[count] = {ecs->chase[id].speed, 0, glm::vec2(0), glm::min(ecs->chase[id].stuck_time, 0.0f), 0, ecs->collider[id].radius, 0};
		healths[count] = {hp_units(ecs->health[id].hp), 0, 0, (uint32_t)count};
		count++;
	}
	crowd->spawned = crowd->tick.count = count;
	crowd->buffers[BUF_POSITION] = make_buffer(room * sizeof(glm::vec2), positions.data());
	crowd->buffers[BUF_VELOCITY] = make_buffer(room * sizeof(glm::vec2), velocities.data());
	crowd->buffers[BUF_ANIM] = make_buffer(room * sizeof(glm::vec4), anims.data());
	crowd->buffers[BUF_CHASE] = make_buffer(room * sizeof(t_gpu_chase), chases.data());
	crowd->buffers[BUF_HEALTH] = make_buffer(room * sizeof(t_gpu_health), healths.data());
	crowd->buffers[BUF_FREE] = make_buffer(room * sizeof(uint32_t), free_slots.data());
}

static void	make_events(t_gpu_crowd *crowd)
{
	const GLbitfield flags = GL_MAP_READ_BIT | GL_MAP_PERSISTENT_BIT | GL_MAP_COHERENT_BIT;

	glCreateBuffers(GPU_CROWD_MAX_DELAY, crowd->back);
	for (int i = 0; i < GPU_CROWD_MAX_DELAY; i++)
	{
		glNamedBufferStorage(crowd->back[i], sizeof(t_gpu_events), NULL, flags | GL_CLIENT_STORAGE_BIT);
		crowd->back_map[i] = (const t_gpu_events *)glMapNamedBufferRange(crowd->back[i], 0, sizeof(t_gpu_events), flags);
	}
}

/*
The driver only finishes a shader when it is used, and this takes 5 to 70 ms for each: the game would stop at the first tick, and
again at the first bullet or the first spit. So each one is used here, for nobody: the number of groups is in a buffer, so the
driver does not know that it is 0.
*/
static void	finish_shaders(const std::vector<GLuint> &programs)
{
	const GLuint	nobody[3] = {0, 0, 0};
	GLuint			groups;

	glCreateBuffers(1, &groups);
	glNamedBufferStorage(groups, sizeof(nobody), nobody, 0);
	glBindBuffer(GL_DISPATCH_INDIRECT_BUFFER, groups);
	for (const GLuint program : programs)
	{
		glUseProgram(program);
		glDispatchComputeIndirect(0);
	}
	glFinish();
	glBindBuffer(GL_DISPATCH_INDIRECT_BUFFER, 0);
	glDeleteBuffers(1, &groups);
}

static void	load_shaders(t_gpu_crowd *crowd)
{
	const std::string tiles = "#define USE_TILES\n", events = "#define USE_EVENTS\n", giants = "#define USE_GIANTS\n";
	const std::string bursts = "#define USE_BURSTS\n", blasts = "#define USE_BLASTS\n", bodies = "#define USE_BODIES\n", freed = "#define USE_FREED\n";
	const std::string hunts = "#define USE_HUNT\n", poison = "#define USE_POISON\n", apart = "#define FLIES_APART\n";
	const std::string each = "#define EACH " + std::to_string(SUM_EACH) + "u\n";
	const std::string in_order = crowd->settings.bullets_in_order ? "#define IN_ORDER\n" : "";
	const struct { GLuint *program; const char *file; std::string defines; } shaders[] = {
		{&crowd->hunt, "hunt.glsl", hunts},
		{&crowd->poison_hurt, "poison.glsl", poison},
		{&crowd->walk, "walk.glsl", tiles + hunts + poison},
		{&crowd->clear, "grid_clear.glsl", ""},
		{&crowd->count, "grid_count.glsl", ""},
		{&crowd->count_ground, "grid_count.glsl", apart},
		{&crowd->scatter_ground, "grid_scatter.glsl", apart},
		{&crowd->sum_up, "grid_sum.glsl", each + "#define SUM_UP\n"},
		{&crowd->sum_top, "grid_sum.glsl", each + "#define SUM_TOP\n"},
		{&crowd->sum_down, "grid_sum.glsl", each + "#define SUM_DOWN\n"},
		{&crowd->scatter, "grid_scatter.glsl", ""},
		{&crowd->giants_clear, "grid_giants.glsl", giants + "#define CLEAR\n"},
		{&crowd->giants_list, "grid_giants.glsl", giants},
		{&crowd->push, "push.glsl", tiles + giants},
		{&crowd->push_first, "push.glsl", tiles + giants + "#define FIRST_PASS\n"},
		{&crowd->leave, "leave_grid.glsl", bursts + blasts},
		{&crowd->leave_sort, "leave_grid.glsl", "#define NO_BLAST\n"},
		{&crowd->burst_clear, "burst_clear.glsl", bursts},
		{&crowd->bullet, "bullet.glsl", tiles + events + in_order},
		{&crowd->bullet_find, "bullet.glsl", tiles + events + "#define FIND\n"},
		{&crowd->finish, "finish.glsl", events + bursts + bodies + freed},
		{&crowd->free_count, "free_slots.glsl", events + freed + "#define COUNT\n"},
		{&crowd->free_sum, "free_slots.glsl", events + freed + "#define SUM\n"},
		{&crowd->free_list, "free_slots.glsl", events + freed},
		{&crowd->body, "body.glsl", tiles + blasts + bodies},
		{&crowd->spit_fly, "spit.glsl", tiles + events + "#define FLY\n"},
		{&crowd->spit_start, "spit.glsl", tiles + events},
		{&crowd->spawn, "spawn.glsl", ""},
		{&crowd->empty, "clear.glsl", events},
	};

	std::vector<GLuint> programs;

	crowd->ok = true;
	for (const auto &shader : shaders)
	{
		*shader.program = load_compute(SHADERS "common.glsl", std::string(SHADERS) + shader.file, shader.defines);
		crowd->ok &= *shader.program != 0;
		programs.push_back(*shader.program);
	}
	if (crowd->ok)
		finish_shaders(programs);
}

static bool	gpu_can()
{
	GLint major = 0, minor = 0, buffers = 0;

	glGetIntegerv(GL_MAJOR_VERSION, &major);
	glGetIntegerv(GL_MINOR_VERSION, &minor);
	if (major * 10 + minor >= 45)
		glGetIntegerv(GL_MAX_COMPUTE_SHADER_STORAGE_BLOCKS, &buffers);
	return buffers >= BUF_COUNT;
}

static std::vector<t_gpu_bullet>	free_bullets()
{
	t_gpu_bullet nobody = {};

	nobody.range = -1;
	return std::vector<t_gpu_bullet>(GPU_CROWD_MAX_BULLETS, nobody);
}

/* As block_count in free_slots.glsl */
static int	free_blocks(const t_gpu_crowd *crowd)
{
	return crowd->tick.capacity / (32 * 256) + 1;
}

/* As giants_side in common.glsl */
static int	giants_cells(const t_gpu_crowd *crowd)
{
	const int side = (crowd->tick.cells_side + GIANT_CELL - 1) / GIANT_CELL;

	return side * side;
}

static void	make_buffers(t_gpu_crowd *crowd, const t_ecs *ecs)
{
	const int	room = crowd->tick.capacity, chunks = crowd->tick.land_chunks * crowd->tick.land_chunks;
	const std::vector<t_gpu_bullet> bullets = free_bullets();

	take_walkers(crowd, ecs);
	/* where they are in the ECS: it is their last pose in the first tick */
	std::vector<t_gpu_pose>	poses(crowd->tick.first_body + crowd->tick.max_bodies);
	int						taken = 0;
	for (int id = 0; id < ecs->end && taken < room; id++)
		if (is_walker(ecs, id))
			poses[taken++] = pose_of(ecs, id);
	crowd->buffers[BUF_POSE] = make_buffer(poses.size() * sizeof(t_gpu_pose), poses.data());
	crowd->buffers[BUF_POSE_LAST] = make_buffer(poses.size() * sizeof(t_gpu_pose), NULL);
	crowd->buffers[BUF_TILES] = make_buffer(chunks * (sizeof(t_tile_rows) + sizeof(uint32_t)), NULL);
	crowd->buffers[BUF_FLOW] = make_buffer((FAR_FIRST + FLOW_SIDE(FLOW_FAR_RADIUS) * FLOW_SIDE(FLOW_FAR_RADIUS)) * sizeof(uint32_t), NULL);
	crowd->buffers[BUF_CELLS] = make_buffer(crowd->cells * sizeof(uint32_t), NULL);
	/* these two are swapped all the time, and the one that is free also keeps what the bullets found */
	const size_t bodies_size = std::max(room * sizeof(t_gpu_body), (size_t)GPU_CROWD_MAX_BULLETS * FOUND_SIZE);
	crowd->buffers[BUF_BODIES] = make_buffer(bodies_size, NULL);
	crowd->buffers[BUF_BODIES_OUT] = make_buffer(bodies_size, NULL);
	crowd->buffers[BUF_BODY_VELOCITY] = make_buffer(room * sizeof(glm::vec2), NULL);
	crowd->buffers[BUF_BULLETS] = make_buffer(sizeof(t_gpu_bullet) * bullets.size(), bullets.data());
	crowd->buffers[BUF_EVENTS] = make_buffer(sizeof(t_gpu_events), NULL);
	crowd->giants = make_buffer((giants_cells(crowd) + 1 + (size_t)room * 3) * sizeof(uint32_t), NULL);
	/* one place even without bodies: the shaders have to find something */
	crowd->dead = make_buffer(std::max(crowd->tick.max_bodies, 1) * (size_t)DEAD_SIZE, NULL);
	crowd->freed = make_buffer((room / 32 + 1 + free_blocks(crowd)) * sizeof(uint32_t), NULL);
	crowd->bursts = make_buffer((BURST_CELLS + 1 + (size_t)room * 3) * sizeof(uint32_t), NULL);
	crowd->spits = make_buffer((GPU_CROWD_MAX_SPITS * SPIT_FLOATS + 2) * sizeof(float),
		std::vector<float>(GPU_CROWD_MAX_SPITS * SPIT_FLOATS + 2, 0).data());
	crowd->poison = make_buffer(sizeof(ecs->poison.cells), NULL);
	crowd->uniforms = make_buffer(sizeof(t_gpu_tick), NULL);
	crowd->sums[0] = make_buffer(crowd->tops * SUM_EACH * sizeof(uint32_t), NULL);
	crowd->sums[1] = make_buffer(crowd->tops * sizeof(uint32_t), NULL);
	make_events(crowd);
	/* not GL_TIMESTAMP: Mesa d3d12 gives it in steps of 137 seconds, see docs/gpu.md */
	glCreateQueries(GL_TIME_ELAPSED, (GPU_CROWD_MAX_DELAY + 1) * PASS_COUNT, &crowd->queries[0][0]);
}

static void	free_buffers(t_gpu_crowd *crowd)
{
	const GLuint programs[] = {crowd->hunt, crowd->count_ground, crowd->scatter_ground, crowd->poison_hurt, crowd->walk, crowd->clear, crowd->count, crowd->sum_up, crowd->sum_top, crowd->sum_down,
		crowd->scatter, crowd->push, crowd->push_first, crowd->giants_clear, crowd->giants_list, crowd->burst_clear, crowd->spit_fly, crowd->spit_start, crowd->leave, crowd->leave_sort, crowd->bullet, crowd->bullet_find, crowd->finish, crowd->free_count, crowd->free_sum, crowd->free_list, crowd->body, crowd->spawn, crowd->empty};

	glFinish();
	for (GLuint program : programs)
		glDeleteProgram(program);
	for (GLsync ready : crowd->back_ready)
		glDeleteSync(ready);
	glDeleteQueries((GPU_CROWD_MAX_DELAY + 1) * PASS_COUNT, &crowd->queries[0][0]);
	glDeleteBuffers(GPU_CROWD_MAX_DELAY, crowd->back);
	glDeleteBuffers(BUF_COUNT, crowd->buffers);
	glDeleteBuffers(1, &crowd->poison);
	glDeleteBuffers(1, &crowd->uniforms);
	glDeleteBuffers(2, crowd->sums);
	glDeleteBuffers(1, &crowd->spits);
	glDeleteBuffers(1, &crowd->giants);
	glDeleteBuffers(1, &crowd->bursts);
	glDeleteBuffers(1, &crowd->dead);
	glDeleteBuffers(1, &crowd->freed);
}

static void	add_walkers(void *ctx, int count, glm::vec2 pos, float radius)
{
	if (count > 0)
		((t_gpu_crowd *)ctx)->batches.push_back({pos, radius, count});
}

static void	add_blast(void *ctx, const t_explosion *from)
{
	t_gpu_crowd *crowd = (t_gpu_crowd *)ctx;

	crowd->blasts.push_back({from->pos, from->blast.radius, from->blast.length > 0 ? from->blast.length + 0.5f : 0,
		blast_half_width(&from->blast), from->push, 0, 0});
}

/*
When this one stops. 4: it is drawn where it stopped, then its place is cleaned in both buffers of poses, and one for the
last digit of its range.
*/
static int	bullet_end(const t_gpu_crowd *crowd, float range, float speed)
{
	const float ticks = glm::clamp(range / glm::max(speed * ECS_DT, 0.001f), 0.0f, 1e6f);

	return crowd->tick.tick + (int)ceilf(ticks) + 4;
}

static void	add_bullets(void *ctx, t_ecs *ecs, const t_shot *shot)
{
	t_gpu_crowd			*crowd = (t_gpu_crowd *)ctx;
	const t_pierce_odds	odds = pierce_odds(&shot->pierce);

	for (int i = 0; i < shot->bullets; i++)
	{
		const float		yaw = atan2f(shot->dir.x, shot->dir.y) + ecs_random(ecs, -shot->spread, shot->spread);
		t_gpu_bullet	bullet = {shot->pos, shot->speed * glm::vec2(sinf(yaw), cosf(yaw)), shot->range, shot->damage, odds,
			0, ecs->random, {}};
		/* it leaves the gun, and is at its own height one tick later */
		const glm::vec2	muzzle = shot->pos + glm::vec2(shot->muzzle.x, shot->muzzle.z);

		crowd->bullets.push_back(bullet);
		crowd->ends.push_back(bullet_end(crowd, shot->range, shot->speed));
		crowd->muzzles.push_back({muzzle, glm::packSnorm2x16(glm::vec2(remainderf(yaw, 2 * (float)M_PI) / (float)M_PI, 0)),
			glm::packUnorm4x8(glm::vec4(0, 0.5f, 0.25f, shot->muzzle.y / 4))});
	}
}

static void	clear(void *ctx)
{
	t_gpu_crowd *crowd = (t_gpu_crowd *)ctx;

	crowd->clearing = true;
	crowd->left = crowd->spawned;
	crowd->blasts.clear();
	crowd->batches.clear();
	crowd->bullets.clear();
	crowd->muzzles.clear();
	crowd->ends.clear();
}

static void	tick(void *ctx, t_ecs *ecs);

/* The ones that fly. The walkers have other numbers now, so who was already hit is forgotten, not how many */
static void	take_bullets(t_gpu_crowd *crowd, const t_ecs *ecs)
{
	ECS_EACH(ecs, id, COMP_POSITION | COMP_BULLET)
	{
		const t_bullet	*from = &ecs->bullet[id];
		t_gpu_bullet	bullet = {ecs->position[id], from->v, from->range, from->damage, from->pierce, from->hit_count, ecs->birth[id], {}};

		std::fill(std::begin(bullet.hits), std::end(bullet.hits), UINT32_MAX);
		crowd->ends.push_back(bullet_end(crowd, from->range, glm::length(from->v)));
		crowd->bullets.push_back(bullet);
		crowd->muzzles.push_back({ecs->position[id], glm::packSnorm2x16(glm::vec2(ecs->rotation[id].yaw / (float)M_PI, 0)),
			glm::packUnorm4x8(glm::vec4(0, 0.5f, 0.25f, BULLET_HEIGHT / 4))});
	}
}

t_gpu_crowd	*gpu_crowd_create(t_ecs *ecs, int capacity, int window, const t_gpu_crowd_settings &settings)
{
	if (!gpu_can())
		return NULL;
	t_gpu_crowd	*crowd = new t_gpu_crowd();
	const int	chunks = 2 * glm::clamp(window, 1, (TILES_CACHE - 1) / 2) + 1, side = chunks * TILES_SIZE;

	crowd->settings = settings;
	crowd->settings.delay = glm::clamp(settings.delay, 1, GPU_CROWD_MAX_DELAY);
	crowd->driver = {crowd, add_walkers, add_bullets, add_blast, clear, tick};
	crowd->tick.capacity = std::min(capacity, GPU_CROWD_MAX_WALKERS);
	crowd->tick.max_bodies = glm::clamp(settings.bodies, 0, GPU_CROWD_MAX_WALKERS);
	crowd->tick.first_body = crowd->tick.capacity + GPU_CROWD_MAX_BULLETS + GPU_CROWD_MAX_SPITS;
	crowd->tick.land_chunks = chunks;
	crowd->tick.cells_side = side;
	crowd->tick.relax = settings.relax;
	crowd->tick.average = settings.average;
	crowd->land.resize(chunks * chunks);
	/* one more cell: where the last one ends. Then each level is full: the shader has no side to check */
	crowd->tops = (side * side + 1) / (SUM_EACH * SUM_EACH) + 1;		// two more cells: who is in the air, and the end
	crowd->cells = crowd->tops * SUM_EACH * SUM_EACH;
	make_buffers(crowd, ecs);
	load_shaders(crowd);
	if (!crowd->ok)
	{
		free_buffers(crowd);
		delete crowd;
		return NULL;
	}
	take_bullets(crowd, ecs);
	ecs_set_driver(ecs, &crowd->driver);
	return crowd;
}

void	gpu_crowd_free(t_gpu_crowd *crowd, t_ecs *ecs)
{
	if (!crowd)
		return;
	ecs->driver = NULL;
	free_buffers(crowd);
	delete crowd;
}

int	gpu_crowd_bodies(const t_gpu_crowd *crowd)
{
	return (int)std::min((uint32_t)crowd->tick.max_bodies, crowd->events.body_count + BODIES_MORE);
}

int	gpu_crowd_alive(const t_gpu_crowd *crowd)
{
	return crowd->spawned - std::max((int)crowd->events.free_count, crowd->left);
}

/*** What the CPU sends ***/

static int	modulo(int a, int b)
{
	return ((a % b) + b) % b;
}

/*
The chunks around the player, only the ones that are not what was sent. A chunk keeps its slot when the player moves:
only the new line of chunks is sent. They come from the cache of the ECS, so what a bomb digs is seen in the next tick,
as on the CPU.
*/
static void	send_land(t_gpu_crowd *crowd, t_ecs *ecs)
{
	const int			side = crowd->tick.land_chunks;
	const glm::ivec2	center(floor_int(ecs->player.x) >> 4, floor_int(ecs->player.y) >> 4);
	const glm::ivec2	corner = center - side / 2;
	std::vector<int>	changed;

	if (crowd->land_stamp == ecs->tiles.stamp && crowd->land_center == center)
		return;
	crowd->land_stamp = ecs->tiles.stamp;
	crowd->land_center = center;
	crowd->tick.land_corner = corner * TILES_SIZE;
	crowd->tick.land_first = glm::ivec2(modulo(corner.x, side), modulo(corner.y, side));
	for (int x = corner.x; x < corner.x + side; x++)
	for (int y = corner.y; y < corner.y + side; y++)
	{
		const int			slot = modulo(x, side) * side + modulo(y, side);
		const t_tile_rows	*rows = tiles_of_chunk(&ecs->tiles, x, y);
		const t_gpu_chunk	now = {rows ? *rows : t_tile_rows(), rows != NULL};

		if (!memcmp(&now, &crowd->land[slot], sizeof(now)))
			continue;
		crowd->land[slot] = now;
		changed.push_back(slot);
	}

	const GLuint	buffer = crowd->buffers[BUF_TILES];
	const size_t	size = sizeof(t_tile_rows), flags = side * side * size;
	if (changed.size() > 64)			// one big copy is faster than many small ones
	{
		std::vector<t_tile_rows>	rows;
		std::vector<uint32_t>		loaded;
		for (const t_gpu_chunk &chunk : crowd->land)
			rows.push_back(chunk.rows), loaded.push_back(chunk.loaded);
		glNamedBufferSubData(buffer, 0, flags, rows.data());
		glNamedBufferSubData(buffer, flags, loaded.size() * sizeof(uint32_t), loaded.data());
		return;
	}
	for (const int slot : changed)
	{
		glNamedBufferSubData(buffer, slot * size, size, &crowd->land[slot].rows);
		glNamedBufferSubData(buffer, flags + slot * sizeof(uint32_t), sizeof(uint32_t), &crowd->land[slot].loaded);
	}
}

static void	send_field(t_gpu_crowd *crowd, const t_flow *flow, int first)
{
	glNamedBufferSubData(crowd->buffers[BUF_FLOW], first * sizeof(uint32_t), flow->cells.size() * sizeof(uint32_t),
		flow->cells.data());
}

/* The far one is after the biggest first one */
static void	send_flow(t_gpu_crowd *crowd, const t_ecs *ecs)
{
	const t_flow	*flow = &ecs->flow;
	const t_flow	*far = &ecs->far_flow.fields[ecs->far_flow.ready];
	const bool		on = ecs->settings.chase == CHASE_FLOW;

	if (on && (!crowd->flow_on || crowd->flow_builds != flow->builds))
		send_field(crowd, flow, 0);
	if (on && far->side > 0 && (!crowd->flow_on || crowd->far_builds != ecs->far_flow.builds))
		send_field(crowd, far, FAR_FIRST);
	if (on)
	{
		crowd->flow_builds = flow->builds;
		crowd->far_builds = ecs->far_flow.builds;
	}
	crowd->tick.flow_side = on ? flow->side : 0;
	crowd->tick.flow_corner = flow->corner;
	crowd->tick.far_side = on ? far->side : 0;
	crowd->tick.far_corner = far->corner;
	crowd->tick.far_first = FAR_FIRST;
	crowd->flow_on = on;
}

/* The places of the ones that stopped are free. The oldest group first: one that flies for long keeps the ones after it */
static void	forget_bullets(t_gpu_crowd *crowd)
{
	t_gpu_tick *tick = &crowd->tick;

	while (!crowd->flying.empty() && (crowd->flying.front().end < tick->tick || tick->bullet_slots > GPU_CROWD_MAX_BULLETS))
	{
		t_bullet_group	*oldest = &crowd->flying.front();
		const int		count = oldest->end < tick->tick ? oldest->count
			: std::min(oldest->count, tick->bullet_slots - GPU_CROWD_MAX_BULLETS);		// too many: the new ones take their places

		tick->first_bullet = (tick->first_bullet + count) % GPU_CROWD_MAX_BULLETS;
		tick->bullet_slots -= count;
		oldest->count -= count;
		if (oldest->count == 0)
			crowd->flying.pop_front();
	}
}

static void	send_bullets(t_gpu_crowd *crowd)
{
	const int	poses = crowd->tick.capacity;

	/* more than all the places: only the last ones */
	const size_t	lost = crowd->bullets.size() - std::min(crowd->bullets.size(), (size_t)GPU_CROWD_MAX_BULLETS);
	/* one copy, two at the end of the places: a copy for each bullet is slow */
	for (size_t i = lost; i < crowd->bullets.size();)
	{
		const int		slot = (crowd->tick.first_bullet + crowd->tick.bullet_slots) % GPU_CROWD_MAX_BULLETS;
		const size_t	count = std::min(crowd->bullets.size() - i, (size_t)(GPU_CROWD_MAX_BULLETS - slot));

		glNamedBufferSubData(crowd->buffers[BUF_BULLETS], slot * sizeof(t_gpu_bullet), count * sizeof(t_gpu_bullet), &crowd->bullets[i]);
		glNamedBufferSubData(crowd->buffers[BUF_POSE_LAST], (poses + slot) * sizeof(t_gpu_pose), count * sizeof(t_gpu_pose),
			&crowd->muzzles[i]);
		for (size_t j = i; j < i + count; j++)
		{
			if (crowd->flying.empty() || crowd->flying.back().end != crowd->ends[j])
				crowd->flying.push_back({0, crowd->ends[j]});
			crowd->flying.back().count++;
		}
		crowd->tick.bullet_slots += (int)count;
		i += count;
	}
	forget_bullets(crowd);
	crowd->bullets.clear();
	crowd->muzzles.clear();
	crowd->ends.clear();
}

/* The new walkers take the slots that are free for sure: who does not find one is lost, as in the ECS */
static void	give_batches(t_gpu_crowd *crowd)
{
	t_gpu_tick	*tick = &crowd->tick;
	int			room = tick->capacity - gpu_crowd_alive(crowd);

	tick->batch_count = std::min((int)crowd->batches.size(), GPU_CROWD_MAX_BATCHES);
	tick->spawn_first = crowd->spawned;
	tick->spawn_count = 0;
	for (int i = 0; i < tick->batch_count; i++)
	{
		const int count = std::min(room, crowd->batches[i].end);

		room -= count;
		tick->spawn_count += count;
		tick->batches[i] = {crowd->batches[i].pos, crowd->batches[i].radius, tick->spawn_count};
	}
	crowd->batches.erase(crowd->batches.begin(), crowd->batches.begin() + tick->batch_count);
	crowd->spawned += tick->spawn_count;
	tick->count = std::min(tick->capacity, crowd->spawned);
}

static void	send_tick(t_gpu_crowd *crowd, const t_ecs *ecs)
{
	t_gpu_tick *tick = &crowd->tick;

	tick->player = ecs->player;
	tick->attacks = ecs->settings.walker_damage > 0;
	tick->squeeze_end = ecs->chase_changes != crowd->chases_seen;
	crowd->chases_seen = ecs->chase_changes;
	tick->burn_ticks = burn_ticks(&ecs->settings);
	tick->burn_damage = (int)glm::min(ecs->settings.burn_damage * ECS_DT * HP_UNIT + 0.5f, (float)HP_MOST);
	tick->burn_chance = burn_chance(&ecs->settings);
	tick->spitters = ecs->settings.spitters;
	tick->spit_period = spit_period(&ecs->settings);
	tick->spit_range = ecs->settings.spit_range;
	tick->puddle_ticks = puddle_ticks(&ecs->settings);
	tick->ecs_tick = ecs->tick;
	tick->first_spit = tick->capacity + GPU_CROWD_MAX_BULLETS;
	tick->max_spits = GPU_CROWD_MAX_SPITS;
	/* a giant stays after the parameter goes back to 0 */
	tick->reach = std::max({tick->reach, ecs->crowd.reach, ecs->settings.walker_giants > 0 ? 2 : 1});
	crowd->spits_on |= tick->spitters > 0;
	tick->exploders = ecs->settings.exploders;
	tick->burst_damage = ecs->settings.burst_damage;
	tick->bursts_on |= tick->exploders > 0;
	tick->rivals = ecs->settings.rivals;
	tick->rival_damage = (int)glm::min(ecs->settings.rival_damage * ECS_DT * HP_UNIT + 0.5f, (float)HP_MOST);
	tick->healers = ecs->settings.healers;
	tick->heal_power = (int)glm::min(ecs->settings.heal_power * ECS_DT * HP_UNIT + 0.5f, (float)HP_MOST / 256);
	tick->rise_time = ecs->settings.rise_time;
	tick->stagger_time = ecs->settings.stagger_time;
	tick->hunt_range = ecs->settings.rivals > 0 ? ecs->settings.hunt_range : 0;
	/* poison_power and poison_corner are still the ones of the last tick */
	tick->wary = tick->poison_power > 0 && !crowd->clearing ? ecs->settings.wary : 0;
	tick->leapers = ecs->settings.leapers;
	tick->poison_felt_corner = tick->poison_corner;
	tick->poison_power = ecs->poison.on ? poison_power(&ecs->settings) : 0;
	tick->poison_corner = ecs->poison.corner;
	tick->body_ticks = (int)(ecs->settings.bodies_time * ECS_TICK_RATE + 0.5f);
	tick->walker_speed = ecs->settings.walker_speed;
	tick->walker_hp = hp_units(ecs->settings.walker_health);
	for (int i = 0; i < KIND_COUNT; i++)
		tick->kinds[i] = glm::vec4(g_walker_kinds[i].radius, g_walker_kinds[i].speed, g_walker_kinds[i].health,
			walker_kind_dice(&ecs->settings, i));
	give_batches(crowd);
	/* too many bombs at once: the last ones hurt in the next tick */
	tick->blast_count = std::min((int)crowd->blasts.size(), GPU_CROWD_MAX_BLASTS);
	for (int i = 0; i < tick->blast_count; i++)
	{
		tick->blasts[i] = crowd->blasts[i];
		tick->blasts[i].damage = ecs->settings.bomb_damage;
	}
	crowd->blasts.erase(crowd->blasts.begin(), crowd->blasts.begin() + tick->blast_count);
	glNamedBufferSubData(crowd->uniforms, 0, sizeof(*tick), tick);
}

/*** What comes back ***/

static void	read_events(t_gpu_crowd *crowd, int slot)
{
	const double start = now_us();

	crowd->back_wait_us = 0;
	if (!crowd->back_ready[slot])
		return;
	glClientWaitSync(crowd->back_ready[slot], GL_SYNC_FLUSH_COMMANDS_BIT, 1000000000);
	glDeleteSync(crowd->back_ready[slot]);
	crowd->back_ready[slot] = 0;
	memcpy(&crowd->events, crowd->back_map[slot], sizeof(crowd->events));
	crowd->back_wait_us = now_us() - start;
}

/* The new ones go in the lists of the ECS, and from there in the snapshot */
static void	give_events(t_gpu_crowd *crowd, t_ecs *ecs)
{
	const t_gpu_events *events = &crowd->events;

	ecs->blows += events->blows - crowd->blows_seen;
	crowd->blows_seen = events->blows;
	ecs->spit_hits += events->spit_hits - crowd->spit_hits_seen;
	crowd->spit_hits_seen = events->spit_hits;
	ecs->puddle_hits += events->puddle_hits - crowd->puddle_hits_seen;
	crowd->puddle_hits_seen = events->puddle_hits;
	ecs->burst_hits += events->burst_hits - crowd->burst_hits_seen;
	crowd->burst_hits_seen = events->burst_hits;
	/* the deaths of one tick: in the order of the slots as on the CPU, the GPU writes them in any order */
	const uint32_t			dead = events->death_count - crowd->deaths_seen;
	const uint32_t			told = std::min(dead, (uint32_t)GPU_CROWD_MAX_DEATHS);
	std::vector<t_gpu_death>	deaths;
	for (uint32_t i = events->death_count - told; i != events->death_count; i++)
		deaths.push_back(events->deaths[i % GPU_CROWD_MAX_DEATHS]);
	std::sort(deaths.begin(), deaths.end(), [](const t_gpu_death &a, const t_gpu_death &b) { return (a.id & ~HAS_BODY) < (b.id & ~HAS_BODY); });
	ecs->death_count += dead - told;				// more than the list can say: they are only counted
	for (const t_gpu_death &from : deaths)
		ecs->deaths[ecs->death_count++ % ECS_MAX_DEATHS] = {from.pos, from.yaw, from.phase, from.swing, from.scale,
			from.velocity, from.hit, from.raise, explodes(&ecs->settings, from.id & ~HAS_BODY),
			(from.id & HAS_BODY) != 0, clothes_of(&ecs->settings, from.id & ~HAS_BODY)};
	crowd->deaths_seen = events->death_count;

	const uint32_t	hits = events->impact_count - crowd->impacts_seen;
	const uint32_t	shown = std::min(hits, (uint32_t)GPU_CROWD_MAX_IMPACTS);
	ecs->impact_count += hits - shown;
	for (uint32_t i = events->impact_count - shown; i != events->impact_count; i++)
	{
		const t_gpu_impact *from = &events->impacts[i % GPU_CROWD_MAX_IMPACTS];
		ecs->impacts[ecs->impact_count++ % ECS_MAX_IMPACTS] = {from->pos, from->wall != 0};
	}
	crowd->impacts_seen = events->impact_count;
}

static void	send_events_back(t_gpu_crowd *crowd, int slot)
{
	glMemoryBarrier(GL_BUFFER_UPDATE_BARRIER_BIT);
	glCopyNamedBufferSubData(crowd->buffers[BUF_EVENTS], crowd->back[slot], 0, 0, sizeof(t_gpu_events));
	crowd->back_ready[slot] = glFenceSync(GL_SYNC_GPU_COMMANDS_COMPLETE, 0);
	glFlush();
}

static void	read_timers(t_gpu_crowd *crowd, int slot)
{
	GLuint64 time;

	if (!crowd->queried[slot])
		return;
	for (int i = 0; i < PASS_COUNT; i++)
	{
		glGetQueryObjectui64v(crowd->queries[slot][i], GL_QUERY_RESULT, &time);
		crowd->pass_us[i] = time / 1000.0;
	}
}

/*** The tick ***/

static void	bind_buffers(const t_gpu_crowd *crowd)
{
	glBindBuffersBase(GL_SHADER_STORAGE_BUFFER, 0, BUF_COUNT, crowd->buffers);
	glBindBufferBase(GL_UNIFORM_BUFFER, 0, crowd->uniforms);
}

/* Everything written before is seen by what comes after */
static void	run(GLuint program, int invocations, int group)
{
	glUseProgram(program);
	glDispatchCompute((invocations + group - 1) / group, 1, 1);
	glMemoryBarrier(GL_SHADER_STORAGE_BARRIER_BIT);
}

static void	swap_buffers(t_gpu_crowd *crowd, int a, int b)
{
	std::swap(crowd->buffers[a], crowd->buffers[b]);
	glBindBufferBase(GL_SHADER_STORAGE_BUFFER, a, crowd->buffers[a]);
	glBindBufferBase(GL_SHADER_STORAGE_BUFFER, b, crowd->buffers[b]);
}

/* The time of a pass goes from its start to the start of the next one. slot: of the timers, -1 for none */
static void	start_pass(const t_gpu_crowd *crowd, int slot, int pass)
{
	if (!crowd->settings.timers || slot < 0)
		return;
	if (pass > 0)
		glEndQuery(GL_TIME_ELAPSED);
	if (pass < PASS_COUNT)
		glBeginQuery(GL_TIME_ELAPSED, crowd->queries[slot][pass]);
}

/* count: numbers of the lower level */
static void	sum_level(GLuint program, GLuint lower, GLuint upper, int count)
{
	glBindBufferBase(GL_SHADER_STORAGE_BUFFER, SUM_LOWER, lower);
	glBindBufferBase(GL_SHADER_STORAGE_BUFFER, SUM_UPPER, upper);
	run(program, count / SUM_EACH, 64);
}

/* Up then down, as in grid_sum.glsl */
static void	sum_cells(t_gpu_crowd *crowd)
{
	const GLuint	cells = crowd->buffers[BUF_CELLS], *sums = crowd->sums;
	const int		blocks = crowd->tops * SUM_EACH;

	sum_level(crowd->sum_up, cells, sums[0], crowd->cells);
	sum_level(crowd->sum_up, sums[0], sums[1], blocks);
	sum_level(crowd->sum_top, sums[1], 0, SUM_EACH);
	sum_level(crowd->sum_down, sums[0], sums[1], blocks);
	sum_level(crowd->sum_down, cells, sums[0], crowd->cells);
	glBindBufferBase(GL_SHADER_STORAGE_BUFFER, SUM_LOWER, cells);
	glBindBufferBase(GL_SHADER_STORAGE_BUFFER, SUM_UPPER, crowd->buffers[BUF_BODIES]);
}

/* apart: who leaps is after all the others, where no push looks */
static void	sort_in_cells(t_gpu_crowd *crowd, bool apart, int slot = -1)
{
	run(crowd->clear, crowd->cells, 256);
	run(apart ? crowd->count_ground : crowd->count, crowd->tick.count, 128);
	start_pass(crowd, slot, PASS_SUM_CELLS);
	sum_cells(crowd);
	start_pass(crowd, slot, PASS_SCATTER);
	run(apart ? crowd->scatter_ground : crowd->scatter, crowd->tick.count, 128);
	swap_buffers(crowd, BUF_BODIES, BUF_BODIES_OUT);
}

/* After this the shaders do not find the flow field any more: only the walk needs it */
static void	clear_bursts(const t_gpu_crowd *crowd)
{
	glBindBufferBase(GL_SHADER_STORAGE_BUFFER, BUF_FLOW, crowd->bursts);
	run(crowd->burst_clear, BURST_CELLS + 1, 256);
}

/* Before the bullets and the walkers of this tick */
static void	clear_all(t_gpu_crowd *crowd)
{
	const std::vector<t_gpu_bullet>	bullets = free_bullets();

	glNamedBufferSubData(crowd->buffers[BUF_BULLETS], 0, bullets.size() * sizeof(t_gpu_bullet), bullets.data());
	if (crowd->spits_on)
		glClearNamedBufferData(crowd->spits, GL_R32UI, GL_RED_INTEGER, GL_UNSIGNED_INT, NULL);
	bind_buffers(crowd);
	run(crowd->empty, crowd->tick.capacity, 128);
	clear_bursts(crowd);
}

static void	list_giants(const t_gpu_crowd *crowd)
{
	if (crowd->tick.reach <= 1)
		return;
	run(crowd->giants_clear, giants_cells(crowd) + 1, 256);
	run(crowd->giants_list, crowd->tick.count, 128);
}

static void	push_all(t_gpu_crowd *crowd)
{
	const int count = crowd->tick.count;

	/* all the bindings are used: the giants take the one of the bullets, that nobody needs here */
	glBindBufferBase(GL_SHADER_STORAGE_BUFFER, BUF_BULLETS, crowd->giants);
	list_giants(crowd);
	for (int i = 0; i < crowd->settings.push_passes; i++)
	{
		if (i > 0 && crowd->settings.grid_each_pass)
		{
			run(crowd->leave_sort, count, 128);
			sort_in_cells(crowd, true);
			list_giants(crowd);
		}
		run(i == 0 && (crowd->tick.burn_ticks > 0 || crowd->tick.rivals + crowd->tick.healers > 0) ? crowd->push_first : crowd->push, count, 128);
		swap_buffers(crowd, BUF_BODIES, BUF_BODIES_OUT);
	}
	glBindBufferBase(GL_SHADER_STORAGE_BUFFER, BUF_BULLETS, crowd->buffers[BUF_BULLETS]);
}

/*
The pushes took the walkers away from where they were sorted, up to 4 blocks in a dense crowd: a bullet that looks so far around
is 5 times slower, and one that does not look misses them. So they are sorted again.
*/
static void	run_bullets(t_gpu_crowd *crowd)
{
	sort_in_cells(crowd, false);
	if (crowd->settings.bullets_in_order)
	{
		run(crowd->bullet_find, crowd->tick.bullet_slots, 16);
		run(crowd->bullet, 1, 1);
	}
	else
		run(crowd->bullet, crowd->tick.bullet_slots, 16);
}

static void	run_spits(const t_gpu_crowd *crowd)
{
	glBindBufferBase(GL_SHADER_STORAGE_BUFFER, BUF_BODY_VELOCITY, crowd->spits);
	run(crowd->spit_fly, GPU_CROWD_MAX_SPITS, 128);
	if (crowd->tick.spitters > 0)
		run(crowd->spit_start, crowd->tick.count, 128);
	glBindBufferBase(GL_SHADER_STORAGE_BUFFER, BUF_BODY_VELOCITY, crowd->buffers[BUF_BODY_VELOCITY]);
}

static void	tick(void *ctx, t_ecs *ecs)
{
	t_gpu_crowd	*crowd = (t_gpu_crowd *)ctx;
	const int	timers = crowd->tick.tick % (GPU_CROWD_MAX_DELAY + 1);
	const int	back = crowd->tick.tick % crowd->settings.delay;

	read_timers(crowd, timers);
	read_events(crowd, back);
	give_events(crowd, ecs);
	const double start = now_us();
	send_land(crowd, ecs);
	send_flow(crowd, ecs);
	crowd->send_us = now_us() - start;
	send_tick(crowd, ecs);
	swap_buffers(crowd, BUF_POSE, BUF_POSE_LAST);
	if (crowd->clearing)
		clear_all(crowd);
	send_bullets(crowd);
	/* again: a clear needs the tick, and comes before the bullets */
	glNamedBufferSubData(crowd->uniforms, 0, sizeof(crowd->tick), &crowd->tick);
	bind_buffers(crowd);
	const int	count = crowd->tick.count;

	/* death_count goes to deaths_before */
	glCopyNamedBufferSubData(crowd->buffers[BUF_EVENTS], crowd->buffers[BUF_EVENTS], offsetof(t_gpu_events, death_count),
		offsetof(t_gpu_events, deaths_before), sizeof(uint32_t));
	start_pass(crowd, timers, PASS_SPAWN);
	if (crowd->tick.spawn_count > 0)
		run(crowd->spawn, crowd->tick.spawn_count, 64);
	start_pass(crowd, timers, PASS_WALK);
	if (crowd->tick.hunt_range > 0)
	{
		const int side = crowd->tick.cells_side / HUNT_CELL + 1;

		run(crowd->clear, side * side * 2 * 3, 256);		// as hunt_place in common.glsl
		run(crowd->hunt, count, 128);
	}
	glBindBufferBase(GL_SHADER_STORAGE_BUFFER, BUF_BODIES, crowd->poison);
	run(crowd->walk, count, 128);
	glBindBufferBase(GL_SHADER_STORAGE_BUFFER, BUF_BODIES, crowd->buffers[BUF_BODIES]);
	start_pass(crowd, timers, PASS_COUNT_CELLS);
	sort_in_cells(crowd, true, timers);
	start_pass(crowd, timers, PASS_PUSH);
	push_all(crowd);
	start_pass(crowd, timers, PASS_LEAVE);
	glBindBufferBase(GL_SHADER_STORAGE_BUFFER, BUF_FLOW, crowd->bursts);
	run(crowd->leave, count, 128);
	/* once at the start too: nobody knows what is in a new buffer, and leave_grid.glsl reads it when the first ones can explode */
	if (crowd->tick.bursts_on || crowd->tick.tick == 0)
		clear_bursts(crowd);
	start_pass(crowd, timers, PASS_BULLET);
	if (crowd->tick.bullet_slots > 0)
		run_bullets(crowd);
	start_pass(crowd, timers, PASS_FINISH);
	if (crowd->tick.poison_power > 0)
	{
		/* not before the walk: on the CPU too, they walk before the gas moves */
		glNamedBufferSubData(crowd->poison, 0, sizeof(ecs->poison.cells), ecs->poison.cells);
		glBindBufferBase(GL_SHADER_STORAGE_BUFFER, BUF_BODIES, crowd->poison);
		run(crowd->poison_hurt, count, 128);
	}
	glBindBufferBase(GL_SHADER_STORAGE_BUFFER, BUF_CELLS, crowd->dead);		// the grid is not needed any more
	glBindBufferBase(GL_SHADER_STORAGE_BUFFER, BUF_BODIES, crowd->freed);
	run(crowd->finish, count, 128);
	run(crowd->free_count, free_blocks(crowd), 16);
	run(crowd->free_sum, 1, 1);
	run(crowd->free_list, free_blocks(crowd), 16);
	start_pass(crowd, timers, PASS_BODY);
	if (crowd->tick.max_bodies > 0)
		run(crowd->body, gpu_crowd_bodies(crowd), 128);
	start_pass(crowd, timers, PASS_SPIT);
	if (crowd->spits_on)
		run_spits(crowd);
	start_pass(crowd, timers, PASS_EVENTS);
	send_events_back(crowd, back);
	start_pass(crowd, timers, PASS_COUNT);
	crowd->queried[timers] = crowd->settings.timers;
	crowd->tick.tick++;
	crowd->clearing = false;
}
