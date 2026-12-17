#include <classes/Game/Headless.hpp>
#include <classes/Game/Camera.hpp>
#include <classes/Game/Player.hpp>
#include <classes/World/ChunkInstanciator.hpp>
#include <classes/ECS/ECS.hpp>
#include <classes/ECS/Terrain.hpp>

#include <chrono>
#include <cmath>
#include <cstdio>
#include <thread>

#define HEADLESS_FPS		60
#define HEADLESS_DISTANCE	8
#define HEADLESS_ENTITIES	100

typedef struct s_headless
{
	/* shared with the chunk thread, same role as in Game */
	std::deque<info_VAO*>				add;
	std::mutex							add_mutex;
	std::deque<vao_delete_operation>	remove;
	std::mutex							remove_mutex;
	bool								stop;
	std::mutex							stop_mutex;
	bool								break_block;
	int									display_distance;

	int									meshes;
	int									bad_meshes;
	int									removed;

	t_snapshot							snapshot;
	int									bad_entities;
	int									blasts;			// frames where an explosion is visible
}	t_headless;

/* A mesh that would make the GPU read outside of its buffers */
static bool	mesh_is_bad(const info_VAO *info)
{
	const size_t count = info->vertices.size() / sizeof(Vertex_texture);

	if (info->vertices.size() % sizeof(Vertex_texture) != 0 || info->indices.size() % 3 != 0)
		return true;
	for (size_t i = 0; i < info->indices.size(); i++)
		if (info->indices[i] >= count)
			return true;
	return false;
}

/* Takes the place of Game::manageVAO */
static void	take_meshes(t_headless *h)
{
	std::deque<info_VAO*> add;

	h->add_mutex.lock();
	add.swap(h->add);
	h->add_mutex.unlock();
	for (info_VAO *info : add)
	{
		h->meshes++;
		h->bad_meshes += mesh_is_bad(info);
		delete info;
	}

	h->remove_mutex.lock();
	h->removed += (int)h->remove.size();
	h->remove.clear();
	h->remove_mutex.unlock();
}

/* Takes the place of the entity rendering */
static void	check_entities(t_headless *h, t_ecs *ecs)
{
	const float blend = ecs_read_snapshot(ecs, &h->snapshot);

	h->bad_entities += !(blend >= 0 && blend <= 1);
	for (int i = 0; i < h->snapshot.count; i++)
	{
		const t_pose *pose = &h->snapshot.curr[i];
		h->blasts += h->snapshot.model[i] == MODEL_BLAST;
		h->bad_entities += !std::isfinite(pose->pos.x + pose->pos.y + pose->yaw);
	}
}

/* Run in a square, an explosion and a bomb every second */
static void	play(Player *player, int frame)
{
	const int		keys[4] = {KEY_MOVE_FORWARD, KEY_MOVE_RIGHTWARD, KEY_MOVE_BACKWARD, KEY_MOVE_LEFTWARD};
	unsigned char	state[KEY_LAST + 1] = {0};
	InputFrame		input = {state, 0, 0, 0, 0};

	state[keys[frame / (2 * HEADLESS_FPS) % 4]] = KEY_HOLD;
	state[KEY_SPRINT] = KEY_HOLD;
	if (frame % HEADLESS_FPS == HEADLESS_FPS / 2)
		state[KEY_DELETE_MORE_BLOCK] = KEY_PRESS;
	if (frame % HEADLESS_FPS == 0)
		state[KEY_BOMB] = KEY_PRESS;
	player->SendInput(input);
}

/* What the buttons of the UI do, while the threads are running */
static void	press_buttons(ChunkInstanciator *chunks, int frame)
{
	const int step = frame % (4 * HEADLESS_FPS);

	if (step == 1 * HEADLESS_FPS)
		chunks->unloadAllChunks();
	if (step == 2 * HEADLESS_FPS)
		chunks->changeSeed(frame);
	if (step == 3 * HEADLESS_FPS)
		chunks->changeRenderDistance(HEADLESS_DISTANCE + frame / HEADLESS_FPS % 2 - 1);
}

int	headless_run(float seconds)
{
	t_headless					*state = new t_headless();	// too big for the stack
	t_headless					&h = *state;
	Camera						camera(NULL);
	Player						player(NULL, camera);

	ChunkInstanciator *chunks = new ChunkInstanciator(HEADLESS_DISTANCE,
		player.GetPosition(), player.GetPositionMutex(),
		h.add, h.add_mutex, h.remove, h.remove_mutex,
		h.stop, h.stop_mutex, h.break_block, h.display_distance);
	player.SetupChunks(chunks->getTabChunks(), chunks->getTabChunks_mutex());

	t_chunk_map	map = {&chunks->getTabChunks(), &chunks->getTabChunks_mutex()};
	t_ecs		*ecs = ecs_create(terrain_from_chunks(&map));
	t_command	walkers = {CMD_WALKERS, HEADLESS_ENTITIES, glm::vec2(0), glm::vec2(0), 50};
	ecs_send(ecs, walkers);

	player.SetupECS(ecs);

	std::thread	chunk_thread(&ChunkInstanciator::update, chunks);
	std::thread	ecs_thread(ecs_run, ecs);

	const int frames = (int)(seconds * HEADLESS_FPS);
	for (int frame = 0; frame < frames; frame++)
	{
		play(&player, frame);
		press_buttons(chunks, frame);
		take_meshes(&h);
		const glm::vec3 position = player.GetPosition();	// only this thread writes it
		ecs_set_player(ecs, glm::vec2(position.x, position.z));
		check_entities(&h, ecs);
		std::this_thread::sleep_for(std::chrono::microseconds(1000000 / HEADLESS_FPS));
	}

	h.stop_mutex.lock();
	h.stop = true;
	h.stop_mutex.unlock();
	ecs_stop(ecs);
	ecs_thread.join();
	chunk_thread.join();
	ecs_free(ecs);
	delete chunks;
	take_meshes(&h);

	const bool ok = h.meshes > 0 && h.bad_meshes == 0
		&& (h.blasts > 0 || seconds < 4) && h.bad_entities == 0;
	printf("headless: %d frames, %d meshes (%d bad), %d removed, %d entities (%d bad), %d blast frames : %s\n",
		frames, h.meshes, h.bad_meshes, h.removed, h.snapshot.count, h.bad_entities, h.blasts, ok ? "OK" : "FAILED");
	delete state;
	return ok ? 0 : 1;
}
