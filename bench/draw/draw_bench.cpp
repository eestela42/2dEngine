/*
How long does it take to draw a crowd ? Without a window: everything goes in a texture.
	make bench-draw
	make bench-draw ARGS="--gpu AMD 10000 100000"		on this card, only these numbers of walkers
	./run_bench_draw --out DIR							also writes a picture of each case there
	./run_bench_draw --out DIR --ref OTHER				and compares them with the pictures of another run
	./run_bench_draw --view far --frames 30				only this camera, this number of frames
	./run_bench_draw --sorted							the snapshot is in the order of the places, not random

It is the real renderer, with its shaders, the ground and the 4 shadow maps of the game. Only the snapshot is made up:
walkers in a disc around the player, always as dense, in no order. A new tick comes every 3 frames, like at 60 frames
per second.

frame: what the player gets, with 2 frames on their way like with a screen. The others are parts of it:
	fill, upload			the CPU. Only when there is a new tick, so 3 times more in that frame
	cull, shadows, main		the GPU, from its own clock. The entities only, not the ground
*/
#include "Offscreen.hpp"

#include <classes/Game/Camera.hpp>
#include <classes/Game/EntityRenderer.hpp>
#include <classes/Game/LookRenderer.hpp>
#include <classes/Game/ShadowMap.hpp>
#include <classes/ShaderHandler.hpp>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <memory>
#include <string>
#include <vector>

#define WIDTH			1440		// of the game (Window.hpp)
#define HEIGHT			900
#define SHADOW_SIZE		4096		// the default of sun.shadow_map_size
#define DENSITY			0.7f		// walkers per block, the same as bench/stress_bench.cpp
#define FRAMES_PER_TICK	3
#define ON_THEIR_WAY	2			// frames that the CPU sends before it waits for the GPU
#define WARM_UP			6
#define TICKS			2			// snapshots made in advance, then they start again

/*** The crowd ***/

static uint32_t	g_random;

static float	random_float(float min, float max)
{
	g_random ^= g_random << 13;
	g_random ^= g_random >> 17;
	g_random ^= g_random << 5;
	return min + (max - min) * (g_random / 4294967296.0f);
}

static float	crowd_radius(int count)
{
	return std::sqrt(count / DENSITY / (float)M_PI);
}

/* Where an entity is after some ticks, from where it starts */
static t_pose	pose_after(const t_pose *start, glm::vec2 velocity, int ticks)
{
	t_pose	pose = *start;

	pose.pos += velocity * (ticks * ECS_DT);
	pose.phase = std::fmod(start->phase + ticks * glm::length(velocity) * 0.2f, 2 * (float)M_PI);
	return pose;
}

static void	add_entity(t_snapshot *ticks, int model, const t_pose *start, glm::vec2 velocity)
{
	for (int t = 0; t < TICKS; t++)
	{
		const int i = ticks[t].count++;

		ticks[t].model[i] = model;
		ticks[t].prev[i] = pose_after(start, velocity, t);
		ticks[t].curr[i] = pose_after(start, velocity, t + 1);
	}
}

static void	make_crowd(t_snapshot *ticks, int walkers)
{
	const float	radius = crowd_radius(walkers);

	g_random = 42;			// the same crowd whatever was made before
	for (int t = 0; t < TICKS; t++)
		ticks[t].count = 0;
	/* bombs and bullets, close enough to be seen */
	for (int i = 0; i < 40; i++)
	{
		const float	turn = i * 2.4f, far = 2 + i * 0.2f;
		const bool	bomb = i % 4 == 0;
		t_pose		pose = {};

		pose.pos = far * glm::vec2(std::cos(turn), std::sin(turn));
		pose.height = bomb ? 0 : BULLET_HEIGHT;
		pose.yaw = (float)M_PI / 2 - turn;
		pose.scale = 1;
		pose.flash = bomb ? i / 40.0f : 1;
		add_entity(ticks, bomb ? MODEL_BOMB : MODEL_BULLET, &pose,
			bomb ? glm::vec2(0) : glm::normalize(pose.pos) * 60.0f);
	}
	for (int i = 0; i < walkers; i++)
	{
		const float	turn = random_float(0, 2 * (float)M_PI);
		const float	far = std::max(1.5f, radius * std::sqrt(random_float(0, 1)));
		t_pose		pose = {};

		pose.pos = far * glm::vec2(std::cos(turn), std::sin(turn));
		const glm::vec2	velocity = -glm::normalize(pose.pos) * random_float(0, 4);
		pose.yaw = std::atan2(velocity.x, velocity.y) + random_float(-0.6f, 0.6f);
		pose.phase = random_float(0, 2 * (float)M_PI);
		pose.swing = std::min(1.0f, glm::length(velocity) / 2);
		pose.scale = random_float(0.9f, 1.1f);
		pose.flash = random_float(0, 1) < 0.05f ? random_float(0, 1) : 0;
		add_entity(ticks, MODEL_WALKER, &pose, velocity);
	}
}

/* The walkers that are close to each other are side by side: by squares of 16 blocks */
static void	sort_crowd(t_snapshot *tick)
{
	std::vector<std::pair<int, int>>	order;
	const std::vector<int>				model(tick->model, tick->model + tick->count);
	const std::vector<t_pose>			prev(tick->prev, tick->prev + tick->count), curr(tick->curr, tick->curr + tick->count);

	for (int i = 0; i < tick->count; i++)
	{
		const glm::ivec2 square = glm::ivec2(glm::floor(prev[i].pos / 16.0f)) + 512;
		order.push_back({square.y * 1024 + square.x, i});
	}
	std::sort(order.begin(), order.end());
	for (int i = 0; i < tick->count; i++)
	{
		tick->model[i] = model[order[i].second];
		tick->prev[i] = prev[order[i].second];
		tick->curr[i] = curr[order[i].second];
	}
}

/*
As if the simulation was on the GPU: the walkers leave the snapshots for buffers of poses, with an empty slot after
every 4 of them. buffers[t] is the state before the tick t, buffers[t + 1] after it.
*/
static void	walkers_to_gpu(t_snapshot *ticks, GLuint buffers[TICKS + 1], int *slots)
{
	std::vector<t_crowd_pose> poses[TICKS + 1];

	for (int t = 0; t < TICKS; t++)
	{
		int others = 0;

		for (int i = 0; i < ticks[t].count; i++)
			if (ticks[t].model[i] == MODEL_WALKER)
			{
				if (t == 0)
					poses[0].push_back(crowd_pose(&ticks[t].prev[i], ticks[t].model[i] == MODEL_WALKER));
				poses[t + 1].push_back(crowd_pose(&ticks[t].curr[i], ticks[t].model[i] == MODEL_WALKER));
				for (std::vector<t_crowd_pose> &list : poses)
					if (list.size() % 5 == 4)
						list.push_back({});
			}
			else
			{
				ticks[t].model[others] = ticks[t].model[i];
				ticks[t].prev[others] = ticks[t].prev[i];
				ticks[t].curr[others++] = ticks[t].curr[i];
			}
		ticks[t].count = others;
	}
	*slots = (int)poses[0].size();
	for (int i = 0; i <= TICKS; i++)
	{
		glBindBuffer(GL_SHADER_STORAGE_BUFFER, buffers[i]);
		glBufferData(GL_SHADER_STORAGE_BUFFER, poses[i].size() * sizeof(t_crowd_pose), poses[i].data(), GL_STATIC_DRAW);
	}
}

/*** The player and the dead: only in the pictures, to check that they are still right ***/

#define DEAD	8

static void	place_dead(t_ragdolls *ragdolls)
{
	const t_ragdoll_settings	settings;

	for (int i = 0; i < DEAD; i++)
	{
		const float	turn = i * 2 * (float)M_PI / DEAD;
		t_death		death = {};

		death.pos = 1.8f * glm::vec2(std::cos(turn), std::sin(turn));
		death.yaw = turn;
		death.scale = 1;
		death.velocity = glm::vec3(std::cos(turn), 1, std::sin(turn)) * 2.0f;
		ragdoll_add(ragdolls, &death);
	}
	for (int step = 0; step < 90; step++)
		ragdolls_update(ragdolls, 1 / 60.0f);
	/* from whole to nearly gone */
	for (int i = 0; i < ragdolls->count; i++)
		ragdolls->list[i].age = settings.seconds + i * 0.12f;
}

/*** The cameras ***/

typedef struct s_view
{
	const char	*name;
	float		distance;
	float		pitch;
	float		fog;
	float		near;		// 0.1 in the game
	const char	*what;
}	t_view;

/*
With 0.1, the depth is only exact to 2 blocks at 1700 blocks: the ground hides nearly everybody. The last camera
needs a further near plane to really show the million.
*/
static const t_view	g_views[] = {
	{"near",	11,		42,	0.022f,		0.1f,	"the camera and the fog of the game"},
	{"horizon",	11,		8,	0.002f,		0.1f,	"low, nearly no fog: many behind each other"},
	{"far",		250,	30,	0.0005f,	0.1f,	"far away, no fog: a big part of the crowd"},
	{"all",		1700,	50,	0,			10,		"a million walkers, all on the screen"},
};

/*** The scene ***/

typedef struct s_scene
{
	std::unique_ptr<ShaderHandler>	shaders;
	t_entity_renderer	*renderer;
	t_look_renderer		look_renderer;
	t_look				look;
	t_sun				sun;
	t_shadow_maps		shadows;
	t_target			target;		// the light
	t_target			image;		// what the screen would show
	GLuint				ground_vao;
	GLuint				ground_vbo;
	float				land;		// half of its side, in blocks
	glm::vec3			camera;
	glm::vec3			direction;
	glm::mat4			view;
	glm::mat4			proj;
	t_frustum			frustum;
	t_ragdolls			*dead;
	t_body				player;
	bool				everybody;	// the player and the dead too
	GLuint				poses[TICKS + 1];	// see walkers_to_gpu
	int					slots;		// 0: the walkers are in the snapshot
}	t_scene;

static void	scene_create(t_scene *scene)
{
	scene->shaders.reset(new ShaderHandler("shaders"));
	scene->renderer = entity_renderer_create(scene->shaders.get());
	look_create(&scene->look_renderer);
	shadow_maps_create(&scene->shadows, SHADOW_SIZE);
	scene->target = target_create(WIDTH, HEIGHT, GL_RGBA32F);
	scene->image = target_create(WIDTH, HEIGHT, GL_RGBA8);
	glGenVertexArrays(1, &scene->ground_vao);
	glGenBuffers(1, &scene->ground_vbo);
	glEnable(GL_DEPTH_TEST);

	const t_ragdoll_settings	settings;
	t_player_anim				anim = {};
	t_terrain					nothing = {};
	nothing.version = [](void *) { return 1u; };
	nothing.load = [](void *, int, int, t_tile_rows *solid) { *solid = {}; return true; };
	scene->dead = ragdolls_create(nothing, &settings);
	place_dead(scene->dead);
	player_anim_update(&anim, glm::vec3(0), glm::vec3(0, 0, 1), 0, 1 / 60.0f);
	player_anim_body(&anim, &scene->player);
	scene->everybody = false;
	glGenBuffers(TICKS + 1, scene->poses);
	scene->slots = 0;
}

static void	scene_free(t_scene *scene)
{
	glDeleteBuffers(TICKS + 1, scene->poses);
	ragdolls_free(scene->dead);
	entity_renderer_free(scene->renderer);
	look_free(&scene->look_renderer);
	shadow_maps_free(&scene->shadows);
	target_free(&scene->target);
	target_free(&scene->image);
	glDeleteVertexArrays(1, &scene->ground_vao);
	glDeleteBuffers(1, &scene->ground_vbo);
	scene->shaders.reset();
}

/* A flat land under the crowd: like the chunks, the height is in z */
static void	make_ground(t_scene *scene, float half)
{
	const float	corners[] = {-half, -half, 0, half, -half, 0, half, half, 0, -half, -half, 0, half, half, 0, -half, half, 0};

	scene->land = half;
	glBindVertexArray(scene->ground_vao);
	glBindBuffer(GL_ARRAY_BUFFER, scene->ground_vbo);
	glBufferData(GL_ARRAY_BUFFER, sizeof(corners), corners, GL_STATIC_DRAW);
	glEnableVertexAttribArray(0);
	glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, 0, NULL);
	glBindVertexArray(0);
}

static void	place_camera(t_scene *scene, const t_view *view)
{
	t_camera_settings	settings;

	settings.distance = view->distance;
	settings.pitch = view->pitch;
	const Camera camera(NULL, settings);
	scene->camera = camera.GetPosition(glm::vec3(0));
	scene->direction = glm::normalize(camera.GetDirection());
	scene->view = camera.GetViewMatrix(glm::vec3(0));
	scene->proj = glm::perspective(glm::radians(settings.fov), WIDTH / (float)HEIGHT, view->near, 16000.0f);
	scene->frustum = frustum_from_matrix(scene->proj * scene->view);
	scene->look.fog_density = view->fog;
}

/* Between which distances is the land that the camera sees: what Game::drawShadows asks to its chunks */
static glm::vec2	seen_depths(const t_scene *scene)
{
	glm::vec2	depths(1e9f, 0);

	for (float x = -scene->land; x < scene->land; x += 16)
		for (float z = -scene->land; z < scene->land; z += 16)
		{
			t_bounds box;
			box.min = glm::vec3(x, 0, z);
			box.max = glm::vec3(x + 16, 1, z + 16);
			if (!frustum_sees_box(&scene->frustum, &box))
				continue;
			const glm::vec2 depth = box_depths(&box, scene->camera, scene->direction);
			depths = glm::vec2(std::min(depths.x, depth.x), std::max(depths.y, depth.y));
		}
	return depths;
}

static void	send_light(t_scene *scene, Shader *shader)
{
	sun_send(&scene->shadows, &scene->sun, shader);
	look_send(&scene->look, shader, scene->camera, glm::vec3(0));
}

/* The same order as Game::Loop. queries: how long the GPU works on the choice of who is drawn, the shadows, the entities */
static void	draw_frame(t_scene *scene, const t_snapshot *ticks, int tick, float blend, glm::vec2 depths, const GLuint queries[3])
{
	t_viewer	viewer;
	t_crowd_renderer	*crowd = &scene->renderer->crowd;
	Shader		*ground = scene->shaders->GetShader("default_texture");

	viewer.position = scene->camera;
	viewer.direction = scene->direction;
	viewer.spread = viewer_spread(scene->proj);
	viewer.near = std::max(0.0f, depths.x - 4);
	viewer.far = depths.y + 4;
	shadow_maps_update(&scene->shadows, &scene->sun, &viewer);

	const t_entity_fog	fog = {scene->camera, glm::vec3(0), scene->look.fog_density};
	t_entity_view		views[1 + SUN_MAPS];
	views[0] = entity_view_camera(scene->view, scene->proj, &scene->frustum, &fog, HEIGHT);
	for (int i = 0; i < SUN_MAPS; i++)
		views[1 + i] = entity_view_sun(scene->shadows.maps[i].matrix, &scene->shadows.maps[i].frustum, &fog,
			sun_direction(&scene->sun), scene->shadows.maps[i].pixel);
	glBeginQuery(GL_TIME_ELAPSED, queries[0]);
	if (scene->slots)
		crowd_renderer_use(crowd, MODEL_WALKER, scene->poses[tick], scene->poses[tick + 1], 0, scene->slots);
	crowd_renderer_update(crowd, &ticks[tick], blend, views, 1 + SUN_MAPS);
	glEndQuery(GL_TIME_ELAPSED);

	glBeginQuery(GL_TIME_ELAPSED, queries[1]);
	for (int i = 0; i < SUN_MAPS; i++)
	{
		shadow_map_begin(&scene->shadows, i);
		crowd_renderer_draw(crowd, 1 + i, true);
		if (!scene->everybody)
			continue;
		entity_renderer_draw_player_shadow(scene->renderer, &scene->player, scene->shadows.maps[i].matrix);
		entity_renderer_draw_ragdoll_shadows(scene->renderer, scene->dead,
			scene->shadows.maps[i].matrix, &scene->shadows.maps[i].frustum);
	}
	glEndQuery(GL_TIME_ELAPSED);

	glBindFramebuffer(GL_FRAMEBUFFER, scene->target.fbo);
	glViewport(0, 0, WIDTH, HEIGHT);
	const glm::vec3 far = glm::pow(scene->look.fog_color, glm::vec3(2.2f));
	glClearColor(far.r, far.g, far.b, 1);
	glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
	send_light(scene, ground);
	look_send_blocks(&scene->look_renderer, &scene->look, ground);
	ground->Setmat4("matrix", scene->proj * scene->view);
	glBindVertexArray(scene->ground_vao);
	glDrawArrays(GL_TRIANGLES, 0, 6);
	glBindVertexArray(0);

	send_light(scene, crowd->shaders[0]);
	send_light(scene, crowd->impostor_shaders[0]);
	glBeginQuery(GL_TIME_ELAPSED, queries[2]);
	crowd_renderer_draw(crowd, 0, false);
	glEndQuery(GL_TIME_ELAPSED);
	if (!scene->everybody)
		return;
	send_light(scene, scene->renderer->ragdoll_shader);
	entity_renderer_draw_ragdolls(scene->renderer, scene->dead, scene->proj * scene->view, &scene->frustum);
	send_light(scene, scene->renderer->player_shader);
	entity_renderer_draw_player(scene->renderer, &scene->player, scene->view, scene->proj);
}

static bool	save_picture(t_scene *scene, const std::string &path)
{
	glBindFramebuffer(GL_FRAMEBUFFER, scene->image.fbo);
	glViewport(0, 0, WIDTH, HEIGHT);
	scene->look_renderer.time = 0;			// always the same grain
	look_finish(&scene->look_renderer, &scene->look, scene->shaders->GetShader("post"), scene->target.color);
	return target_save_png(&scene->image, path);
}

/*** The measure ***/

static double	now_ms()
{
	return std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now().time_since_epoch()).count();
}

static double	median(std::vector<double> values)
{
	std::sort(values.begin(), values.end());
	return values.empty() ? 0 : values[values.size() / 2];
}

static double	gpu_ms(GLuint query)
{
	GLuint64 time = 0;

	glGetQueryObjectui64v(query, GL_QUERY_RESULT, &time);
	return time / 1e6;
}

static void	measure(t_scene *scene, const t_snapshot *ticks, int frames)
{
	const int				slots = ON_THEIR_WAY + 1;
	const glm::vec2			depths = seen_depths(scene);
	GLuint					queries[slots][3];
	GLsync					fences[slots] = {};
	std::vector<double>		frame_ms, cull_ms, shadow_ms, main_ms;
	double					start = 0, first = 0;

	glGenQueries(slots * 3, queries[0]);
	for (int f = 0; f < WARM_UP + frames + slots; f++)
	{
		const int slot = f % slots;

		if (fences[slot])
		{
			glClientWaitSync(fences[slot], GL_SYNC_FLUSH_COMMANDS_BIT, 10000000000ull);
			glDeleteSync(fences[slot]);
			fences[slot] = 0;
			if (f - slots >= WARM_UP)
			{
				cull_ms.push_back(gpu_ms(queries[slot][0]));
				shadow_ms.push_back(gpu_ms(queries[slot][1]));
				main_ms.push_back(gpu_ms(queries[slot][2]));
			}
		}
		const double now = now_ms();
		if (f > WARM_UP && f <= WARM_UP + frames)
			frame_ms.push_back(now - start);
		if (f == WARM_UP + frames)
			first = now - first;		// how long they all took
		if (f >= WARM_UP + frames)
			continue;
		start = now;
		if (f == WARM_UP)
		{
			first = now;
			scene->renderer->crowd.times = {};
		}
		draw_frame(scene, ticks, f / FRAMES_PER_TICK % TICKS, (f % FRAMES_PER_TICK) / (float)FRAMES_PER_TICK,
			depths, queries[slot]);
		fences[slot] = glFenceSync(GL_SYNC_GPU_COMMANDS_COMPLETE, 0);
		glFlush();
	}
	glDeleteQueries(slots * 3, queries[0]);
	const t_crowd_times times = scene->renderer->crowd.times;
	printf("%8.2f %8.2f |%8.2f %8.2f |%8.2f %8.2f %8.2f |%8d | %.0f\n",
		first / frames, *std::max_element(frame_ms.begin(), frame_ms.end()),
		times.fill / 1000 / frames, times.upload / 1000 / frames,
		median(cull_ms), median(shadow_ms), median(main_ms), scene->renderer->crowd.drawn, 1000 * frames / first);
	fflush(stdout);
}

/* The picture is always of the same moment, whatever was measured before */
static void	picture(t_scene *scene, const t_snapshot *ticks, const std::string &name,
				const std::string &out, const std::string &ref)
{
	const std::string	path = out + "/" + name + ".png";
	t_difference		difference;
	GLuint				queries[3];

	glGenQueries(3, queries);
	scene->everybody = true;
	draw_frame(scene, ticks, 0, 0.5f, seen_depths(scene), queries);
	scene->everybody = false;
	glDeleteQueries(3, queries);
	if (!save_picture(scene, path))
		fprintf(stderr, "%s: can not write it\n", path.c_str());
	else if (!ref.empty() && png_compare(path, ref + "/" + name + ".png", &difference))
		printf("%16s picture: mean difference %.3f / 255, worst %d, %.2f %% of the pixels changed\n",
			"", difference.mean, difference.worst, 100 * difference.part);
}

int	main(int argc, char **argv)
{
	const char			*gpu = NULL, *only = NULL;
	std::string			out, ref;
	std::vector<int>	counts;
	int					frames = 60;
	bool				sorted = false, on_gpu = false;

	for (int i = 1; i < argc; i++)
	{
		const bool more = i + 1 < argc;

		if (!strcmp(argv[i], "--gpu") && more)
			gpu = argv[++i];
		else if (!strcmp(argv[i], "--out") && more)
			out = argv[++i];
		else if (!strcmp(argv[i], "--ref") && more)
			ref = argv[++i];
		else if (!strcmp(argv[i], "--view") && more)
			only = argv[++i];
		else if (!strcmp(argv[i], "--sorted"))
			sorted = true;
		else if (!strcmp(argv[i], "--on-gpu"))
			on_gpu = true;
		else if (!strcmp(argv[i], "--frames") && more)
			frames = std::max(1, atoi(argv[++i]));
		else if (atoi(argv[i]) > 0 && atoi(argv[i]) <= ECS_MAX_ENTITIES - 40)
			counts.push_back(atoi(argv[i]));
		else
			return fprintf(stderr, "%s: not understood\n", argv[i]), 1;
	}
	if (counts.empty())
		counts = {10000, 100000, 1000000};
	if (!offscreen_open(gpu))
		return 1;
	printf("%s, %d x %d, times in ms\n\n", offscreen_gpu(), WIDTH, HEIGHT);
	printf("%9s %-8s|%8s %8s |%8s %8s |%8s %8s %8s |%8s | per second\n",
		"walkers", "camera", "frame", "worst", "fill", "upload", "cull", "shadows", "main", "drawn");

	t_scene								scene;
	std::unique_ptr<t_snapshot[]>		ticks(new t_snapshot[TICKS]);
	scene_create(&scene);
	for (int count : counts)
	{
		make_crowd(ticks.get(), count);
		for (int t = 0; sorted && t < TICKS; t++)
			sort_crowd(&ticks[t]);
		if (on_gpu)
			walkers_to_gpu(ticks.get(), scene.poses, &scene.slots);
		scene.renderer->crowd.snapshot = NULL;			// the same address, but not the same crowd
		make_ground(&scene, std::max(256.0f, std::ceil(crowd_radius(count) / 16 + 1) * 16));
		for (const t_view &view : g_views)
		{
			if (only && strcmp(only, view.name))
				continue;
			place_camera(&scene, &view);
			printf("%9d %-8s|", count, view.name);
			measure(&scene, ticks.get(), frames);
			if (!out.empty())
				picture(&scene, ticks.get(), std::string(view.name) + "_" + std::to_string(count), out, ref);
		}
	}
	for (GLenum error = glGetError(); error != GL_NO_ERROR; error = glGetError())
		printf("OpenGL error: 0x%x\n", error);
	scene_free(&scene);
	ticks.reset();
	offscreen_close();
	return 0;
}
