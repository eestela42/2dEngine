#include "GpuCrowd.hpp"
#include "Context.hpp"

#include <chrono>
#include <cstdio>
#include <cstring>

#define SUM_EACH	64			// numbers for one invocation of grid_sum.glsl
#define HP_UNIT		1024
#define NOBODY		(-2147483647)
#define SUM_LOWER	9			// its bindings: the ones of the cells and of the bodies
#define SUM_UPPER	10

const char	*const g_pass_names[PASS_COUNT] = {
	"spawn", "walk", "count", "sum", "scatter", "push", "leave", "bullet", "finish", "events"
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
	uint32_t	id;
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

static void	make_walkers(t_gpu_crowd *crowd, const t_ecs *ecs, int count)
{
	std::vector<glm::vec4>		anims(count);
	std::vector<t_gpu_chase>	chases(count);
	std::vector<t_gpu_health>	healths(count);
	std::vector<glm::vec2>		velocities(count);

	for (int i = 0; i < count; i++)
	{
		anims[i] = glm::vec4(ecs->rotation[i].yaw, ecs->rotation[i].target, ecs->render[i].phase, ecs->render[i].swing);
		chases[i] = {ecs->chase[i].speed, 0, glm::vec2(0), 0, 0, ecs->collider[i].radius, 0};
		healths[i] = {(int)(ecs->health[i].hp * HP_UNIT), 0, 0, (uint32_t)i};
		velocities[i] = ecs->velocity[i].v;
	}
	crowd->buffers[BUF_POSITION] = make_buffer(count * sizeof(glm::vec2), ecs->position);
	crowd->buffers[BUF_VELOCITY] = make_buffer(count * sizeof(glm::vec2), velocities.data());
	crowd->buffers[BUF_ANIM] = make_buffer(count * sizeof(glm::vec4), anims.data());
	crowd->buffers[BUF_CHASE] = make_buffer(count * sizeof(t_gpu_chase), chases.data());
	crowd->buffers[BUF_HEALTH] = make_buffer(count * sizeof(t_gpu_health), healths.data());
}

static void	make_events(t_gpu_crowd *crowd)
{
	const GLbitfield flags = GL_MAP_READ_BIT | GL_MAP_PERSISTENT_BIT | GL_MAP_COHERENT_BIT;

	glCreateBuffers(GPU_CROWD_DELAY, crowd->back);
	for (int i = 0; i < GPU_CROWD_DELAY; i++)
	{
		glNamedBufferStorage(crowd->back[i], sizeof(t_gpu_events), NULL, flags | GL_CLIENT_STORAGE_BIT);
		crowd->back_map[i] = (const t_gpu_events *)glMapNamedBufferRange(crowd->back[i], 0, sizeof(t_gpu_events), flags);
	}
}

static void	load_shaders(t_gpu_crowd *crowd)
{
	const std::string tiles = "#define USE_TILES\n";
	const std::string each = "#define EACH " + std::to_string(SUM_EACH) + "u\n";

	crowd->walk = load_compute("walk.glsl", tiles);
	crowd->clear = load_compute("grid_clear.glsl");
	crowd->count = load_compute("grid_count.glsl");
	crowd->sum_up = load_compute("grid_sum.glsl", each + "#define SUM_UP\n");
	crowd->sum_top = load_compute("grid_sum.glsl", each + "#define SUM_TOP\n");
	crowd->sum_down = load_compute("grid_sum.glsl", each + "#define SUM_DOWN\n");
	crowd->scatter = load_compute("grid_scatter.glsl");
	crowd->push = load_compute("push.glsl", tiles);
	crowd->leave = load_compute("leave_grid.glsl");
	crowd->leave_sort = load_compute("leave_grid.glsl", "#define NO_BLAST\n");
	crowd->bullet = load_compute("bullet.glsl", tiles + "#define USE_EVENTS\n"
		+ (crowd->settings.bullets_in_order ? "#define IN_ORDER\n" : ""));
	crowd->finish = load_compute("finish.glsl", "#define USE_EVENTS\n");
	crowd->spawn = load_compute("spawn.glsl");
}

void	gpu_crowd_create(t_gpu_crowd *crowd, const t_ecs *ecs, int count, const std::vector<t_tile_rows> &land, int land_half,
			const t_gpu_crowd_settings &settings)
{
	const int side = 2 * land_half * TILES_SIZE;

	*crowd = t_gpu_crowd();
	crowd->settings = settings;
	crowd->tick.count = count;
	crowd->tick.land_chunks = 2 * land_half;
	crowd->tick.land_corner = -land_half * TILES_SIZE;
	crowd->tick.cells_side = side;
	crowd->tick.relax = settings.relax;
	crowd->tick.average = settings.average;
	crowd->tick.walker_speed = ecs->settings.walker_speed;
	crowd->tick.walker_hp = (int)(ecs->settings.walker_health * HP_UNIT);
	crowd->tick.bullet_slots = GPU_CROWD_MAX_BULLETS;
	/* one more cell: where the last one ends. Then each level is full: the shader has no side to check */
	crowd->tops = side * side / (SUM_EACH * SUM_EACH) + 1;
	crowd->cells = crowd->tops * SUM_EACH * SUM_EACH;

	const std::vector<t_gpu_bullet> bullets(GPU_CROWD_MAX_BULLETS, {glm::vec2(0), glm::vec2(0), -1, 0, {}, 0, 0, {}});
	make_walkers(crowd, ecs, count);
	crowd->buffers[BUF_POSE] = make_buffer(count * sizeof(t_gpu_pose), NULL);
	crowd->buffers[BUF_POSE_LAST] = make_buffer(count * sizeof(t_gpu_pose), NULL);
	crowd->buffers[BUF_TILES] = make_buffer(land.size() * sizeof(t_tile_rows), land.data());
	crowd->buffers[BUF_FLOW] = make_buffer(FLOW_SIDE * FLOW_SIDE * sizeof(uint32_t), NULL);
	crowd->buffers[BUF_CELLS] = make_buffer(crowd->cells * sizeof(uint32_t), NULL);
	crowd->buffers[BUF_BODIES] = make_buffer(count * sizeof(t_gpu_body), NULL);
	crowd->buffers[BUF_BODIES_OUT] = make_buffer(count * sizeof(t_gpu_body), NULL);
	crowd->buffers[BUF_BODY_VELOCITY] = make_buffer(count * sizeof(glm::vec2), NULL);
	crowd->buffers[BUF_BULLETS] = make_buffer(sizeof(t_gpu_bullet) * bullets.size(), bullets.data());
	crowd->buffers[BUF_EVENTS] = make_buffer(sizeof(t_gpu_events), NULL);
	crowd->buffers[BUF_FREE] = make_buffer(count * sizeof(uint32_t), NULL);
	crowd->uniforms = make_buffer(sizeof(t_gpu_tick), NULL);
	crowd->sums[0] = make_buffer(crowd->tops * SUM_EACH * sizeof(uint32_t), NULL);
	crowd->sums[1] = make_buffer(crowd->tops * sizeof(uint32_t), NULL);
	make_events(crowd);
	/* not GL_TIMESTAMP: Mesa d3d12 gives it in steps of 137 seconds, see docs/gpu.md */
	glCreateQueries(GL_TIME_ELAPSED, (GPU_CROWD_DELAY + 1) * PASS_COUNT, &crowd->queries[0][0]);
	load_shaders(crowd);
}

void	gpu_crowd_free(t_gpu_crowd *crowd)
{
	const GLuint programs[] = {crowd->walk, crowd->clear, crowd->count, crowd->sum_up, crowd->sum_top, crowd->sum_down,
		crowd->scatter, crowd->push, crowd->leave, crowd->leave_sort, crowd->bullet, crowd->finish, crowd->spawn};

	glFinish();
	for (GLuint program : programs)
		glDeleteProgram(program);
	for (GLsync ready : crowd->back_ready)
		glDeleteSync(ready);
	glDeleteQueries((GPU_CROWD_DELAY + 1) * PASS_COUNT, &crowd->queries[0][0]);
	glDeleteBuffers(GPU_CROWD_DELAY, crowd->back);
	glDeleteBuffers(BUF_COUNT, crowd->buffers);
	glDeleteBuffers(1, &crowd->uniforms);
	glDeleteBuffers(2, crowd->sums);
}

/*** What the CPU sends ***/

void	gpu_crowd_send_chunk(t_gpu_crowd *crowd, int index, const t_tile_rows *rows)
{
	glNamedBufferSubData(crowd->buffers[BUF_TILES], index * sizeof(t_tile_rows), sizeof(t_tile_rows), rows);
}

/* Only the used square, one number for each block */
void	gpu_crowd_send_flow(t_gpu_crowd *crowd, const t_flow *flow)
{
	static std::vector<uint32_t> packed;

	packed.resize(flow->side * flow->side);
	for (int x = 0; x < flow->side; x++)
		for (int y = 0; y < flow->side; y++)
		{
			const int from = x * FLOW_SIDE + y;
			packed[x * flow->side + y] = (uint32_t)std::min(flow->cost[from], 0xfffffff) << 4 | flow->arrow[from];
		}
	glNamedBufferSubData(crowd->buffers[BUF_FLOW], 0, packed.size() * sizeof(uint32_t), packed.data());
	crowd->tick.flow_side = flow->side;
	crowd->tick.flow_corner = flow->corner;
}

static void	send_bullets(t_gpu_crowd *crowd, const std::vector<t_gpu_bullet> &bullets)
{
	/* the oldest slots are free again: a bullet lives less than a second */
	for (const t_gpu_bullet &bullet : bullets)
	{
		glNamedBufferSubData(crowd->buffers[BUF_BULLETS], crowd->next_bullet * sizeof(bullet), sizeof(bullet), &bullet);
		crowd->next_bullet = (crowd->next_bullet + 1) % GPU_CROWD_MAX_BULLETS;
	}
}

static void	send_tick(t_gpu_crowd *crowd, const t_gpu_crowd_orders *orders)
{
	t_gpu_tick *tick = &crowd->tick;

	tick->player = orders->player;
	tick->spawn_count = orders->spawn;
	tick->spawn_first = crowd->spawned;
	tick->spawn_radius = orders->spawn_radius;
	tick->blast_count = std::min((int)orders->blasts.size(), GPU_CROWD_MAX_BLASTS);
	for (int i = 0; i < tick->blast_count; i++)
	{
		const t_explosion *from = &orders->blasts[i];
		tick->blasts[i] = {from->pos, from->blast.radius, from->blast.length > 0 ? from->blast.length + 0.5f : 0,
			blast_half_width(&from->blast), from->push, orders->damage, 0};
	}
	crowd->spawned += orders->spawn;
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

static void	sort_in_cells(t_gpu_crowd *crowd, int slot = -1)
{
	run(crowd->clear, crowd->cells, 256);
	run(crowd->count, crowd->tick.count, 128);
	start_pass(crowd, slot, PASS_SUM_CELLS);
	sum_cells(crowd);
	start_pass(crowd, slot, PASS_SCATTER);
	run(crowd->scatter, crowd->tick.count, 128);
	swap_buffers(crowd, BUF_BODIES, BUF_BODIES_OUT);
}

void	gpu_crowd_tick(t_gpu_crowd *crowd, const t_gpu_crowd_orders *orders)
{
	const int	count = crowd->tick.count;
	const int	timers = crowd->tick.tick % (GPU_CROWD_DELAY + 1);
	const int	back = crowd->tick.tick % GPU_CROWD_DELAY;

	read_timers(crowd, timers);
	read_events(crowd, back);
	send_tick(crowd, orders);
	send_bullets(crowd, orders->bullets);
	swap_buffers(crowd, BUF_POSE, BUF_POSE_LAST);
	bind_buffers(crowd);

	start_pass(crowd, timers, PASS_SPAWN);
	if (orders->spawn > 0)
		run(crowd->spawn, orders->spawn, 64);
	start_pass(crowd, timers, PASS_WALK);
	run(crowd->walk, count, 128);
	start_pass(crowd, timers, PASS_COUNT_CELLS);
	sort_in_cells(crowd, timers);
	start_pass(crowd, timers, PASS_PUSH);
	for (int i = 0; i < crowd->settings.push_passes; i++)
	{
		if (i > 0 && crowd->settings.grid_each_pass)
		{
			run(crowd->leave_sort, count, 128);
			sort_in_cells(crowd);
		}
		run(crowd->push, count, 128);
		swap_buffers(crowd, BUF_BODIES, BUF_BODIES_OUT);
	}
	start_pass(crowd, timers, PASS_LEAVE);
	run(crowd->leave, count, 128);
	start_pass(crowd, timers, PASS_BULLET);
	if (crowd->settings.bullets_in_order)
		run(crowd->bullet, 1, 1);
	else
		run(crowd->bullet, GPU_CROWD_MAX_BULLETS, 16);
	start_pass(crowd, timers, PASS_FINISH);
	run(crowd->finish, count, 128);
	start_pass(crowd, timers, PASS_EVENTS);
	send_events_back(crowd, back);
	start_pass(crowd, timers, PASS_COUNT);
	crowd->queried[timers] = crowd->settings.timers;
	crowd->tick.tick++;
}
