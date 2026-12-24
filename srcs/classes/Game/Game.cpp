#include <classes/Game/Game.hpp>
#include <classes/Game/mesh.hpp>
#include <classes/Game/Spawn.hpp>
#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstddef>
#include <fstream>
#include <iostream>
#include <memory>
#include "../../../imgui/imgui.h"
#include "../../../imgui/backends/imgui_impl_glfw.h"
#include "../../../imgui/backends/imgui_impl_opengl3.h"

namespace
{
	class SlowBlockTimer
	{
	public:
		explicit SlowBlockTimer(const char *name, std::size_t payloadBytes = 0)
			: name(name), payloadBytes(payloadBytes), start(std::chrono::steady_clock::now())
		{
		}

		~SlowBlockTimer()
		{
			const auto elapsed = std::chrono::steady_clock::now() - start;
			if (elapsed >= std::chrono::milliseconds(50))
			{
				const double milliseconds =
					std::chrono::duration<double, std::milli>(elapsed).count();
				std::cerr << "[slow] " << name << ": " << milliseconds << " ms";
				if (payloadBytes != 0)
					std::cerr << " (" << payloadBytes << " bytes)";
				std::cerr << '\n';
			}
		}

	private:
		const char *name;
		std::size_t payloadBytes;
		std::chrono::steady_clock::time_point start;
	};
}

Game::Game(const Params &params)
	: params(params)
{
	renderDistance = params.world.render_distance;
	modelScale = params.objects_model_scale;
	sun = params.sun;
	look = params.look;

	window = new Window("Minecraft", DrawMode::FILL);
	glfwSwapInterval(params.run_vsync ? 1 : 0);
	inputHandler = new InputHandler(window->GetWindow());
	camera = new Camera(window, params.camera);
	player = new Player(window, *camera, params.player, params.guns);

	/*
	Register the player and camera as input receivers, keeping their input
	handling separate from the game loop and rendering responsibilities.
	*/
	inputHandler->AddCallback(player);
	inputHandler->AddCallback(camera);
	inputHandler->AddCallback((I_Input*)window);
	shaderHandler = new ShaderHandler("shaders");
	

	chunk_meshes_create(&chunkMeshes, shaderHandler->GetShader("default_texture"));

	/* the ground and the blocks are not images: Surface.cpp makes them */
	look_create(&lookRenderer);




	/*
	The skybox is a cube that surrounds the entire scene and is used to create the illusion of a distant environment.
	It is rendered first, before any other objects in the scene,
	and is typically drawn with a special shader that uses a cubemap texture to create the illusion of a distant environment.
	*/
	skyBox = new SkyBox(shaderHandler->GetShader("cubemap"));

	/*
	The chunk instanciator runs on a separate thread.
	It receives shared state and synchronization objects so it can update chunks
	without directly modifying OpenGL objects from the worker thread.
	*/
	chunkInstanciator = new ChunkInstanciator(params.world,
													player->GetPosition(), player->GetPositionMutex(),
													dequeueVAO, dequeueVAO_mutex,
													dequeueDeleteVAO, dequeueDeleteVAO_mutex,
													endThreads, endThreads_mutex);


	player->SetupChunks(chunkInstanciator->getTabChunks(), chunkInstanciator->getTabChunks_mutex());

	setupECS();
	shadow_maps_create(&shadows, params.shadow_map_size);





	createSceneBuffer();

	gas = gas_create(&params.gas);
	gasRenderer = gas_renderer_create(shaderHandler->GetShader("gas"), sceneColor, sceneDepth);

	/*
	The player is an animated character (EntityRenderer), or an OBJ model.
	The OBJ model uses a dedicated VAO and shader.
	It is separate from chunk VAOs because it uses one model transform rather than chunk data.
	*/
	if (params.objects_player_model != "character")
		loadPlayerObject();


	/*
	Setup IMGUI UI
	*/
	setupUI();
	

}

Game::~Game() {
	std::cout << "start game destructor" << std::endl;
	ImGui_ImplOpenGL3_Shutdown();
	ImGui_ImplGlfw_Shutdown();
	ImGui::DestroyContext();

	look_free(&lookRenderer);
	for (const auto &texture : modelTextureIds)
	{
		if (texture.second)
			glDeleteTextures(1, &texture.second);
	}
	glDeleteFramebuffers(1, &sceneFBO);
	glDeleteTextures(1, &sceneColor);
	glDeleteTextures(1, &sceneDepth);

	entity_renderer_free(entityRenderer);
	ragdolls_free(ragdolls);
	shadow_maps_free(&shadows);
	gas_renderer_free(gasRenderer);
	gas_free(gas);
	gpu_crowd_free(gpuCrowd, ecs);
	ecs_free(ecs);
	delete player_model_VAO;
	delete model_mesh;
	delete skyBox;
	delete chunkInstanciator;
	chunk_meshes_free(&chunkMeshes);
	delete player;
	delete camera;
	delete inputHandler;
	delete shaderHandler;
	delete window;
	std::cout << "end game destructor" << std::endl;
}

void Game::StartLoop() {
	std::thread chunkThread(&ChunkInstanciator::update, chunkInstanciator);
	std::thread ecsThread;

	if (!gpuCrowd)
		ecsThread = std::thread(ecs_run, ecs);

	frameStart = std::chrono::steady_clock::now();
	runStart = frameStart;
	while (window->ShouldContinue() && !runIsOver())
		Loop();
	printTimes();

	/*
	Signal the worker before joining so it has a chance to finish safely,
	instead of destroying shared state while update() is still running.
	*/
	endThreads_mutex.lock();
	endThreads = true;
	endThreads_mutex.unlock();
	ecs_stop(ecs);
	
	std::cout << "Joining threads..." << std::endl;
	if (ecsThread.joinable())
		ecsThread.join();
	chunkThread.join();
}

void Game::drawUI()
{
	ImGui_ImplOpenGL3_RenderDrawData(ImGui::GetDrawData());
}

/*
The time since the last frame, the same for everything that moves in this one.
*/
void Game::measureFrame()
{
	const auto	now = std::chrono::steady_clock::now();
	const float	seconds = std::chrono::duration<float>(now - frameStart).count();

	frameStart = now;
	if (seconds > 0)
		fpsCounter = 1.0f / seconds;
	if (params.run_seconds > 0)
		frameTimes.push_back(seconds * 1000);
	/* not more than 0.1 s at once, after a freeze */
	frameTime = std::min(0.1f, seconds);
}

/*
The sun, its shadows and the fog: what every shader of the scene needs.
*/
void Game::sendLight(Shader *shader, const glm::vec3 &playerPosition)
{
	sun_send(&shadows, &sun, shader);
	look_send(&look, shader, camera->GetPosition(playerPosition), playerPosition);
}

/*
One frame. The order matters:
- the aim comes before the input, so a click shoots at what is under the cursor now
- the frustum comes before the shadows, which only cover what the camera sees
- the gas comes after everything solid, it reads their depth
*/
void Game::Loop() {
	measureFrame();
	ImGui_ImplOpenGL3_NewFrame();
	ImGui_ImplGlfw_NewFrame();
	ImGui::NewFrame();

	// Your UI
	manageUI();

	// Render
	ImGui::Render();

	
	aimWithMouse();
	inputHandler->HandleInput();
	const glm::vec3 playerPosition = player->GetPosition();
	ecs_set_player(ecs, glm::vec2(playerPosition.x, playerPosition.z));
	if (params.run_fight)
		fight();
	if (params.run_walk > 0)
		walk();
	tickEntities();

	const glm::vec3 cameraPosition = camera->GetPosition(playerPosition);
	const glm::mat4 view = camera->GetViewMatrix(playerPosition);
	const glm::mat4 proj = projectionMatrix();
	glm::mat4 matrix = glm::mat4(1.0f);
	matrix = proj * view;
	if (!freezeFrustum)
		frustum = frustum_from_matrix(matrix);
	
	
	animatePlayer(playerPosition);
	updateRagdolls();

	manageVAO();
	placeShadows(playerPosition, proj);
	updateCrowd(playerPosition, view, proj);
	drawShadows(playerPosition);

	glBindFramebuffer(GL_FRAMEBUFFER, sceneFBO);
    glViewport(0, 0, DEFAULT_WINDOW_WIDTH, DEFAULT_WINDOW_HEIGHT);
    glClearColor(0.0f, 0.0f, 0.0f, 1.0f);
	glDepthMask(GL_TRUE);
	glClearDepth(1.0);
	window->Clear();

	/*
	Render the scene into the front framebuffer first.
	The skybox has no depth buffer,
	meaning that if we compute the depth buffer later, it will be ignored = drawn over.
	*/
	look_send(&look, skyBox->shader, cameraPosition, playerPosition);
	skyBox->shader->SetFloat("skyBrightness", look.sky);
	skyBox->drawSkybox(view, proj, cameraPosition);
	glDepthFunc(GL_LESS);

	GLenum err;
    while ((err = glGetError()) != GL_NO_ERROR) {
        std::cerr << "OpenGL error: " << err << std::endl;
    }

	// shaderHandler->Use("RLE-Geometry");
	Shader *blocks = shaderHandler->GetShader("default_texture");
	sendLight(blocks, playerPosition);
	look_send_blocks(&lookRenderer, &look, blocks);
	blocks->Setmat4("matrix", matrix);
	vao_drawn = chunk_meshes_draw(&chunkMeshes, &frustum);

	sendLight(entityRenderer->crowd.shaders[0], playerPosition);
	sendLight(entityRenderer->crowd.impostor_shaders[0], playerPosition);
	crowd_renderer_draw(&entityRenderer->crowd, 0, false);
	sendLight(entityRenderer->ragdoll_shader, playerPosition);
	entity_renderer_draw_ragdolls(entityRenderer, ragdolls, matrix, &frustum);
	if (model_mesh)
		drawPlayerObject(playerPosition, view, proj);
	else
	{
		sendLight(entityRenderer->player_shader, playerPosition);
		entity_renderer_draw_player(entityRenderer, &playerBody, view, proj);
	}

	/* after everything solid: we see through it */
	updateGas();
	sendLight(gasRenderer->shader, playerPosition);
	gas_renderer_draw(gasRenderer, gas, &frustum, view, proj, cameraPosition,
		glm::normalize(camera->GetDirection()));

	/* from the light to the colors of the screen: exposure, contrast, grain... */
	glBindFramebuffer(GL_FRAMEBUFFER, 0);
	glDrawBuffer(GL_BACK);
	look_finish(&lookRenderer, &look, shaderHandler->GetShader("post"), sceneColor);

	if (!params.run_picture.empty() && params.run_seconds > 0 && runIsOver(0.5f))
		savePicture();
	drawUI();
	window->SwapBuffersAndPollEvents();
}

/*
Load the 3D object drawn in place of the character.
*/
void Game::loadPlayerObject()
{
	model_mesh = new mesh(params.objects_player_model.c_str());
	for (const mesh_material_range &range : model_mesh->materialRanges)
	{
		if (!range.texturePath.empty())
			modelTextureIds[range.materialName] = TextureLoader::LoadTexture(range.texturePath).id;
	}

	player_model_VAO = new VertexArrayObject(
		new VertexBufferObject(model_mesh->dataStruct),
		new ElementBufferObject(model_mesh->shapeAssemblyData),
		shaderHandler->GetShader(model_mesh->hasTexture ? "model_texture" : "model"));
}

void Game::drawPlayerObject(const glm::vec3 &playerPosition, const glm::mat4 &view, const glm::mat4 &proj)
{
	const glm::mat4 model = playerModelMatrix(playerPosition);

	shaderHandler->Use(model_mesh->hasTexture ? "model_texture" : "model");
	if (Shader::GetActiveShader()) {
		Shader::GetActiveShader()->Setmat4("model", model);
		Shader::GetActiveShader()->Setmat4("view", view);
		Shader::GetActiveShader()->Setmat4("proj", proj);
	}
	sendLight(Shader::GetActiveShader(), playerPosition);
	player_model_VAO->Bind();
	if (model_mesh->hasTexture)
	{
		for (const mesh_material_range &range : model_mesh->materialRanges)
		{
			const auto texture = modelTextureIds.find(range.materialName);
			Shader::GetActiveShader()->SetInt("useTexture", texture != modelTextureIds.end() ? 1 : 0);
			if (texture != modelTextureIds.end())
				Shader::GetActiveShader()->SetTexture("ourTexture", texture->second, GL_TEXTURE0);
			glDrawElements(GL_TRIANGLES, static_cast<GLsizei>(range.indexCount), GL_UNSIGNED_INT,
				(void *)(u_long)(range.indexOffset * sizeof(u_int)));
		}
	}
	else
		glDrawElements(GL_TRIANGLES, static_cast<GLsizei>(player_model_VAO->GetIndicesSize()), GL_UNSIGNED_INT, nullptr);
	player_model_VAO->Unbind();
}

glm::mat4 Game::projectionMatrix() const
{
	return glm::perspective(glm::radians(camera->GetFov()), (float)DEFAULT_WINDOW_WIDTH/(float)DEFAULT_WINDOW_HEIGHT, 0.1f, 16000.0f);
}

/*
The player aims at what is under the cursor, or in front of it when there is no cursor.
*/
void Game::aimWithMouse()
{
	const glm::vec3 playerPosition = player->GetPosition();
	double mouseX, mouseY;
	int windowWidth, windowHeight, width, height;
	glm::vec3 target;

	player->StopAiming();
	glfwGetCursorPos(window->GetWindow(), &mouseX, &mouseY);
	glfwGetWindowSize(window->GetWindow(), &windowWidth, &windowHeight);
	glfwGetFramebufferSize(window->GetWindow(), &width, &height);
	if (window->getCursorMode() == GLFW_CURSOR_DISABLED || windowWidth <= 0 || windowHeight <= 0)
		return;
	/* the image has a fixed size, in the bottom left corner of the window */
	const glm::vec2 pixel(mouseX * width / windowWidth, height - mouseY * height / windowHeight);
	const glm::vec2 mouse = pixel / glm::vec2(DEFAULT_WINDOW_WIDTH, DEFAULT_WINDOW_HEIGHT) * 2.0f - 1.0f;
	if (aim_point(projectionMatrix() * camera->GetViewMatrix(playerPosition), mouse, GUN_HEIGHT, &target))
		player->AimAt(target);
}

/*
Move the body of the character.
*/
void Game::animatePlayer(const glm::vec3 &playerPosition)
{
	player_anim_update(&playerAnim, playerPosition, player->GetFacingDirection(), player->GetBombsPlaced(), frameTime);
	player_anim_guns(&playerAnim, &player->GetGuns(), player->IsAiming(), frameTime);
	player_anim_body(&playerAnim, &playerBody);
}

/*
The bodies of the dead walkers fall.
*/
void Game::updateRagdolls()
{
	float blend;

	const t_snapshot *snapshot = readEntities(&blend);
	player->FollowECS(snapshot, params.ecs, frameTime);
	ragdolls_follow_ecs(ragdolls, snapshot);
	ragdolls_update(ragdolls, frameTime);
}

/*
Turned towards where the player goes, with its lowest point on the ground.
*/
glm::mat4 Game::playerModelMatrix(const glm::vec3 &playerPosition)
{
	const glm::vec3 movementDirection = player->GetFacingDirection();

	// Preserve the current model orientation for the player's default -Z facing.
	const float movementYaw = std::atan2(-movementDirection.x, -movementDirection.z);
	glm::mat4 meshTransform = glm::rotate(
		glm::mat4(1.0f), movementYaw, glm::vec3(0.0f, 1.0f, 0.0f));
	meshTransform = glm::rotate(
		meshTransform, glm::radians(90.0f), glm::vec3(0.0f, 0.0f, 1.0f));
	meshTransform = glm::rotate(meshTransform, glm::radians(modelRotation.x), glm::vec3(1.0f, 0.0f, 0.0f));
	meshTransform = glm::rotate(meshTransform, glm::radians(modelRotation.y), glm::vec3(0.0f, 1.0f, 0.0f));
	meshTransform = glm::rotate(meshTransform, glm::radians(modelRotation.z), glm::vec3(0.0f, 0.0f, 1.0f));
	meshTransform = glm::scale(meshTransform, glm::vec3(modelScale));


	/*
	Compute the model's ground offset so it rests on the ground plane.
	THIS IS TEMPORARY
	*/
	if (modelGroundOffsetDirty)
	{
		modelGroundOffset = 0.0f;
		if (!model_mesh->vertexes.empty())
		{
			modelGroundOffset = (meshTransform * glm::vec4(model_mesh->vertexes.front(), 1.0f)).y;
			for (const glm::vec3 &vertex : model_mesh->vertexes)
				modelGroundOffset = std::min(
					modelGroundOffset, (meshTransform * glm::vec4(vertex, 1.0f)).y);
		}
		modelGroundOffsetDirty = false;
	}

	glm::vec3 modelPosition = playerPosition;
	modelPosition.y -= modelGroundOffset;
	return glm::translate(glm::mat4(1.0f), modelPosition) * meshTransform;
}

/*
Which part of the world each shadow map shows, from what the camera sees.
*/
void Game::placeShadows(const glm::vec3 &playerPosition, const glm::mat4 &proj)
{
	t_viewer viewer;
	viewer.position = camera->GetPosition(playerPosition);
	viewer.direction = glm::normalize(camera->GetDirection());
	viewer.spread = viewer_spread(proj);
	const glm::vec2 depths = chunk_meshes_depths(&chunkMeshes, &frustum, viewer.position, viewer.direction);
	/* the player and the entities can stand out of the box of their chunk */
	viewer.near = std::max(0.0f, depths.x - 4);
	viewer.far = depths.y + 4;
	shadow_maps_update(&shadows, &sun, &viewer);
}

/*
Give the entities to the GPU: it finds who the camera and each shadow map see.
*/
void Game::updateCrowd(const glm::vec3 &playerPosition, const glm::mat4 &view, const glm::mat4 &proj)
{
	const t_entity_fog	fog = {camera->GetPosition(playerPosition), playerPosition, look.fog_density};
	t_entity_view		views[1 + SUN_MAPS];
	float				blend;
	const t_snapshot	*snapshot = readEntities(&blend);

	views[0] = entity_view_camera(view, proj, &frustum, &fog, DEFAULT_WINDOW_HEIGHT);
	for (int i = 0; i < SUN_MAPS; i++)
		views[1 + i] = entity_view_sun(shadows.maps[i].matrix, &shadows.maps[i].frustum, &fog,
			sun_direction(&sun), shadows.maps[i].pixel);
	entityRenderer->crowd.staggering = params.ecs.stagger_time > 0;
	crowd_renderer_update(&entityRenderer->crowd, snapshot, blend, views, sun.shadows ? 1 + SUN_MAPS : 1);
}

/*
Draw the depth of everything that can shade what the camera sees, from the sun.
*/
void Game::drawShadows(const glm::vec3 &playerPosition)
{
	/* the chunks store the height in z (see chunk_to_world) */
	const glm::mat4 chunkToWorld(
		1, 0, 0, 0,
		0, 0, 1, 0,
		0, 1, 0, 0,
		0, 0, 0, 1);

	if (!sun.shadows)
		return;

	Shader *shader = shaderHandler->GetShader("shadow");
	for (int i = 0; i < SUN_MAPS; i++)
	{
		const t_sun_map &map = shadows.maps[i];

		shadow_map_begin(&shadows, i);
		shader->Use();
		shader->Setmat4("matrix", map.matrix * chunkToWorld);
		chunk_meshes_draw(&chunkMeshes, &map.frustum);

		if (model_mesh)
		{
			shader->Setmat4("matrix", map.matrix * playerModelMatrix(playerPosition));
			glBindVertexArray(player_model_VAO->GetVAO());
			glDrawElements(GL_TRIANGLES, static_cast<GLsizei>(player_model_VAO->GetIndicesSize()), GL_UNSIGNED_INT, nullptr);
			glBindVertexArray(0);
		}
		else
			entity_renderer_draw_player_shadow(entityRenderer, &playerBody, map.matrix);

		crowd_renderer_draw(&entityRenderer->crowd, 1 + i, true);
		entity_renderer_draw_ragdoll_shadows(entityRenderer, ragdolls, map.matrix, &map.frustum);
	}
	shadow_map_end();
}

/*
Move the gas.
*/
void Game::updateGas()
{
	float blend;

	gas_follow_ecs(gas, readEntities(&blend), frameTime);
	/* the number of shots changed: there was one in this frame */
	const t_guns &guns = player->GetGuns();
	if (guns.shots != shotsSeen)
		gas_gunshot(gas, playerBody.muzzle, player->GetFacingDirection());
	shotsSeen = guns.shots;
	if (gasSource)
		gas_source(gas, gasType, gasSourcePosition, gasSize, 15, frameTime);
	gas_update(gas, frameTime);
}

/*
The ECS lives on its own thread. The main thread only sends it commands,
and reads its snapshots to draw the entities.
*/
void Game::setupECS()
{
	chunkMap.tab = &chunkInstanciator->getTabChunks();
	chunkMap.mutex = &chunkInstanciator->getTabChunks_mutex();
	ecs = ecs_create(terrain_from_chunks(&chunkMap));
	entityRenderer = entity_renderer_create(shaderHandler);
	ragdolls = ragdolls_create(terrain_from_chunks(&chunkMap), &params.ragdolls);
	player->SetupECS(ecs);
	createGpuCrowd();
	/* the ECS thread is not running yet: the entities can be placed directly */
	spawnCount = std::max(1, params.entities_count);
	spawn_entities(ecs, params, chunkInstanciator->getCurrentSeed());
}

/*
The walkers are moved where they are drawn: nothing goes through the CPU.
*/
void Game::createGpuCrowd()
{
	t_gpu_crowd_settings	settings;
	const int				room = std::max(params.entities_max, params.entities_count + (int)params.entities_at.size());

	settings.timers = params.run_seconds > 0;
	settings.bodies = params.ecs.bodies_time > 0 ? room : 0;
	if (params.entities_gpu)
		gpuCrowd = gpu_crowd_create(ecs, room, params.world.render_distance + 1, settings);
	std::cout << "Walkers: on the " << (gpuCrowd ? "GPU" : "CPU") << std::endl;
}

/*
One tick when it is time. Never two in a frame: if the frames are too slow the walkers are too, as in ecs_run.
*/
void Game::tickEntities()
{
	if (!gpuCrowd)
		return;
	tickAge += frameTime;
	if (tickAge < ECS_DT)
		return;
	tickAge = std::min(tickAge - ECS_DT, ECS_DT);

	const auto start = std::chrono::steady_clock::now();
	ecs_tick(ecs);
	const GLuint	before = gpuCrowd->buffers[BUF_POSE_LAST], now = gpuCrowd->buffers[BUF_POSE];
	const int		room = gpuCrowd->tick.capacity;
	crowd_renderer_use(&entityRenderer->crowd, MODEL_WALKER, before, now, 0, gpuCrowd->tick.count);
	crowd_renderer_use(&entityRenderer->crowd, MODEL_BULLET, before, now, room, GPU_CROWD_MAX_BULLETS);
	crowd_renderer_use(&entityRenderer->crowd, MODEL_SPIT, before, now, room + GPU_CROWD_MAX_BULLETS,
		gpuCrowd->spits_on ? GPU_CROWD_MAX_SPITS : 0);
	crowd_renderer_use(&entityRenderer->crowd, MODEL_BODY, before, now, gpuCrowd->tick.first_body, gpu_crowd_bodies(gpuCrowd));
	if (params.run_seconds <= 0)
		return;
	float gpu = 0;
	for (double pass : gpuCrowd->pass_us)
		gpu += pass / 1000;
	tickTimes.push_back(std::chrono::duration<float, std::milli>(std::chrono::steady_clock::now() - start).count());
	gpuTickTimes.push_back(gpu);
}

/* run.walk: so that what aims at the player can miss */
void Game::walk()
{
	const std::chrono::duration<float> age = std::chrono::steady_clock::now() - runStart;
	const float	turn = age.count() * 3 / params.run_walk;

	player->SetPosition(glm::vec3(params.player.start.x + params.run_walk * std::sin(turn), 0,
		params.player.start.y + params.run_walk * (std::cos(turn) - 1)));
}

/*
run.fight: 20 shotgun shots per second all around the player, and with 2, 4 bombs: their smoke hides nearly everything. As in bench/stress_bench.cpp.
*/
void Game::fight()
{
	const std::chrono::duration<float> age = std::chrono::steady_clock::now() - runStart;

	if (age.count() < fightTicks * ECS_DT)
		return;
	const int		tick = fightTicks++;
	const glm::vec3	position = player->GetPosition();
	const glm::vec2	center(position.x, position.z);
	const float		turn = tick * 0.37f, bomb_turn = tick * 1.11f;
	t_shot			shot = {};

	/* a disc of walkers has a hole of a tenth of its surface around the player: they would need minutes to arrive */
	const float hole = std::sqrt(0.1f);
	if (tick == 0)
		for (int i = 1; i <= 2; i++)
			ecs_send_walkers(ecs, params.entities_count * std::pow(0.1f, i), center, params.entities_radius * std::pow(hole, i));
	shot.pos = center;
	shot.dir = glm::vec2(std::cos(turn), std::sin(turn));
	shot.muzzle = glm::vec3(shot.dir.x, GUN_HEIGHT, shot.dir.y);
	shot.bullets = 8;
	shot.spread = 0.2f;
	shot.speed = 60;
	shot.range = 40;
	shot.damage = 30;
	ecs_send_shot(ecs, &shot);
	if (params.run_fight > 1 && tick % 5 == 0)
		ecs_send_bomb(ecs, center + (4.0f + tick % 12) * glm::vec2(std::cos(bomb_turn), std::sin(bomb_turn)));
}

/*
The last tick, and how far we are after it: 0 where they were before it, 1 where they are now.
*/
const t_snapshot *Game::readEntities(float *blend)
{
	const t_snapshot *snapshot = ecs_read_snapshot(ecs, blend);

	if (gpuCrowd)
		*blend = std::min(1.0f, tickAge / ECS_DT);
	return snapshot;
}

/* early: seconds before the end */
bool Game::runIsOver(float early)
{
	const std::chrono::duration<float> age = std::chrono::steady_clock::now() - runStart;

	return params.run_seconds > 0 && age.count() > params.run_seconds - early;
}

static void	print_times(const char *name, std::vector<float> times)
{
	/* only the second half: the world is loading at the start */
	times.erase(times.begin(), times.begin() + times.size() / 2);
	if (times.empty())
		return;
	float sum = 0;
	for (float time : times)
		sum += time;
	std::sort(times.begin(), times.end());
	printf("%-10s mean %.2f ms, 95%% %.2f, max %.2f (%zu)\n", name, sum / times.size(),
		times[(times.size() - 1) * 95 / 100], times.back(), times.size());
}

/* Without the menu. OpenGL starts at the bottom, a .ppm at the top */
void Game::savePicture()
{
	std::vector<unsigned char>	pixels(DEFAULT_WINDOW_WIDTH * DEFAULT_WINDOW_HEIGHT * 3);
	std::ofstream				file(params.run_picture, std::ios::binary);

	glPixelStorei(GL_PACK_ALIGNMENT, 1);
	glReadPixels(0, 0, DEFAULT_WINDOW_WIDTH, DEFAULT_WINDOW_HEIGHT, GL_RGB, GL_UNSIGNED_BYTE, pixels.data());
	file << "P6 " << DEFAULT_WINDOW_WIDTH << " " << DEFAULT_WINDOW_HEIGHT << " 255\n";
	for (int y = DEFAULT_WINDOW_HEIGHT - 1; y >= 0; y--)
		file.write((const char *)&pixels[y * DEFAULT_WINDOW_WIDTH * 3], DEFAULT_WINDOW_WIDTH * 3);
	params.run_picture = "";		// only once
}

void Game::printTimes()
{
	if (params.run_seconds <= 0)
		return;
	print_times("frame", frameTimes);
	print_times("tick, CPU", tickTimes);
	print_times("tick, GPU", gpuTickTimes);
	for (int i = 0; i < PASS_COUNT && gpuCrowd; i++)
		printf("%s %.2f%s", g_pass_names[i], gpuCrowd->pass_us[i] / 1000, i < PASS_COUNT - 1 ? ", " : " (last tick)\n");
	if (gpuCrowd)
		printf("walkers    %d alive, %u dead\n", gpu_crowd_alive(gpuCrowd), gpuCrowd->events.death_count);
	printf("player     %.0f health, died %d times\n", player->GetHealth(), player->GetDeaths());
	printf("drawn      %d entities, %d chunks of %d\n", entityRenderer->crowd.drawn, vao_drawn, vao_counter);
}

void Game::spawnWalkers(int count, float radius)
{
	const glm::vec3 position = player->GetPosition();

	ecs_send_walkers(ecs, count, glm::vec2(position.x, position.z), radius);
}

/*
ImGui needs both its GLFW and OpenGL backends:
GLFW handles window input and events, while the OpenGL backend renders the interface.
*/
void Game::setupUI()
{

	IMGUI_CHECKVERSION();
    ImGui::CreateContext();
    ImGuiIO& io = ImGui::GetIO(); (void)io;

    ImGui::StyleColorsDark(); // Optional

	const GLubyte* version = glGetString(GL_SHADING_LANGUAGE_VERSION);
    if (version) {
        std::cout << "GLSL version: " << version << std::endl;
    } else {
        std::cout << "Failed to get GLSL version (no GL context?)" << std::endl;
    }

    ImGui_ImplGlfw_InitForOpenGL(window->GetWindow(), true);
    ImGui_ImplOpenGL3_Init("#version 330 core");

	seedUI = chunkInstanciator->getCurrentSeed();
}


void Game::manageVAO()
{
	const std::size_t maxVaoDeletionsPerFrame = 128;
	const std::size_t maxVaoAdditionsPerFrame = 32;
	std::deque<vao_delete_operation> pendingDeletions;
	std::deque<info_VAO*> pendingAdditions;
	std::map<std::pair<int, int>, std::uint64_t> deletionSequences;
	{
		std::unique_lock<std::mutex> deletionsLock(dequeueDeleteVAO_mutex, std::defer_lock);
		std::unique_lock<std::mutex> additionsLock(dequeueVAO_mutex, std::defer_lock);
		std::lock(deletionsLock, additionsLock);

		for (std::size_t i = 0;
			i < maxVaoDeletionsPerFrame && !dequeueDeleteVAO.empty();
			++i)
		{
			pendingDeletions.push_back(dequeueDeleteVAO.front());
			dequeueDeleteVAO.pop_front();
		}

		for (const vao_delete_operation &deletion : pendingDeletions)
		{
			const std::pair<int, int> pos(deletion.pos.x, deletion.pos.y);
			auto latest = deletionSequences.find(pos);
			if (latest == deletionSequences.end() || latest->second < deletion.sequence)
				deletionSequences[pos] = deletion.sequence;
		}

		for (auto addition = dequeueVAO.begin(); addition != dequeueVAO.end();)
		{
			if (!*addition)
			{
				addition = dequeueVAO.erase(addition);
				continue;
			}

			const std::pair<int, int> pos((*addition)->pos.x, (*addition)->pos.y);
			auto deletion = deletionSequences.find(pos);
			if (deletion != deletionSequences.end()
				&& deletion->second > (*addition)->sequence)
			{
				delete *addition;
				addition = dequeueVAO.erase(addition);
			}
			else
			{
				++addition;
			}
		}

		for (std::size_t i = 0;
			i < maxVaoAdditionsPerFrame && !dequeueVAO.empty();
			++i)
		{
			pendingAdditions.push_back(dequeueVAO.front());
			dequeueVAO.pop_front();
		}
	}

	int deletions = 0;
	while (!pendingDeletions.empty())
	{
		const vao_delete_operation deletion = pendingDeletions.front();
		pendingDeletions.pop_front();
		const std::pair<int, int> pos(deletion.pos.x, deletion.pos.y);
		auto existing = pos_to_vao.find(pos);
		if (existing != pos_to_vao.end()
			&& deletion.sequence > existing->second.sequence)
		{
			chunk_meshes_remove(&chunkMeshes, existing->second.VAO);
			pos_to_vao.erase(existing);
			++deletions;
		}
	}
	vao_counter -= deletions;

	int additions = 0;
	while (!pendingAdditions.empty())
	{
		std::unique_ptr<info_VAO> info(pendingAdditions.front());
		pendingAdditions.pop_front();
		if (!info)
			continue;

		const std::pair<int, int> pos(info->pos.x, info->pos.y);
		auto existing = pos_to_vao.find(pos);
		if (existing != pos_to_vao.end()
			&& existing->second.sequence >= info->sequence)
			continue;

		auto pendingDeletion = deletionSequences.find(pos);
		if (pendingDeletion != deletionSequences.end()
			&& pendingDeletion->second > info->sequence)
			continue;

		{
			std::lock_guard<std::mutex> lock(dequeueDeleteVAO_mutex);
			const bool isPendingDeletion = std::any_of(
				dequeueDeleteVAO.begin(),
				dequeueDeleteVAO.end(),
				[&info](const vao_delete_operation &deletion)
				{
					return deletion.pos.x == info->pos.x
						&& deletion.pos.y == info->pos.y
						&& deletion.sequence > info->sequence;
				});
			if (isPendingDeletion)
				continue;
		}

		const u_int VAO_id = chunk_meshes_add(&chunkMeshes, info.get());

		existing = pos_to_vao.find(pos);
		if (existing != pos_to_vao.end())
		{
			const u_int oldVAO = existing->second.VAO;
			existing->second = {VAO_id, info->sequence};
			chunk_meshes_remove(&chunkMeshes, oldVAO);
		}
		else
		{
			pos_to_vao.emplace(pos, VAO_data{VAO_id, info->sequence});
			++additions;
		}
	}
	vao_counter += additions;
}

/*
The gun and its magazine, at the bottom of the window. The mouse goes through it.
*/
void Game::drawGunUI()
{
	const t_guns &guns = player->GetGuns();
	const t_gun_info &gun = guns.info[guns.current];
	const ImGuiViewport *viewport = ImGui::GetMainViewport();
	const ImVec2 bottom(viewport->WorkPos.x + viewport->WorkSize.x / 2, viewport->WorkPos.y + viewport->WorkSize.y - 20);

	ImGui::SetNextWindowPos(bottom, ImGuiCond_Always, ImVec2(0.5f, 1));
	ImGui::SetNextWindowBgAlpha(0.6f);
	ImGui::Begin("Gun", nullptr, ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoInputs | ImGuiWindowFlags_NoNav
		| ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoFocusOnAppearing);
	for (int i = 0; i < GUN_COUNT; i++)
	{
		if (i > 0)
			ImGui::SameLine();
		if (i == guns.current)
			ImGui::Text("[%s]", guns.info[i].name);
		else
			ImGui::TextDisabled(" %s ", guns.info[i].name);
	}
	/* the bar is the magazine, or the progress of the reload */
	const float full = guns.reload > 0 ? 1 - guns.reload / gun.reload
		: static_cast<float>(guns.ammo[guns.current]) / gun.magazine;
	const std::string text = guns.reload > 0 ? "Reloading"
		: std::to_string(guns.ammo[guns.current]) + " / " + std::to_string(gun.magazine);
	ImGui::ProgressBar(full, ImVec2(260, 0), text.c_str());
	if (params.ecs.walker_damage > 0 || params.ecs.spitters > 0)
	{
		ImGui::PushStyleColor(ImGuiCol_PlotHistogram, ImVec4(0.6f, 0.08f, 0.05f, 1));
		ImGui::ProgressBar(player->GetHealth() / player->GetMaxHealth(), ImVec2(260, 0), "Health");
		ImGui::PopStyleColor();
	}
	ImGui::End();
}

void Game::manageUI()
{
	drawGunUI();
	ImGui::Begin("This is nice UI", nullptr, ImGuiWindowFlags_AlwaysAutoResize);

	ImGui::Text("FPS: %d", fpsCounter);
	const glm::vec3 cameraPosition = camera->GetPosition(player->GetPosition());
	ImGui::Text("Camera Position: (%.2f, %.2f, %.2f)", cameraPosition.x, cameraPosition.y, cameraPosition.z);
	ImGui::Text("Seed: %ld", chunkInstanciator->getCurrentSeed());
	ImGui::Text("Entities drawn: %d / %d", entityRenderer->crowd.drawn, entityRenderer->crowd.total);
	ImGui::Text("Bodies on the ground: %d", ragdolls->count);
	ImGui::Text("VAOs drawn: %d / %d", vao_drawn, vao_counter);
	/* keep drawing what was seen at that moment: move the camera to look at what is culled */
	ImGui::Checkbox("Freeze culling", &freezeFrustum);

	if (ImGui::CollapsingHeader("Actions"))
	{
		if (ImGui::Button("Unload all chunks"))
			chunkInstanciator->unloadAllChunks();
		
		
		
		ImGui::DragScalar("Seed", ImGuiDataType_S64, &seedUI, 0.1f);
		ImGui::Checkbox("Instant update seed", &instantChange);
		if (instantChange || ImGui::Button("Change seed"))
		{
			chunkInstanciator->changeSeed(seedUI);
		}

		ImGui::DragInt("Render distance", &renderDistance, 0.1f, 1, 100);
		if (ImGui::Button("Change render distance"))
		{
			chunkInstanciator->changeRenderDistance(renderDistance);
		}
		
		
		if (ImGui::Button("Switch cursors mode"))
		window->switchCursorMode();
	}

	if (model_mesh && ImGui::CollapsingHeader("Mesh"))
	{
		if (ImGui::DragFloat("Scale", &modelScale, 0.01f, 0.1f, 20.0f))
			modelGroundOffsetDirty = true;
		if (ImGui::DragFloat3("Rotation (degrees)", glm::value_ptr(modelRotation), 1.0f, -360.0f, 360.0f))
			modelGroundOffsetDirty = true;
	}

	if (ImGui::CollapsingHeader("Sun"))
	{
		ImGui::SliderFloat("Direction", &sun.azimuth, 0, 360, "%.0f deg");
		ImGui::SliderFloat("Height", &sun.elevation, SUN_MIN_ELEVATION, 90, "%.0f deg");
		ImGui::SliderFloat("Strength", &sun.strength, 0, 8);
		ImGui::SliderFloat("Ambient light", &sun.ambient, 0, 4);
		ImGui::ColorEdit3("Color", &sun.color.x);
		ImGui::ColorEdit3("Sky light", &sun.sky_color.x);
		ImGui::Checkbox("Shadows", &sun.shadows);
		ImGui::SliderFloat("Shadow distance", &sun.shadow_distance, 0, 500,
			sun.shadow_distance > 0 ? "%.0f blocks" : "no limit");
	}

	if (ImGui::CollapsingHeader("Look"))
	{
		ImGui::SliderFloat("Exposure", &look.exposure, 0.1f, 4);
		ImGui::SliderFloat("Contrast", &look.contrast, 0.5f, 2);
		ImGui::SliderFloat("Saturation", &look.saturation, 0, 1.5f);
		ImGui::SliderFloat("Dark corners", &look.vignette, 0, 1);
		ImGui::SliderFloat("Grain", &look.grain, 0, 0.2f);
		ImGui::ColorEdit3("Fog color", &look.fog_color.x);
		ImGui::SliderFloat("Fog", &look.fog_density, 0, 0.1f, "%.3f");
		ImGui::SliderFloat("Sky", &look.sky, 0, 2);
		ImGui::ColorEdit3("Ground color", &look.ground_color.x);
		ImGui::SliderFloat("Wetness", &look.wetness, 0, 1);
		ImGui::ColorEdit3("Stone color", &look.stone_color.x);
		ImGui::SliderFloat("Bricks", &look.bricks, 0, 1);
		ImGui::SliderFloat("Relief", &look.relief, 0, 3);
	}

	if (ImGui::CollapsingHeader("Gas"))
	{
		const glm::vec3 above = player->GetPosition() + glm::vec3(0, 1.5f, 0);

		ImGui::Text("Balls drawn: %d", gasRenderer->drawn);
		if (ImGui::BeginCombo("Type", g_gases[gasType].name))
		{
			for (int i = 0; i < GAS_COUNT; i++)
				if (ImGui::Selectable(g_gases[i].name, i == gasType))
					gasType = i;
			ImGui::EndCombo();
		}
		ImGui::SliderFloat("Size", &gasSize, 0.1f, 10);
		if (ImGui::Button("Burst"))
			gas_burst(gas, gasType, above, gasSize, 20);
		ImGui::SameLine();
		/* it stays where the player was */
		if (ImGui::Checkbox("Source here", &gasSource) && gasSource)
			gasSourcePosition = above;
		ImGui::SameLine();
		if (ImGui::Button("Clear"))
			gas_clear(gas);
		ImGui::SliderInt("Clouds", &gas->settings.clouds, 0, GAS_MAX_CLOUDS);
		ImGui::SliderFloat("Cloud height", &gas->settings.cloud_height, 10, 400, "%.0f blocks");
		ImGui::SliderFloat2("Wind", &gas->settings.wind.x, -10, 10);
	}

	if (ImGui::CollapsingHeader("Entities"))
	{
		ImGui::DragInt("Count", &spawnCount, 10, 1, gpuCrowd ? gpuCrowd->tick.capacity : ECS_MAX_ENTITIES);
		if (ImGui::Button("Spawn"))
			spawnWalkers(spawnCount, 40);
		ImGui::SameLine();
		if (ImGui::Button("Remove all"))
			ecs_send_clear(ecs);

		bool changed = ImGui::Combo("Chase", &params.ecs.chase, "straight\0flow field\0");
		changed |= ImGui::SliderInt("Flow radius", &params.ecs.flow_radius, FLOW_MIN_RADIUS, FLOW_MAX_RADIUS);
		changed |= ImGui::SliderInt("Spitters, %", &params.ecs.spitters, 0, 100, "%d");
		changed |= ImGui::SliderFloat("Puddles, seconds", &params.ecs.puddle_time, 0, 20);
		changed |= ImGui::SliderFloat("Climb out, seconds", &params.ecs.rise_time, 0, 10);
		changed |= ImGui::SliderFloat("Stagger, seconds", &params.ecs.stagger_time, 0, 2);
		changed |= ImGui::SliderInt("Rivals, %", &params.ecs.rivals, 0, 100, "%d");
		changed |= ImGui::SliderFloat("Poison of the bombs, hp/s", &params.ecs.poison_damage, 0, 200);
		changed |= ImGui::SliderInt("Afraid of the poison, %", &params.ecs.wary, 0, 100);
		changed |= ImGui::SliderFloat("Poison, seconds", &params.ecs.poison_time, 0.1f, 60);
		changed |= ImGui::SliderFloat("Rivals hunt, blocks", &params.ecs.hunt_range, 0, HUNT_MOST);
		changed |= ImGui::SliderInt("Leapers, %", &params.ecs.leapers, 0, 100);
		changed |= ImGui::SliderInt("Healers, %", &params.ecs.healers, 0, 100, "%d");
		changed |= ImGui::SliderInt("Exploders, %", &params.ecs.exploders, 0, 100, "%d");
		changed |= ImGui::SliderFloat("Fire, seconds", &params.ecs.burn_time, 0, 20);
		changed |= ImGui::SliderFloat("Fire, spread", &params.ecs.burn_spread, 0, 20);
		changed |= ImGui::SliderInt("Far flow radius", &params.ecs.flow_far, 0, FLOW_FAR_RADIUS);
		if (changed)
			ecs_send_settings(ecs, params.ecs);
	}

	player->DrawUI();
	camera->DrawUI();

	
	ImGui::Text("Toogle free mouse: Press left.ALT");
	if (ImGui::CollapsingHeader("Inputs"))
	{
		ImGui::Text("WASD: Move player (normal cursor) / camera (disabled cursor)");
		ImGui::Text("Left click: Shoot at the cursor (hold it with the rifle)");
		ImGui::Text("R: Reload");
		ImGui::Text("Mouse wheel: Change gun (normal cursor) / zoom (free camera)");
		ImGui::Text("Space / Left Control: Zoom in / out (normal cursor); move up / down (free camera)");
		ImGui::Text("Left Shift: Sprint");
		ImGui::Text("E: Trigger explosion");
		ImGui::Text("B: Place a bomb");
		ImGui::Text("Left ALT: Toggle free mouse");
	}


	ImGui::End();
}


/*
A texture as large as the window, to draw in it.
*/
static GLuint	create_target(GLint internal_format, GLenum format)
{
	GLuint texture;

	glGenTextures(1, &texture);
	glBindTexture(GL_TEXTURE_2D, texture);
	glTexImage2D(GL_TEXTURE_2D, 0, internal_format, DEFAULT_WINDOW_WIDTH, DEFAULT_WINDOW_HEIGHT, 0, format, GL_FLOAT, nullptr);
	glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
	glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
	glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
	glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
	glBindTexture(GL_TEXTURE_2D, 0);
	return texture;
}

/*
The scene is drawn in there first: the gas reads its depth, then look_finish makes the final image from its light.
*/
void Game::createSceneBuffer()
{
	sceneColor = create_target(GL_RGBA32F, GL_RGBA);
	sceneDepth = create_target(GL_DEPTH_COMPONENT, GL_DEPTH_COMPONENT);

	glGenFramebuffers(1, &sceneFBO);
	glBindFramebuffer(GL_FRAMEBUFFER, sceneFBO);
	glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, sceneColor, 0);
	glFramebufferTexture2D(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_TEXTURE_2D, sceneDepth, 0);
	if (glCheckFramebufferStatus(GL_FRAMEBUFFER) != GL_FRAMEBUFFER_COMPLETE)
		std::cerr << "scene: incomplete framebuffer" << std::endl;
	glBindFramebuffer(GL_FRAMEBUFFER, 0);
}
