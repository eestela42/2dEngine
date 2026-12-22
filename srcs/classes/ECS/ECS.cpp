#include <classes/ECS/ECS.hpp>
#include <classes/ECS/Systems.hpp>
#include <classes/Profiler.hpp>

#include <cmath>
#include <thread>

/*** Life of the ECS ***/

t_ecs	*ecs_create(t_terrain terrain)
{
	t_ecs *ecs = new t_ecs();	// () : everything starts at 0

	ecs->terrain = terrain;
	ecs->random = 2463534242u;
	ecs->snapshot.time = std::chrono::steady_clock::now();
	return ecs;
}

void	ecs_free(t_ecs *ecs)
{
	delete ecs;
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
	ecs->mask[id] = mask;
	ecs->dead[id] = false;
	ecs->position[id] = pos;
	ecs->velocity[id] = t_velocity();
	ecs->rotation[id] = t_rotation();
	ecs->collider[id] = t_collider();
	ecs->chase[id] = t_chase();
	ecs->health[id] = t_health();
	ecs->bomb[id] = t_bomb();
	ecs->lifetime[id] = t_lifetime();
	ecs->render[id] = t_render();
	ecs->render[id].scale = 1;
	ecs->prev_pose[id] = ecs_pose(ecs, id);
	return id;
}

/* count walkers at random in a disc around pos, from ecs->random */
void	ecs_spawn_walkers(t_ecs *ecs, int count, glm::vec2 pos, float radius)
{
	for (int i = 0; i < count; i++)
	{
		const float angle = ecs_random(ecs, 0, 2 * (float)M_PI);
		const float dist = radius * sqrtf(ecs_random(ecs, 0.1f, 1));
		ecs_spawn_walker(ecs, pos + dist * glm::vec2(cosf(angle), sinf(angle)));
	}
}

int	ecs_spawn_walker(t_ecs *ecs, glm::vec2 pos)
{
	int id = ecs_spawn(ecs, COMP_POSITION | COMP_VELOCITY | COMP_ROTATION | COMP_COLLIDER
		| COMP_PUSH | COMP_CHASE | COMP_HEALTH | COMP_RENDER, pos);
	if (id < 0)
		return -1;

	ecs->rotation[id].yaw = ecs_random(ecs, -(float)M_PI, (float)M_PI);
	ecs->rotation[id].target = ecs->rotation[id].yaw;
	ecs->rotation[id].turn_speed = 8;
	ecs->collider[id].radius = 0.35f;
	ecs->chase[id].speed = ecs_random(ecs, 2.5f, 4.0f);
	ecs->health[id].hp = 100;
	ecs->render[id].model = MODEL_WALKER;
	ecs->render[id].phase = ecs_random(ecs, 0, 6);
	ecs->prev_pose[id] = ecs_pose(ecs, id);
	return id;
}

int	ecs_spawn_bomb(t_ecs *ecs, glm::vec2 pos, glm::vec2 velocity)
{
	int id = ecs_spawn(ecs, COMP_POSITION | COMP_VELOCITY | COMP_ROTATION | COMP_COLLIDER
		| COMP_PUSH | COMP_BOMB | COMP_RENDER, pos);
	if (id < 0)
		return -1;

	ecs->velocity[id].v = velocity;
	ecs->velocity[id].drag = 2.5f;
	ecs->collider[id].radius = 0.2f;
	ecs->bomb[id].fuse = 2;
	ecs->bomb[id].radius = 3.5f;
	ecs->render[id].model = MODEL_BOMB;
	ecs->prev_pose[id] = ecs_pose(ecs, id);
	return id;
}

/* only the picture of the explosion */
int	ecs_spawn_blast(t_ecs *ecs, glm::vec2 pos, float radius)
{
	int id = ecs_spawn(ecs, COMP_POSITION | COMP_LIFETIME | COMP_RENDER, pos);
	if (id < 0)
		return -1;

	ecs->lifetime[id].left = ecs->lifetime[id].total = 0.5f;
	ecs->rotation[id].yaw = ecs_random(ecs, 0, 6);
	ecs->render[id].model = MODEL_BLAST;
	ecs->render[id].scale = radius;
	ecs->prev_pose[id] = ecs_pose(ecs, id);
	return id;
}

/* The slot is freed at the end of the tick, so ids stay valid inside a system. */
void	ecs_kill(t_ecs *ecs, int id)
{
	ecs->dead[id] = true;
}

bool	ecs_has(const t_ecs *ecs, int id, uint32_t mask)
{
	return !ecs->dead[id] && (ecs->mask[id] & mask) == mask;
}

int	ecs_count(const t_ecs *ecs, uint32_t mask)
{
	int count = 0;

	for (int id = 0; id < ecs->end; id++)
		count += ecs_has(ecs, id, mask);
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

/* Everything the renderer needs to draw an entity right now */
t_pose	ecs_pose(const t_ecs *ecs, int id)
{
	const t_render		*render = &ecs->render[id];
	const t_lifetime	*lifetime = &ecs->lifetime[id];
	t_pose				pose = t_pose();

	pose.pos = ecs->position[id];
	pose.yaw = ecs->rotation[id].yaw;
	pose.phase = render->phase;
	pose.swing = render->swing;
	pose.scale = render->scale;
	const float age = lifetime->total > 0 ? 1 - lifetime->left / lifetime->total : 0;

	if (render->model == MODEL_WALKER)
	{
		pose.flash = ecs->health[id].hurt_time > 0 ? 1 : 0;
		pose.tilt = glm::min(age * 2, 1.0f) * (float)M_PI_2;	// falls, then dissolves
		pose.fade = glm::max(age * 2 - 1, 0.0f);
	}
	else if (render->model == MODEL_BOMB)
	{
		/* swells and blinks, faster and faster */
		const float burnt = 1 / (0.25f + glm::max(ecs->bomb[id].fuse, 0.0f));
		const float pulse = 0.5f + 0.5f * sinf(burnt * 12);
		pose.scale = render->scale * (1 + 0.25f * pulse);
		pose.flash = pulse * 0.8f;
	}
	else if (render->model == MODEL_BLAST)
	{
		pose.scale = render->scale * sqrtf(age);
		pose.fade = age * age;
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
		ecs_spawn_bomb(ecs, command->pos, command->dir);
		break;
	case CMD_CLEAR:
		for (int id = 0; id < ecs->end; id++)
			if (ecs->mask[id])
				ecs_kill(ecs, id);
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

static void	run_system(t_ecs *ecs, const t_system *system)
{
	int count = 0;

	for (int id = 0; id < ecs->end; id++)
		if (ecs_has(ecs, id, system->mask))
			ecs->ids[count++] = id;
	system->run(ecs, ecs->ids, count);
}

static void	remove_dead(t_ecs *ecs)
{
	for (int id = 0; id < ecs->end; id++)
	{
		if (!ecs->dead[id])
			continue;
		ecs->dead[id] = false;
		ecs->mask[id] = 0;
		ecs->free_ids[ecs->free_count++] = id;
	}
}

static void	write_snapshot(t_ecs *ecs)
{
	t_snapshot *snapshot = &ecs->snapshot;

	ecs->mutex.lock();
	snapshot->count = 0;
	for (int id = 0; id < ecs->end; id++)
	{
		if (!ecs_has(ecs, id, COMP_POSITION | COMP_RENDER))
			continue;
		const int i = snapshot->count++;
		snapshot->model[i] = ecs->render[id].model;
		snapshot->prev[i] = ecs->prev_pose[id];
		snapshot->curr[i] = ecs_pose(ecs, id);
	}
	snapshot->time = std::chrono::steady_clock::now();
	ecs->mutex.unlock();
}

void	ecs_tick(t_ecs *ecs)
{
	for (int id = 0; id < ecs->end; id++)
		if (ecs->mask[id])
			ecs->prev_pose[id] = ecs_pose(ecs, id);

	read_input(ecs);
	for (int i = 0; i < g_system_count; i++)
	{
#if PROFILER_ON
		Profiler::StartTracking(g_systems[i].name);
#endif
		run_system(ecs, &g_systems[i]);
#if PROFILER_ON
		Profiler::StopTracking(g_systems[i].name);
#endif
	}
	remove_dead(ecs);
	write_snapshot(ecs);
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

bool	ecs_send(t_ecs *ecs, t_command command)
{
	bool ok;

	ecs->mutex.lock();
	ok = ecs->command_count < ECS_MAX_COMMANDS;
	if (ok)
		ecs->commands[ecs->command_count++] = command;
	ecs->mutex.unlock();
	return ok;
}

float	ecs_read_snapshot(t_ecs *ecs, t_snapshot *out)
{
	const t_snapshot *in = &ecs->snapshot;

	ecs->mutex.lock();
	out->count = in->count;
	out->time = in->time;
	std::copy(in->model, in->model + in->count, out->model);
	std::copy(in->prev, in->prev + in->count, out->prev);
	std::copy(in->curr, in->curr + in->count, out->curr);
	ecs->mutex.unlock();

	const std::chrono::duration<float> age = std::chrono::steady_clock::now() - out->time;
	return glm::clamp(age.count() / ECS_DT, 0.0f, 1.0f);
}
