#include <classes/ECS/ECS.hpp>
#include <classes/ECS/Systems.hpp>
#include <classes/Profiler.hpp>

#include <algorithm>
#include <cmath>
#include <thread>
#include <utility>

static t_pose	get_pose(const t_ecs *ecs, int id);

/*** Life of the ECS ***/

t_ecs	*ecs_create(t_terrain terrain)
{
	t_ecs *ecs = new t_ecs();	// () : everything starts at 0

	tiles_init(&ecs->tiles, terrain);
	ecs->random = 2463534242u;
	ecs->write_slot = 0;
	ecs->ready_slot = 1;
	ecs->read_slot = 2;
	return ecs;
}

void	ecs_free(t_ecs *ecs)
{
	workers_stop(&ecs->workers);
	delete ecs;
}

/* The cells are only cleaned where there was something */
void	bursts_forget(t_ecs *ecs)
{
	for (const t_burst &burst : ecs->bursts)
		ecs->burst_cells[burst_cell(glm::ivec2(glm::floor(burst.pos / (float)BURST_CELL)))] = -1;
	ecs->bursts.clear();
}

void	ecs_set_driver(t_ecs *ecs, const t_driver *driver)
{
	ecs->driver = driver;
	bursts_forget(ecs);
	ECS_EACH(ecs, id, 0)
		if (ecs->mask[id] & (COMP_CHASE | COMP_BULLET | COMP_SPIT))
			ecs->mask[id] = 0;
	/* the systems go through all the used ids: only keep the ones that are needed */
	while (ecs->end > 0 && !ecs->mask[ecs->end - 1])
		ecs->end--;
	ecs->free_count = 0;
	for (int id = ecs->end - 1; id >= 0; id--)
		if (!ecs->mask[id])
			ecs->free_ids[ecs->free_count++] = id;
}

/*** Entities ***/

int	ecs_spawn(t_ecs *ecs, uint32_t mask, glm::vec2 pos)
{
	int id;

	if (ecs->free_count > 0)
		id = ecs->free_ids[--ecs->free_count];
	else if (ecs->end < ECS_MAX_ENTITIES)
		id = ecs->end++;
	else
		return -1;

	/* the slot may come from a removed entity : reset every component */
	ecs->mask[id] = mask | COMP_NEW;
	ecs->birth[id] = ++ecs->births;
	ecs->position[id] = pos;
	ecs->velocity[id] = t_velocity();
	ecs->rotation[id] = t_rotation();
	ecs->collider[id] = t_collider();
	ecs->chase[id] = t_chase();
	ecs->health[id] = t_health();
	ecs->bomb[id] = t_bomb();
	ecs->bullet[id] = t_bullet();
	ecs->render[id] = t_render();
	ecs->render[id].scale = 1;
	ecs->last_pose[id] = get_pose(ecs, id);
	return id;
}

/* count walkers at random in a disc around pos, from ecs->random */
void	ecs_spawn_walkers(t_ecs *ecs, int count, glm::vec2 pos, float radius)
{
	if (ecs->driver)
		return ecs->driver->add_walkers(ecs->driver->ctx, count, pos, radius);
	for (int i = 0; i < count; i++)
	{
		const float angle = ecs_random(ecs, 0, 2 * (float)M_PI);
		const float dist = radius * sqrtf(ecs_random(ecs, 0.1f, 1));
		ecs_spawn_walker(ecs, pos + dist * glm::vec2(cosf(angle), sinf(angle)));
	}
}

const t_walker_kind	g_walker_kinds[KIND_COUNT] = {
	{0.28f, 1.7f, 0.5f},
	{0.45f, 0.6f, 5},
	{0.9f, 0.45f, 40},
	{WALKER_RADIUS, 1, 1}
};

float	walker_kind_dice(const t_ecs_settings *settings, int kind)
{
	const int shares[] = {settings->walker_runners, settings->walker_brutes, settings->walker_giants};
	int			sum = 0;

	if (kind == KIND_WALKER)
		return 100;
	for (int i = 0; i <= kind; i++)
		sum += shares[i];
	return sum;
}

float	walker_full_health(const t_ecs_settings *settings, float radius)
{
	for (const t_walker_kind &kind : g_walker_kinds)
		if (kind.radius == radius)
			return kind.health * settings->walker_health;
	return settings->walker_health;
}

/* No random number is used when there is only one kind */
static const t_walker_kind	*choose_kind(t_ecs *ecs)
{
	const t_ecs_settings	*settings = &ecs->settings;
	const float				dice = walker_kind_dice(settings, KIND_GIANT) > 0 ? ecs_random(ecs, 0, 100) : 100;
	int						kind = 0;

	while (kind < KIND_WALKER && dice >= walker_kind_dice(settings, kind))
		kind++;
	return &g_walker_kinds[kind];
}

int	ecs_spawn_walker(t_ecs *ecs, glm::vec2 pos)
{
	if (ecs->driver)
	{
		ecs->driver->add_walkers(ecs->driver->ctx, 1, pos, 0);
		return -1;				// it has no id here
	}
	int id = ecs_spawn(ecs, COMP_POSITION | COMP_VELOCITY | COMP_ROTATION | COMP_COLLIDER
		| COMP_PUSH | COMP_CHASE | COMP_HEALTH | COMP_RENDER, pos);
	if (id < 0)
		return -1;

	const t_walker_kind *kind = choose_kind(ecs);
	if (kind == &g_walker_kinds[KIND_GIANT])
		ecs->crowd.reach = 2;
	ecs->rotation[id].yaw = ecs_random(ecs, -(float)M_PI, (float)M_PI);
	ecs->rotation[id].target = ecs->rotation[id].yaw;
	ecs->rotation[id].turn_speed = 8;
	ecs->collider[id].radius = kind->radius;
	ecs->chase[id].speed = kind->speed * ecs_random(ecs, ecs->settings.walker_speed.x, ecs->settings.walker_speed.y);
	ecs->health[id].hp = kind->health * ecs->settings.walker_health;
	ecs->render[id].model = MODEL_WALKER;
	ecs->render[id].scale = kind->radius / WALKER_RADIUS;
	ecs->render[id].phase = ecs_random(ecs, 0, 6);
	if (ecs->settings.rise_time > 0)			// not all together
		ecs->chase[id].stuck_time = -ecs->settings.rise_time * ecs_random(ecs, 1, 2);
	ecs->last_pose[id] = get_pose(ecs, id);
	return id;
}

/* no velocity, no push: nothing moves it */
int	ecs_spawn_bomb(t_ecs *ecs, glm::vec2 pos)
{
	int id = ecs_spawn(ecs, COMP_POSITION | COMP_BOMB | COMP_RENDER, pos);
	if (id < 0)
		return -1;

	ecs->bomb[id].fuse = ecs->settings.bomb_fuse;
	ecs->bomb[id].blast = ecs->settings.bomb_blast;
	ecs->rotation[id].yaw = ecs_random(ecs, -(float)M_PI, (float)M_PI);
	ecs->render[id].model = MODEL_BOMB;
	ecs->last_pose[id] = get_pose(ecs, id);
	return id;
}

void	ecs_spawn_spit(t_ecs *ecs, glm::vec2 from, glm::vec2 dir, float way)
{
	const int id = ecs_spawn(ecs, COMP_POSITION | COMP_SPIT | COMP_RENDER, from);

	if (id < 0)
		return;
	ecs->bullet[id].v = dir * SPIT_SPEED;
	ecs->bullet[id].range = ecs->bullet[id].damage = way;
	ecs->rotation[id].yaw = atan2f(dir.x, dir.y);
	ecs->render[id].model = MODEL_SPIT;
	ecs->last_pose[id] = get_pose(ecs, id);
}

void	ecs_spawn_bullets(t_ecs *ecs, const t_shot *shot)
{
	if (ecs->driver)
		return ecs->driver->add_bullets(ecs->driver->ctx, ecs, shot);
	const t_pierce_odds odds = pierce_odds(&shot->pierce);

	for (int i = 0; i < shot->bullets; i++)
	{
		const int id = ecs_spawn(ecs, COMP_POSITION | COMP_BULLET | COMP_RENDER, shot->pos);
		if (id < 0)
			return;

		const float yaw = atan2f(shot->dir.x, shot->dir.y) + ecs_random(ecs, -shot->spread, shot->spread);
		ecs->bullet[id].v = shot->speed * glm::vec2(sinf(yaw), cosf(yaw));
		ecs->bullet[id].range = shot->range;
		ecs->bullet[id].damage = shot->damage;
		ecs->bullet[id].pierce = odds;
		ecs->rotation[id].yaw = yaw;
		ecs->render[id].model = MODEL_BULLET;
		ecs->last_pose[id] = get_pose(ecs, id);
		/* it leaves the gun, and is at its own height one tick later */
		ecs->last_pose[id].pos += glm::vec2(shot->muzzle.x, shot->muzzle.z);
		ecs->last_pose[id].height = shot->muzzle.y;
	}
}

/* The slot is freed at the end of the tick, so ids stay valid inside a system. */
void	ecs_kill(t_ecs *ecs, int id)
{
	if (ecs->mask[id])
		ecs->mask[id] |= COMP_DEAD;
}

int	ecs_count(const t_ecs *ecs, uint32_t mask)
{
	int count = 0;

	ECS_EACH(ecs, id, mask)
		count++;
	return count;
}

/* xorshift, rand() is shared with the chunk thread */
float	ecs_random(t_ecs *ecs, float min, float max)
{
	ecs->random ^= ecs->random << 13;
	ecs->random ^= ecs->random >> 17;
	ecs->random ^= ecs->random << 5;
	return min + (max - min) * (float)(ecs->random % 65536) / 65536.0f;
}

/* A hash of the entity and of the tick */
float	ecs_random_of(const t_ecs *ecs, int id, int salt, float min, float max)
{
	uint32_t h = (uint32_t)id * 374761393u + ecs->tick * 668265263u + (uint32_t)salt * 2246822519u;

	h = (h ^ (h >> 15)) * 2246822519u;
	h = (h ^ (h >> 13)) * 3266489917u;
	h ^= h >> 16;
	return min + (max - min) * (float)(h % 65536) / 65536.0f;
}

/* Everything the renderer needs to draw an entity right now */
static t_pose	get_pose(const t_ecs *ecs, int id)
{
	const t_render		*render = &ecs->render[id];
	t_pose				pose = t_pose();

	pose.pos = ecs->position[id];
	pose.yaw = ecs->rotation[id].yaw;
	pose.phase = render->phase;
	pose.swing = render->swing;
	pose.scale = render->scale;

	if (render->model == MODEL_WALKER)
	{
		pose.flash = ecs->health[id].hurt_time > 0 ? hurt_light(&ecs->settings, ecs->health[id].hurt_time) : ecs->health[id].burn > 0 ? burn_light(ecs->tick, id) : 0;
		pose.raise = ecs->chase[id].stuck_time < 0 ? rise_raise(&ecs->settings, -ecs->chase[id].stuck_time)
			: ecs->chase[id].attack > 0 ? attack_raise(ecs->chase[id].attack)
			: staggers(&ecs->settings, ecs->health[id].hurt_time) ? 0 : -leap_height(leap_tick(&ecs->settings, ecs->tick, id));
		pose.clothes = clothes_of(&ecs->settings, id);
		if (explodes(&ecs->settings, id))
			pose.scale *= exploder_swell(ecs->tick, id);
	}
	else if (render->model == MODEL_BOMB)
	{
		/* swells and blinks, faster and faster */
		const float burnt = 1 / (0.25f + glm::max(ecs->bomb[id].fuse, 0.0f));
		const float pulse = 0.5f + 0.5f * sinf(burnt * 12);
		pose.scale = render->scale * (1 + 0.06f * pulse);
		pose.flash = pulse * 0.8f;
	}
	else if (render->model == MODEL_SPIT && ecs->bullet[id].range < 0)
	{
		pose.flash = PUDDLE_FLASH;
		pose.scale = puddle_scale(-ecs->bullet[id].range);
		pose.swing = 1;				// flat
	}
	else if (render->model == MODEL_SPIT)
	{
		pose.flash = 0.5f;
		pose.height = spit_height(ecs->bullet[id].range, ecs->bullet[id].damage);
	}
	else if (render->model == MODEL_BULLET)
	{
		pose.flash = 0.5f;			// glows in the shadows
		pose.height = BULLET_HEIGHT;
	}
	return pose;
}

/*** Tick ***/

static void	run_command(t_ecs *ecs, const t_command *command)
{
	switch (command->type)
	{
	case CMD_WALKERS:
		ecs_spawn_walkers(ecs, command->count, command->pos, command->radius);
		break;
	case CMD_BOMB:
		ecs_spawn_bomb(ecs, command->pos);
		break;
	case CMD_SHOT:
		ecs_spawn_bullets(ecs, &command->shot);
		break;
	case CMD_SETTINGS:
		ecs->chase_changes += command->settings.chase != ecs->settings.chase
			|| command->settings.flow_radius != ecs->settings.flow_radius;
		ecs->settings = command->settings;
		break;
	case CMD_CHASE:
		ecs->settings.chase = command->count;
		ecs->settings.flow_radius = (int)command->radius;
		ecs->chase_changes++;
		for (int id = 0; id < ecs->end; id++)
			ecs->collider[id].squeeze = 0;
		break;
	case CMD_CLEAR:
		for (int id = 0; id < ecs->end; id++)
			ecs_kill(ecs, id);
		bursts_forget(ecs);
		poison_clear(&ecs->poison);
		if (ecs->driver)
			ecs->driver->clear(ecs->driver->ctx);
		break;
	}
}

static void	read_input(t_ecs *ecs)
{
	t_command	commands[ECS_MAX_COMMANDS];
	int			count;

	ecs->mutex.lock();
	ecs->player = ecs->input_player;
	count = ecs->command_count;
	for (int i = 0; i < count; i++)
		commands[i] = ecs->commands[i];
	ecs->command_count = 0;
	ecs->mutex.unlock();

	for (int i = 0; i < count; i++)
		run_command(ecs, &commands[i]);
}

static void	remove_dead(t_ecs *ecs)
{
	for (int id = 0; id < ecs->end; id++)
	{
		if (!(ecs->mask[id] & COMP_DEAD))
			continue;
		ecs->mask[id] = 0;
		ecs->free_ids[ecs->free_count++] = id;
	}
}

/* First how many each block of entities has, so each one knows where to write. Returns how many in all. */
static int	write_poses(t_ecs *ecs, t_snapshot *snapshot)
{
	const uint32_t	drawn = COMP_POSITION | COMP_RENDER;
	int				first[ECS_MAX_ENTITIES / ECS_GRAIN + 2] = {};
	int				count = 0;

	workers_for(&ecs->workers, ecs->end, ECS_GRAIN, [&](int begin, int end) {
		for (int id = begin; id < end; id++)
			first[begin / ECS_GRAIN] += ecs_has(ecs, id, drawn);
	});
	for (int block = 0; block * ECS_GRAIN < ecs->end; block++)
	{
		const int in_block = first[block];
		first[block] = count;
		count += in_block;
	}
	workers_for(&ecs->workers, ecs->end, ECS_GRAIN, [&](int begin, int end) {
		int i = first[begin / ECS_GRAIN];

		for (int id = begin; id < end; id++)
		{
			if (!ecs_has(ecs, id, drawn))
				continue;
			const t_pose pose = get_pose(ecs, id);
			snapshot->model[i] = ecs->render[id].model;
			snapshot->prev[i] = ecs->last_pose[id];
			snapshot->curr[i] = pose;
			ecs->last_pose[id] = pose;
			i++;
		}
	});
	return count;
}

static void	write_snapshot(t_ecs *ecs)
{
	t_snapshot	*snapshot = &ecs->snapshots[ecs->write_slot];

	snapshot->count = write_poses(ecs, snapshot);
	snapshot->explosion_count = ecs->explosion_count;
	std::copy(ecs->explosions, ecs->explosions + ECS_MAX_EXPLOSIONS, snapshot->explosions);
	snapshot->impact_count = ecs->impact_count;
	std::copy(ecs->impacts, ecs->impacts + ECS_MAX_IMPACTS, snapshot->impacts);
	snapshot->blows = ecs->blows;
	snapshot->spit_hits = ecs->spit_hits;
	snapshot->puddle_hits = ecs->puddle_hits;
	snapshot->burst_hits = ecs->burst_hits;
	snapshot->death_count = ecs->death_count;
	std::copy(ecs->deaths, ecs->deaths + ECS_MAX_DEATHS, snapshot->deaths);
	poison_clouds(&ecs->poison, &snapshot->poison);
	snapshot->time = std::chrono::steady_clock::now();

	std::lock_guard<std::mutex> lock(ecs->mutex);
	std::swap(ecs->write_slot, ecs->ready_slot);
	ecs->ready_is_new = true;
}

static float	us_since(std::chrono::steady_clock::time_point start)
{
	return std::chrono::duration<float, std::micro>(std::chrono::steady_clock::now() - start).count();
}

void	ecs_tick(t_ecs *ecs)
{
	ecs->workers.wanted = ecs->settings.threads;
	ecs->tick++;
	read_input(ecs);
	tiles_refresh(&ecs->tiles);
	for (int i = 0; i < g_system_count; i++)
	{
#if PROFILER_ON
		Profiler::StartTracking(g_systems[i].name);
#endif
		const auto start = std::chrono::steady_clock::now();
		g_systems[i].run(ecs);
		ecs->system_us[i] = us_since(start);
#if PROFILER_ON
		Profiler::StopTracking(g_systems[i].name);
#endif
	}
	if (ecs->driver)
		ecs->driver->tick(ecs->driver->ctx, ecs);
	const auto start = std::chrono::steady_clock::now();
	remove_dead(ecs);
	write_snapshot(ecs);
	ecs->system_us[g_system_count] = us_since(start);
}

void	ecs_run(t_ecs *ecs)
{
	const auto	period = std::chrono::microseconds(1000000 / ECS_TICK_RATE);
	auto		next = std::chrono::steady_clock::now();

	while (!ecs->stop)
	{
		ecs_tick(ecs);
		next += period;
		/* too late : drop the missing ticks instead of running them all at once */
		const auto now = std::chrono::steady_clock::now();
		if (next < now)
			next = now;
		std::this_thread::sleep_until(next);
	}
}

void	ecs_stop(t_ecs *ecs)
{
	ecs->stop = true;
}

/*** Main thread ***/

void	ecs_set_player(t_ecs *ecs, glm::vec2 pos)
{
	ecs->mutex.lock();
	ecs->input_player = pos;
	ecs->mutex.unlock();
}

static bool	send_command(t_ecs *ecs, t_command command)
{
	std::lock_guard<std::mutex> lock(ecs->mutex);

	if (ecs->command_count == ECS_MAX_COMMANDS)
		return false;
	ecs->commands[ecs->command_count++] = command;
	return true;
}

bool	ecs_send_walkers(t_ecs *ecs, int count, glm::vec2 pos, float radius)
{
	return send_command(ecs, {CMD_WALKERS, count, pos, radius, {}});
}

bool	ecs_send_bomb(t_ecs *ecs, glm::vec2 pos)
{
	return send_command(ecs, {CMD_BOMB, 1, pos, 0, {}});
}

bool	ecs_send_shot(t_ecs *ecs, const t_shot *shot)
{
	return send_command(ecs, {CMD_SHOT, 1, shot->pos, 0, *shot});
}

bool	ecs_send_chase(t_ecs *ecs, int chase, int flow_radius)
{
	return send_command(ecs, {CMD_CHASE, chase, glm::vec2(0), (float)flow_radius, {}, {}});
}

bool	ecs_send_settings(t_ecs *ecs, const t_ecs_settings &settings)
{
	t_command command = {CMD_SETTINGS, 0, glm::vec2(0), 0, {}, settings};

	return send_command(ecs, command);
}

bool	ecs_send_clear(t_ecs *ecs)
{
	return send_command(ecs, {CMD_CLEAR, 0, glm::vec2(0), 0, {}, {}});
}

const t_snapshot	*ecs_read_snapshot(t_ecs *ecs, float *blend)
{
	ecs->mutex.lock();
	if (ecs->ready_is_new)
	{
		std::swap(ecs->read_slot, ecs->ready_slot);
		ecs->ready_is_new = false;
	}
	ecs->mutex.unlock();

	const t_snapshot					*snapshot = &ecs->snapshots[ecs->read_slot];
	const std::chrono::duration<float>	age = std::chrono::steady_clock::now() - snapshot->time;
	*blend = glm::clamp(age.count() / ECS_DT, 0.0f, 1.0f);
	return snapshot;
}
