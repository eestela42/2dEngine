#include <classes/Game/Headless.hpp>
#include <classes/Game/Simulation.hpp>

#include <chrono>
#include <csignal>
#include <cstdarg>
#include <cstdio>
#include <ctime>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <string>
#include <thread>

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

typedef struct s_counts
{
	int	meshes;
	int	bad_meshes;
	int	removed;
	/* since the last line of timeline.log */
	int	second_meshes;
	int	second_removed;
}	t_counts;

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
static bool	mesh_is_bad(const info_VAO &info)
{
	const size_t count = info.vertices.size() / sizeof(Vertex_texture);

	if (info.vertices.size() % sizeof(Vertex_texture) != 0 || info.indices.size() % 3 != 0)
		return true;
	for (size_t i = 0; i < info.indices.size(); i++)
		if (info.indices[i] >= count)
			return true;
	return false;
}

/* Takes the place of Game::manageVAO : every mesh is checked and logged, then dropped */
static void	take_meshes(Simulation &sim, t_counts &counts, t_logs &logs)
{
	sim.takeMeshes(
		[&](const info_VAO &info)
		{
			const bool bad = mesh_is_bad(info);

			counts.meshes++;
			counts.second_meshes++;
			counts.bad_meshes += bad;
			log_line(logs, logs.chunks, "ADD     chunk %5d %5d  seq %7llu  %7zu vertices  %7zu triangles%s",
				info.pos.x, info.pos.y, (unsigned long long)info.sequence,
				info.vertices.size() / sizeof(Vertex_texture), info.indices.size() / 3,
				bad ? "  BAD MESH" : "");
			if (bad)
				log_line(logs, logs.events, "BAD MESH for chunk %d %d (see chunks.log)", info.pos.x, info.pos.y);
		},
		[&](const vao_delete_operation &operation)
		{
			counts.removed++;
			counts.second_removed++;
			log_line(logs, logs.chunks, "REMOVE  chunk %5d %5d  seq %7llu",
				operation.pos.x, operation.pos.y, (unsigned long long)operation.sequence);
		});
}

/* Run in a square, an explosion every second */
static Simulation::Input	play(Simulation &sim, int frame, t_logs &logs)
{
	const int			fps = sim.params().run_fps;
	const int			keys[4] = {KEY_MOVE_FORWARD, KEY_MOVE_RIGHTWARD, KEY_MOVE_BACKWARD, KEY_MOVE_LEFTWARD};
	const char			*names[4] = {"forward", "right", "backward", "left"};
	const int			side = frame / (2 * fps) % 4;
	Simulation::Input	input;

	if (frame % (2 * fps) == 0)
		log_line(logs, logs.events, "player runs %s", names[side]);
	input.hold.push_back(keys[side]);
	input.hold.push_back(KEY_SPRINT);
	if (frame % fps == fps / 2)
	{
		const glm::vec2 pos = sim.playerPosition();
		log_line(logs, logs.events, "explosion at %.1f %.1f", pos.x, pos.y);
		input.press.push_back(KEY_DELETE_MORE_BLOCK);
	}
	if (frame % (3 * fps) == fps)
	{
		const glm::vec2 pos = sim.playerPosition();
		log_line(logs, logs.events, "bomb thrown from %.1f %.1f", pos.x, pos.y);
		input.press.push_back(KEY_BOMB);
	}
	return input;
}

/* What the buttons of the UI do, while the threads are running */
static void	press_buttons(Simulation &sim, int frame, t_logs &logs)
{
	const int fps = sim.params().run_fps;
	const int step = frame % (4 * fps);

	if (step == 1 * fps)
	{
		log_line(logs, logs.events, "unload all chunks");
		sim.chunks().unloadAllChunks();
	}
	if (step == 2 * fps)
	{
		log_line(logs, logs.events, "change seed to %d", frame);
		sim.chunks().changeSeed(frame);
	}
	if (step == 3 * fps)
	{
		const int distance = sim.params().world_render_distance + frame / fps % 2 - 1;
		log_line(logs, logs.events, "change render distance to %d", distance);
		sim.chunks().changeRenderDistance(distance);
	}
}

/* One line in timeline.log and entities.log */
static void	log_second(Simulation &sim, t_counts &counts, t_logs &logs, int frame)
{
	const glm::vec2					pos = sim.playerPosition();
	const std::vector<glm::vec2>	entities = sim.entityPositions();
	glm::vec2						center(0.0f), low(0.0f), high(0.0f);

	for (size_t i = 0; i < entities.size(); i++)
	{
		center += entities[i];
		low = i ? glm::min(low, entities[i]) : entities[i];
		high = i ? glm::max(high, entities[i]) : entities[i];
	}
	if (!entities.empty())
		center /= (float)entities.size();

	log_line(logs, logs.timeline,
		"frame %6d  player %8.1f %8.1f  chunks %4d  meshes +%4d (%6d)  removed +%4d (%6d)  walkers %4zu  bombs %2d  explosions %3d",
		frame, pos.x, pos.y, sim.loadedChunks(), counts.second_meshes, counts.meshes,
		counts.second_removed, counts.removed, entities.size(),
		sim.entityCount(MODEL_BOMB), sim.ecs().explosion_count);
	log_line(logs, logs.entities,
		"%4zu walkers  center %8.1f %8.1f  box %8.1f %8.1f -> %8.1f %8.1f",
		entities.size(), center.x, center.y, low.x, low.y, high.x, high.y);
	counts.second_meshes = 0;
	counts.second_removed = 0;
	flush_logs(logs);
}

/* Where every entity ended */
static void	dump_entities(Simulation &sim, t_logs &logs)
{
	const std::vector<glm::vec2> entities = sim.entityPositions();

	log_line(logs, logs.entities, "final positions of the %zu entities (x z):", entities.size());
	for (size_t i = 0; i < entities.size(); i++)
		log_line(logs, logs.entities, "entity %4zu  %8.2f %8.2f", i, entities[i].x, entities[i].y);
}

/* The parameters of the run, in the file format: copy them into a file to run the same again */
static void	log_params(const Params &params, long seed, t_logs &logs)
{
	Params				used = params;
	std::ostringstream	text;
	std::string			line;

	used.world_seed = seed;
	used.write(text);
	std::istringstream in(text.str());
	log_line(logs, logs.summary, "headless run, no window and no graphics API");
	log_line(logs, logs.summary, "parameters (world.seed is the one used):");
	while (std::getline(in, line))
		if (!line.empty() && line[0] != '#')
			log_line(logs, logs.summary, "    %s", line.c_str());
}

int	headless_run(const Params &params)
{
	t_logs	logs;

	if (!open_logs(logs))
		return 1;

	Simulation	sim(params);
	t_counts	counts = t_counts();

	sim.setWaitForChunks(false);
	sim.collectMeshes(true);

	const int	fps = params.run_fps;
	const bool	forever = params.headless_seconds <= 0;
	const int	frames = forever ? 0 : (int)(params.headless_seconds * fps);

	log_params(params, sim.seed(), logs);
	flush_logs(logs);
	if (forever)
		printf("headless: running until Ctrl+C, logs in %s/\n", logs.dir.c_str());
	else
		printf("headless: running %.1f s, logs in %s/\n", params.headless_seconds, logs.dir.c_str());
	fflush(stdout);

	g_interrupted = 0;
	std::signal(SIGINT, on_interrupt);
	std::signal(SIGTERM, on_interrupt);

	sim.startEcsThread();

	const t_clock::time_point	start = t_clock::now();
	const t_clock::duration		period = std::chrono::microseconds(1000000 / fps);
	int							frame = 0;

	for (; !g_interrupted && (forever || frame < frames); frame++)
	{
		const Simulation::Input input = play(sim, frame, logs);
		sim.frame(input);
		press_buttons(sim, frame, logs);
		take_meshes(sim, counts, logs);
		if (frame % fps == 0)
			log_second(sim, counts, logs, frame);
		std::this_thread::sleep_until(start + period * (frame + 1));
	}
	if (g_interrupted)
		log_line(logs, logs.events, "interrupted");
	log_line(logs, logs.events, "end");
	take_meshes(sim, counts, logs);
	log_second(sim, counts, logs, frame);
	dump_entities(sim, logs);

	std::signal(SIGINT, SIG_DFL);
	std::signal(SIGTERM, SIG_DFL);

	const double	elapsed = std::chrono::duration<double>(t_clock::now() - start).count();
	const bool		ok = counts.meshes > 0 && counts.bad_meshes == 0;

	log_line(logs, logs.summary, "frames           %d in %.2f s", frame, elapsed);
	log_line(logs, logs.summary, "meshes           %d (%d bad), %.1f per second",
		counts.meshes, counts.bad_meshes, elapsed > 0 ? counts.meshes / elapsed : 0.0);
	log_line(logs, logs.summary, "meshes removed   %d", counts.removed);
	if (counts.meshes == 0)
		log_line(logs, logs.summary, "no mesh was made: the chunk thread did not work");
	log_line(logs, logs.summary, "result           %s", ok ? "OK" : "FAILED");
	flush_logs(logs);

	printf("headless: %d frames, %d meshes (%d bad), %d removed : %s\n",
		frame, counts.meshes, counts.bad_meshes, counts.removed, ok ? "OK" : "FAILED");
	return ok ? 0 : 1;
}
