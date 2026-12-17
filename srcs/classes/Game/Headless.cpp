#include <classes/Game/Headless.hpp>
#include <classes/Game/Camera.hpp>
#include <classes/Game/Player.hpp>
#include <classes/World/ChunkInstanciator.hpp>
#include <classes/ECS/ECS.hpp>

#include <chrono>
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

/* Run in a square, an explosion every second */
static void	play(Player *player, int frame)
{
	const int		keys[4] = {KEY_MOVE_FORWARD, KEY_MOVE_RIGHTWARD, KEY_MOVE_BACKWARD, KEY_MOVE_LEFTWARD};
	unsigned char	state[KEY_LAST + 1] = {0};
	InputFrame		input = {state, 0, 0, 0, 0};

	state[keys[frame / (2 * HEADLESS_FPS) % 4]] = KEY_HOLD;
	state[KEY_SPRINT] = KEY_HOLD;
	if (frame % HEADLESS_FPS == HEADLESS_FPS / 2)
		state[KEY_DELETE_MORE_BLOCK] = KEY_PRESS;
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
	t_headless					h = t_headless();
	Camera						camera(NULL);
	Player						player(NULL, camera);
	std::vector<unsigned char>	*entity_pos = NULL;
	std::mutex					entity_pos_mutex;

	ChunkInstanciator *chunks = new ChunkInstanciator(HEADLESS_DISTANCE,
		player.GetPosition(), player.GetPositionMutex(),
		h.add, h.add_mutex, h.remove, h.remove_mutex,
		h.stop, h.stop_mutex, h.break_block, h.display_distance);
	player.SetupChunks(chunks->getTabChunks(), chunks->getTabChunks_mutex());

	ECS ecs(chunks->getTabChunks(), chunks->getTabChunks_mutex(),
		player.GetPosition(), player.GetPositionMutex(),
		h.stop, h.stop_mutex, &entity_pos, entity_pos_mutex);
	for (int i = 0; i < HEADLESS_ENTITIES; i++)
		ecs.addEntity(std::rand() % 100 - 50, std::rand() % 100 - 50, 0);
	ecs.setupSystems();

	std::thread	chunk_thread(&ChunkInstanciator::update, chunks);
	std::thread	ecs_thread(&ECS::update, &ecs);

	const int frames = (int)(seconds * HEADLESS_FPS);
	for (int frame = 0; frame < frames; frame++)
	{
		play(&player, frame);
		press_buttons(chunks, frame);
		take_meshes(&h);
		std::this_thread::sleep_for(std::chrono::microseconds(1000000 / HEADLESS_FPS));
	}

	h.stop_mutex.lock();
	h.stop = true;
	h.stop_mutex.unlock();
	ecs_thread.join();
	chunk_thread.join();
	delete chunks;
	take_meshes(&h);

	const bool ok = h.meshes > 0 && h.bad_meshes == 0;
	printf("headless: %d frames, %d meshes (%d bad), %d removed : %s\n",
		frames, h.meshes, h.bad_meshes, h.removed, ok ? "OK" : "FAILED");
	return ok ? 0 : 1;
}
