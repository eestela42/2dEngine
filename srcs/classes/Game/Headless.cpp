#include <classes/Game/Headless.hpp>
#include <classes/Game/Camera.hpp>
#include <classes/Game/Player.hpp>
#include <classes/World/ChunkInstanciator.hpp>
#include <classes/ECS/ECS.hpp>

#include <chrono>
#include <csignal>
#include <cstdarg>
#include <cstdio>
#include <ctime>
#include <filesystem>
#include <fstream>
#include <string>
#include <thread>

#define HEADLESS_FPS		60
#define HEADLESS_DISTANCE	8
#define HEADLESS_ENTITIES	100
#define HEADLESS_LOG_DIR	"headless"

typedef std::chrono::steady_clock	t_clock;

/* One file per subject, all in the folder of this run */
typedef struct s_logs
{
	std::string			dir;
	std::ofstream		summary;
	std::ofstream		timeline;
	std::ofstream		chunks;
	std::ofstream		events;
	std::ofstream		entities;
	t_clock::time_point	start;
}	t_logs;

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

	/* positions of the ECS entities, written by the ECS thread */
	std::vector<unsigned char>			*entity_pos;
	std::mutex							entity_pos_mutex;

	int									meshes;
	int									bad_meshes;
	int									removed;
	/* since the last line of timeline.log */
	int									second_meshes;
	int									second_removed;
}	t_headless;

static volatile std::sig_atomic_t	g_interrupted = 0;

static void	on_interrupt(int)
{
	g_interrupted = 1;
}

/* printf into a log file, the line starts with the seconds since the start */
__attribute__((format(printf, 3, 4)))
static void	log_line(t_logs &logs, std::ofstream &file, const char *format, ...)
{
	char	stamp[32];
	char	line[512];
	va_list	args;

	snprintf(stamp, sizeof(stamp), "%9.3f  ",
		std::chrono::duration<double>(t_clock::now() - logs.start).count());
	va_start(args, format);
	vsnprintf(line, sizeof(line), format, args);
	va_end(args);
	file << stamp << line << '\n';
}

/* headless/<date>_<time>/ with its files, and headless/latest pointing to it */
static bool	open_logs(t_logs &logs)
{
	namespace fs = std::filesystem;
	char				name[64];
	const std::time_t	now = std::time(NULL);
	std::error_code		err;

	std::strftime(name, sizeof(name), "%Y-%m-%d_%H-%M-%S", std::localtime(&now));
	std::string run = name;
	for (int i = 2; fs::exists(fs::path(HEADLESS_LOG_DIR) / run); i++)
		run = std::string(name) + "_" + std::to_string(i);
	logs.dir = std::string(HEADLESS_LOG_DIR) + "/" + run;
	if (!fs::create_directories(logs.dir, err))
	{
		fprintf(stderr, "headless: cannot create %s: %s\n", logs.dir.c_str(), err.message().c_str());
		return false;
	}

	/* a file system without links only loses the shortcut */
	const fs::path latest = fs::path(HEADLESS_LOG_DIR) / "latest";
	fs::remove(latest, err);
	fs::create_directory_symlink(run, latest, err);

	logs.summary.open(logs.dir + "/summary.log");
	logs.timeline.open(logs.dir + "/timeline.log");
	logs.chunks.open(logs.dir + "/chunks.log");
	logs.events.open(logs.dir + "/events.log");
	logs.entities.open(logs.dir + "/entities.log");
	if (!logs.summary.is_open() || !logs.timeline.is_open() || !logs.chunks.is_open()
		|| !logs.events.is_open() || !logs.entities.is_open())
	{
		fprintf(stderr, "headless: cannot open the log files in %s\n", logs.dir.c_str());
		return false;
	}
	logs.start = t_clock::now();
	return true;
}

static void	flush_logs(t_logs &logs)
{
	logs.summary.flush();
	logs.timeline.flush();
	logs.chunks.flush();
	logs.events.flush();
	logs.entities.flush();
}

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

/* Takes the place of Game::manageVAO : every mesh is checked and logged, then dropped */
static void	take_meshes(t_headless *h, t_logs &logs)
{
	std::deque<info_VAO*>				add;
	std::deque<vao_delete_operation>	remove;

	h->add_mutex.lock();
	add.swap(h->add);
	h->add_mutex.unlock();
	for (info_VAO *info : add)
	{
		const bool bad = mesh_is_bad(info);

		h->meshes++;
		h->second_meshes++;
		h->bad_meshes += bad;
		log_line(logs, logs.chunks, "ADD     chunk %5d %5d  seq %7llu  %7zu vertices  %7zu triangles%s",
			info->pos.x, info->pos.y, (unsigned long long)info->sequence,
			info->vertices.size() / sizeof(Vertex_texture), info->indices.size() / 3,
			bad ? "  BAD MESH" : "");
		if (bad)
			log_line(logs, logs.events, "BAD MESH for chunk %d %d (see chunks.log)", info->pos.x, info->pos.y);
		delete info;
	}

	h->remove_mutex.lock();
	remove.swap(h->remove);
	h->remove_mutex.unlock();
	for (const vao_delete_operation &operation : remove)
	{
		h->removed++;
		h->second_removed++;
		log_line(logs, logs.chunks, "REMOVE  chunk %5d %5d  seq %7llu",
			operation.pos.x, operation.pos.y, (unsigned long long)operation.sequence);
	}
}

static glm::vec3	player_position(Player &player)
{
	std::lock_guard<std::mutex> lock(player.GetPositionMutex());
	return player.GetPosition();
}

/* Run in a square, an explosion every second */
static void	play(Player *player, int frame, t_logs &logs)
{
	const int		keys[4] = {KEY_MOVE_FORWARD, KEY_MOVE_RIGHTWARD, KEY_MOVE_BACKWARD, KEY_MOVE_LEFTWARD};
	const char		*names[4] = {"forward", "right", "backward", "left"};
	const int		side = frame / (2 * HEADLESS_FPS) % 4;
	unsigned char	state[KEY_LAST + 1] = {0};
	InputFrame		input = {state, 0, 0, 0, 0};

	if (frame % (2 * HEADLESS_FPS) == 0)
		log_line(logs, logs.events, "player runs %s", names[side]);
	state[keys[side]] = KEY_HOLD;
	state[KEY_SPRINT] = KEY_HOLD;
	if (frame % HEADLESS_FPS == HEADLESS_FPS / 2)
	{
		const glm::vec3 pos = player_position(*player);
		log_line(logs, logs.events, "explosion at %.1f %.1f", pos.x, pos.z);
		state[KEY_DELETE_MORE_BLOCK] = KEY_PRESS;
	}
	player->SendInput(input);
}

/* What the buttons of the UI do, while the threads are running */
static void	press_buttons(ChunkInstanciator *chunks, int frame, t_logs &logs)
{
	const int step = frame % (4 * HEADLESS_FPS);

	if (step == 1 * HEADLESS_FPS)
	{
		log_line(logs, logs.events, "unload all chunks");
		chunks->unloadAllChunks();
	}
	if (step == 2 * HEADLESS_FPS)
	{
		log_line(logs, logs.events, "change seed to %d", frame);
		chunks->changeSeed(frame);
	}
	if (step == 3 * HEADLESS_FPS)
	{
		const int distance = HEADLESS_DISTANCE + frame / HEADLESS_FPS % 2 - 1;
		log_line(logs, logs.events, "change render distance to %d", distance);
		chunks->changeRenderDistance(distance);
	}
}

static int	loaded_chunks(ChunkInstanciator *chunks)
{
	std::lock_guard<std::mutex>	lock(chunks->getTabChunks_mutex());
	int							count = 0;

	for (const std::vector<AChunk*> &line : chunks->getTabChunks())
		for (const AChunk *chunk : line)
			count += chunk != NULL;
	return count;
}

/* One line in timeline.log and entities.log */
static void	log_second(t_headless *h, t_logs &logs, Player &player, ChunkInstanciator *chunks, int frame)
{
	const glm::vec3	pos = player_position(player);
	const int		loaded = loaded_chunks(chunks);
	int				count = 0;
	glm::vec3		center(0.0f), low(0.0f), high(0.0f);

	h->entity_pos_mutex.lock();
	if (h->entity_pos)
	{
		const glm::vec3 *entity = (const glm::vec3 *)h->entity_pos->data();

		count = (int)(h->entity_pos->size() / sizeof(glm::vec3));
		for (int i = 0; i < count; i++)
		{
			center += entity[i];
			low = i ? glm::min(low, entity[i]) : entity[i];
			high = i ? glm::max(high, entity[i]) : entity[i];
		}
	}
	h->entity_pos_mutex.unlock();
	if (count)
		center /= (float)count;

	log_line(logs, logs.timeline,
		"frame %6d  player %8.1f %8.1f  chunks %4d  meshes +%4d (%6d)  removed +%4d (%6d)  entities %4d",
		frame, pos.x, pos.z, loaded, h->second_meshes, h->meshes, h->second_removed, h->removed, count);
	log_line(logs, logs.entities,
		"%4d entities  center %8.1f %8.1f %8.1f  box %8.1f %8.1f %8.1f -> %8.1f %8.1f %8.1f",
		count, center.x, center.y, center.z, low.x, low.y, low.z, high.x, high.y, high.z);
	h->second_meshes = 0;
	h->second_removed = 0;
	flush_logs(logs);
}

/* Where every entity ended */
static void	dump_entities(t_headless *h, t_logs &logs)
{
	std::lock_guard<std::mutex>	lock(h->entity_pos_mutex);

	if (!h->entity_pos)
		return;
	const glm::vec3	*entity = (const glm::vec3 *)h->entity_pos->data();
	const int		count = (int)(h->entity_pos->size() / sizeof(glm::vec3));

	log_line(logs, logs.entities, "final positions of the %d entities:", count);
	for (int i = 0; i < count; i++)
		log_line(logs, logs.entities, "entity %4d  %8.2f %8.2f %8.2f", i, entity[i].x, entity[i].y, entity[i].z);
}

int	headless_run(float seconds)
{
	t_logs	logs;

	if (!open_logs(logs))
		return 1;

	t_headless	h = t_headless();
	Camera		camera(NULL);
	Player		player(NULL, camera);

	ChunkInstanciator *chunks = new ChunkInstanciator(HEADLESS_DISTANCE,
		player.GetPosition(), player.GetPositionMutex(),
		h.add, h.add_mutex, h.remove, h.remove_mutex,
		h.stop, h.stop_mutex, h.break_block, h.display_distance);
	player.SetupChunks(chunks->getTabChunks(), chunks->getTabChunks_mutex());

	ECS ecs(chunks->getTabChunks(), chunks->getTabChunks_mutex(),
		player.GetPosition(), player.GetPositionMutex(),
		h.stop, h.stop_mutex, &h.entity_pos, h.entity_pos_mutex);
	for (int i = 0; i < HEADLESS_ENTITIES; i++)
		ecs.addEntity(std::rand() % 100 - 50, std::rand() % 100 - 50, 0);
	ecs.setupSystems();

	const bool	forever = seconds <= 0;
	const int	frames = forever ? 0 : (int)(seconds * HEADLESS_FPS);

	log_line(logs, logs.summary, "headless run, no window and no graphics API");
	if (forever)
		log_line(logs, logs.summary, "duration         until Ctrl+C");
	else
		log_line(logs, logs.summary, "duration         %.1f s (%d frames)", seconds, frames);
	log_line(logs, logs.summary, "frames/second    %d", HEADLESS_FPS);
	log_line(logs, logs.summary, "render distance  %d", HEADLESS_DISTANCE);
	log_line(logs, logs.summary, "entities         %d", HEADLESS_ENTITIES);
	log_line(logs, logs.summary, "seed             %ld", chunks->getCurrentSeed());
	flush_logs(logs);
	if (forever)
		printf("headless: running until Ctrl+C, logs in %s/\n", logs.dir.c_str());
	else
		printf("headless: running %.1f s, logs in %s/\n", seconds, logs.dir.c_str());
	fflush(stdout);

	g_interrupted = 0;
	std::signal(SIGINT, on_interrupt);
	std::signal(SIGTERM, on_interrupt);

	std::thread	chunk_thread(&ChunkInstanciator::update, chunks);
	std::thread	ecs_thread(&ECS::update, &ecs);

	const t_clock::time_point	start = t_clock::now();
	const t_clock::duration		period = std::chrono::microseconds(1000000 / HEADLESS_FPS);
	int							frame = 0;

	for (; !g_interrupted && (forever || frame < frames); frame++)
	{
		play(&player, frame, logs);
		press_buttons(chunks, frame, logs);
		take_meshes(&h, logs);
		if (frame % HEADLESS_FPS == 0)
			log_second(&h, logs, player, chunks, frame);
		std::this_thread::sleep_until(start + period * (frame + 1));
	}
	if (g_interrupted)
		log_line(logs, logs.events, "interrupted");
	log_line(logs, logs.events, "stopping the threads");

	h.stop_mutex.lock();
	h.stop = true;
	h.stop_mutex.unlock();
	ecs_thread.join();
	chunk_thread.join();
	take_meshes(&h, logs);
	log_second(&h, logs, player, chunks, frame);
	dump_entities(&h, logs);
	delete chunks;

	std::signal(SIGINT, SIG_DFL);
	std::signal(SIGTERM, SIG_DFL);

	const double	elapsed = std::chrono::duration<double>(t_clock::now() - start).count();
	const bool		ok = h.meshes > 0 && h.bad_meshes == 0;

	log_line(logs, logs.summary, "frames           %d in %.2f s", frame, elapsed);
	log_line(logs, logs.summary, "meshes           %d (%d bad), %.1f per second",
		h.meshes, h.bad_meshes, elapsed > 0 ? h.meshes / elapsed : 0.0);
	log_line(logs, logs.summary, "meshes removed   %d", h.removed);
	if (h.meshes == 0)
		log_line(logs, logs.summary, "no mesh was made: the chunk thread did not work");
	log_line(logs, logs.summary, "result           %s", ok ? "OK" : "FAILED");
	flush_logs(logs);

	printf("headless: %d frames, %d meshes (%d bad), %d removed : %s\n",
		frame, h.meshes, h.bad_meshes, h.removed, ok ? "OK" : "FAILED");
	return ok ? 0 : 1;
}
