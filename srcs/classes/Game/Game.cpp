#include <classes/Game/Game.hpp>
#include <classes/Game/mesh.hpp>
#include <classes/Game/Simulation.hpp>
#include <classes/World/Chunk2D.hpp>
#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstddef>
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
	renderDistance = params.world_render_distance;
	modelScale = params.objects_model_scale;
	sun = params.sun;
	look = params.look;
	Chunk2D::stonePercent = params.world_stone_percent;

	window = new Window("Minecraft", DrawMode::FILL);
	inputHandler = new InputHandler(window->GetWindow());
	camera = new Camera(window);
	camera->ApplyParams(params);
	player = new Player(window, *camera);
	player->ApplyParams(params);

	/*
	Register the player and camera as input receivers, keeping their input
	handling separate from the game loop and rendering responsibilities.
	*/
	inputHandler->AddCallback(player);
	inputHandler->AddCallback(camera);
	inputHandler->AddCallback((I_Input*)window);
	shaderHandler = new ShaderHandler("shaders");
	

	/*
	A VAO stores the informations of triangles to be drawn
	(vertices (= points), indices to use per triangle, textures positions, etc).
	in a VAO there is a Vertex Buffer Object (VBO) that stores the vertices and an Element Buffer Object (EBO) that stores the indices.
	*/
	vertexArrayObjectHandler = new VertexArrayObjectHandler();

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
	chunkInstanciator = new ChunkInstanciator(renderDistance, player->GetPosition(), player->GetPositionMutex(),
													dequeueVAO, dequeueVAO_mutex,
													dequeueDeleteVAO, dequeueDeleteVAO_mutex,
													endThreads, endThreads_mutex,
													casse_block,
													displayDistance);


	if (params.world_seed != 0)
		chunkInstanciator->changeSeed(params.world_seed);
	player->SetupChunks(chunkInstanciator->getTabChunks(), chunkInstanciator->getTabChunks_mutex());

	setupECS();
	shadow_maps_create(&shadows, params.shadow_map_size);





	/*
	This setup creates the framebuffer targets and OpenGL state used by the
	compute-shader post-processing pass.
	*/
	tmpSetupComputeShader();

	gas = gas_create();
	gas->cloud_count = params.gas_clouds;
	gas->cloud_height = params.gas_cloud_height;
	windUI = params.gas_wind;
	gasRenderer = gas_renderer_create(shaderHandler->GetShader("gas"), frontColorTexture, frontDepthTexture);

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
	if (frontGroundFBO)
		glDeleteFramebuffers(1, &frontGroundFBO);
	if (backgroundFBO)
		glDeleteFramebuffers(1, &backgroundFBO);
	if (outFBO)
		glDeleteFramebuffers(1, &outFBO);
	glDeleteTextures(1, &frontColorTexture);
	glDeleteTextures(1, &frontDepthTexture);
	glDeleteTextures(1, &backColorTexture);
	glDeleteTextures(1, &backDepthTexture);
	glDeleteTextures(1, &outTexture);

	entity_renderer_free(entityRenderer);
	ragdolls_free(ragdolls);
	shadow_maps_free(&shadows);
	gas_renderer_free(gasRenderer);
	gas_free(gas);
	ecs_free(ecs);
	delete player_model_VAO;
	delete model_mesh;
	delete skyBox;
	delete chunkInstanciator;
	delete vertexArrayObjectHandler;
	delete player;
	delete camera;
	delete inputHandler;
	delete shaderHandler;
	delete window;
	std::cout << "end game destructor" << std::endl;
}

void Game::StartLoop() {
	std::chrono::steady_clock::time_point begin = std::chrono::steady_clock::now();
	u_int fps = 0;

	std::thread chunkThread(&ChunkInstanciator::update, chunkInstanciator);
	std::thread ecsThread(ecs_run, ecs);
	
	static auto lastTime = std::chrono::steady_clock::now();

	while(window->ShouldContinue())
	{
		fps++;
		Loop();

		//fps
		auto now = std::chrono::steady_clock::now();
		float deltaSeconds = std::chrono::duration<float>(now - lastTime).count();
		lastTime = now;

		fpsCounter = 1.0f / deltaSeconds;
	}

	/*
	Signal the worker before joining so it has a chance to finish safely,
	instead of destroying shared state while update() is still running.
	*/
	endThreads_mutex.lock();
	endThreads = true;
	endThreads_mutex.unlock();
	ecs_stop(ecs);
	
	std::cout << "Joining threads..." << std::endl;
	ecsThread.join();
	chunkThread.join();
}

void Game::drawUI()
{
	ImGui_ImplOpenGL3_RenderDrawData(ImGui::GetDrawData());
}

/*
One frame. The order matters:
- the aim comes before the input, so a click shoots at what is under the cursor now
- the frustum comes before the shadows, which only cover what the camera sees
- the gas comes after everything solid, it reads their depth
*/
void Game::Loop() {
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
	drawShadows(playerPosition, proj);

	glBindFramebuffer(GL_FRAMEBUFFER, frontGroundFBO);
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
	shaderHandler->Use("default_texture");
	if (Shader::GetActiveShader()) {
		Shader::GetActiveShader()->Setmat4("matrix", matrix);
		look_send(&look, Shader::GetActiveShader(), cameraPosition, playerPosition);
		look_send_blocks(&lookRenderer, &look, Shader::GetActiveShader());
		sun_send(&shadows, &sun, Shader::GetActiveShader());
	}
	draw();

	sun_send(&shadows, &sun, entityRenderer->shader);
	look_send(&look, entityRenderer->shader, cameraPosition, playerPosition);
	entity_renderer_draw(entityRenderer, ecs, view, proj, &frustum);
	sun_send(&shadows, &sun, entityRenderer->ragdoll_shader);
	look_send(&look, entityRenderer->ragdoll_shader, cameraPosition, playerPosition);
	entity_renderer_draw_ragdolls(entityRenderer, ragdolls, matrix, &frustum);
	if (model_mesh)
		drawPlayerObject(playerPosition, view, proj);
	else
	{
		sun_send(&shadows, &sun, entityRenderer->player_shader);
		look_send(&look, entityRenderer->player_shader, cameraPosition, playerPosition);
		entity_renderer_draw_player(entityRenderer, &playerBody, view, proj);
	}

	/* after everything solid: we see through it */
	updateGas();
	sun_send(&shadows, &sun, gasRenderer->shader);
	look_send(&look, gasRenderer->shader, cameraPosition, playerPosition);
	gas_renderer_draw(gasRenderer, gas, &frustum, view, proj, cameraPosition,
		glm::normalize(camera->GetDirection()));

	//tmpuseComputeShader();

	/* from the light to the colors of the screen: exposure, contrast, grain... */
	glBindFramebuffer(GL_FRAMEBUFFER, 0);
	glDrawBuffer(GL_BACK);
	look_finish(&lookRenderer, &look, shaderHandler->GetShader("post"), frontColorTexture);

	drawUI();
	window->SwapBuffersAndPollEvents();
}

/*
Load the 3D object drawn in place of the character.
*/
void Game::loadPlayerObject()
{
	model_mesh = new mesh(params.objects_player_model.c_str());
	// model_mesh = new mesh("object3d/big-objects-ignore/ship_pinnace_4k.obj");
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
	sun_send(&shadows, &sun, Shader::GetActiveShader());
	look_send(&look, Shader::GetActiveShader(), camera->GetPosition(playerPosition), playerPosition);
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
Move the body of the character, with the time since the last frame.
*/
void Game::animatePlayer(const glm::vec3 &playerPosition)
{
	const auto	now = std::chrono::steady_clock::now();
	const float	dt = std::min(0.1f, std::chrono::duration<float>(now - playerAnimTime).count());

	playerAnimTime = now;
	player_anim_update(&playerAnim, playerPosition, player->GetFacingDirection(), player->GetBombsPlaced(), dt);
	player_anim_guns(&playerAnim, &player->GetGuns(), player->IsAiming(), dt);
	player_anim_body(&playerAnim, &playerBody);
}

/*
The bodies of the dead walkers fall, with the time since the last frame.
*/
void Game::updateRagdolls()
{
	const auto	now = std::chrono::steady_clock::now();
	const float	dt = std::min(0.1f, std::chrono::duration<float>(now - ragdollTime).count());
	float		blend;

	ragdollTime = now;
	ragdolls_follow_ecs(ragdolls, ecs_read_snapshot(ecs, &blend));
	ragdolls_update(ragdolls, dt);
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
Draw the depth of everything that can shade what the camera sees, from the sun.
*/
void Game::drawShadows(const glm::vec3 &playerPosition, const glm::mat4 &proj)
{
	/* the chunks store the height in z (see chunk_to_world) */
	const glm::mat4 chunkToWorld(
		1, 0, 0, 0,
		0, 0, 1, 0,
		0, 1, 0, 0,
		0, 0, 0, 1);

	if (!sun.shadows)
		return;

	t_viewer viewer;
	viewer.position = camera->GetPosition(playerPosition);
	viewer.direction = glm::normalize(camera->GetDirection());
	viewer.spread = viewer_spread(proj);
	const glm::vec2 depths = vertexArrayObjectHandler->SeenDepths(frustum, viewer.position, viewer.direction);
	/* the player and the entities can stand out of the box of their chunk */
	viewer.near = std::max(0.0f, depths.x - 4);
	viewer.far = depths.y + 4;
	shadow_maps_update(&shadows, &sun, &viewer);

	Shader *shader = shaderHandler->GetShader("shadow");
	for (int i = 0; i < SUN_MAPS; i++)
	{
		const t_sun_map &map = shadows.maps[i];

		shadow_map_begin(&shadows, i);
		shader->Use();
		shader->Setmat4("matrix", map.matrix * chunkToWorld);
		vertexArrayObjectHandler->DrawAll(0, map.frustum);

		if (model_mesh)
		{
			shader->Setmat4("matrix", map.matrix * playerModelMatrix(playerPosition));
			glBindVertexArray(player_model_VAO->GetVAO());
			glDrawElements(GL_TRIANGLES, static_cast<GLsizei>(player_model_VAO->GetIndicesSize()), GL_UNSIGNED_INT, nullptr);
			glBindVertexArray(0);
		}
		else
			entity_renderer_draw_player_shadow(entityRenderer, &playerBody, map.matrix);

		entity_renderer_draw_shadows(entityRenderer, ecs, map.matrix, &map.frustum);
		entity_renderer_draw_ragdoll_shadows(entityRenderer, ragdolls, map.matrix, &map.frustum);
	}
	shadow_map_end();
}

/*
Move the gas, with the time since the last frame.
*/
void Game::updateGas()
{
	const auto	now = std::chrono::steady_clock::now();
	/* not more than 0.1 s at once, after a freeze */
	const float	dt = std::min(0.1f, std::chrono::duration<float>(now - gasTime).count());
	float		blend;

	gasTime = now;
	gas_follow_ecs(gas, ecs_read_snapshot(ecs, &blend), dt);
	/* the number of shots changed: there was one in this frame */
	const t_guns &guns = player->GetGuns();
	if (guns.shots != shotsSeen)
		gas_gunshot(gas, playerBody.muzzle, player->GetFacingDirection());
	shotsSeen = guns.shots;
	if (gasSource)
		gas_source(gas, gasType, gasSourcePosition, gasSize, 15, dt);
	gas_update(gas, dt);
}

void Game::draw()
{
	vao_drawn = vertexArrayObjectHandler->DrawAll(0, frustum);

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
	entityRenderer = entity_renderer_create(shaderHandler->GetShader("entity"),
		shaderHandler->GetShader("entity_shadow"),
		shaderHandler->GetShader("player"), shaderHandler->GetShader("player_shadow"),
		shaderHandler->GetShader("ragdoll"), shaderHandler->GetShader("ragdoll_shadow"));
	ragdolls = ragdolls_create(terrain_from_chunks(&chunkMap), &params.ragdolls);
	player->SetupECS(ecs);
	/* the ECS thread is not running yet: the entities can be placed directly */
	spawnCount = std::max(1, params.entities_count);
	Simulation::spawnEntities(ecs, params, chunkInstanciator->getCurrentSeed());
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
			vertexArrayObjectHandler->RemoveVAO(existing->second.VAO);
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

		t_vertexData dataStruct = {
			info->vertices.empty() ? nullptr : info->vertices.data(),
			info->vertices.size()
		};
		VertexArrayObject *VAO = new VertexArrayObject(
			new VertexBufferObject(dataStruct),
			new ElementBufferObject(info->indices),
			shaderHandler->GetShader("default_texture"));
		VAO->bounds = info->bounds;
		const u_int VAO_id = vertexArrayObjectHandler->AddVAO(VAO);

		existing = pos_to_vao.find(pos);
		if (existing != pos_to_vao.end())
		{
			const u_int oldVAO = existing->second.VAO;
			existing->second = {VAO_id, info->sequence};
			vertexArrayObjectHandler->RemoveVAO(oldVAO);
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
	ImGui::End();
}

void Game::manageUI()
{
	/*
		Render distance
		Seed
		Speed
		Number of Entities
		Chunk Type
		
	
	
	*/
	drawGunUI();
	ImGui::Begin("This is nice UI", nullptr, ImGuiWindowFlags_AlwaysAutoResize);;

	ImGui::Text("FPS: %d", fpsCounter);
	const glm::vec3 cameraPosition = camera->GetPosition(player->GetPosition());
	ImGui::Text("Camera Position: (%.2f, %.2f, %.2f)", cameraPosition.x, cameraPosition.y, cameraPosition.z);
	ImGui::Text("Seed: %ld", chunkInstanciator->getCurrentSeed());
	ImGui::Text("Entities drawn: %d / %d", entityRenderer->drawn, entityRenderer->total);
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
			// currentDisplayDistance = 0.f;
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
		ImGui::SliderInt("Clouds", &gas->cloud_count, 0, GAS_MAX_CLOUDS);
		ImGui::SliderFloat("Cloud height", &gas->cloud_height, 10, 400, "%.0f blocks");
		ImGui::SliderFloat2("Wind", &windUI.x, -10, 10);
		gas->wind = glm::vec3(windUI.x, 0, windUI.y);
	}

	if (ImGui::CollapsingHeader("Entities"))
	{
		ImGui::DragInt("Count", &spawnCount, 1, 1, 1000);
		if (ImGui::Button("Spawn"))
			spawnWalkers(spawnCount, 40);
		ImGui::SameLine();
		if (ImGui::Button("Remove all"))
			ecs_send_clear(ecs);

		bool changed = ImGui::Combo("Chase", &params.ecs.chase, "straight\0flow field\0");
		changed |= ImGui::SliderInt("Flow radius", &params.ecs.flow_radius, 16, FLOW_MAX_RADIUS);
		if (changed)
			ecs_send_chase(ecs, params.ecs.chase, params.ecs.flow_radius);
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


void Game::tmpSetupComputeShader()
{
	// configure compute shader

	/*
	The front target stores the scene color and depth before post-processing.
	THIS IS NOT USED ANYMORE
	*/
    glGenFramebuffers(1, &frontGroundFBO);
    glBindFramebuffer(GL_FRAMEBUFFER, frontGroundFBO);

    glGenTextures(1, &frontColorTexture);
    glBindTexture(GL_TEXTURE_2D, frontColorTexture);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA32F, DEFAULT_WINDOW_WIDTH, DEFAULT_WINDOW_HEIGHT, 0, GL_RGBA, GL_FLOAT, nullptr);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, frontColorTexture, 0);

    glGenTextures(1, &frontDepthTexture);
    glBindTexture(GL_TEXTURE_2D, frontDepthTexture);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_DEPTH_COMPONENT,  DEFAULT_WINDOW_WIDTH, DEFAULT_WINDOW_HEIGHT, 0, GL_DEPTH_COMPONENT, GL_FLOAT, nullptr);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_TEXTURE_2D, frontDepthTexture, 0);

    GLenum drawBuffers[] = { GL_COLOR_ATTACHMENT0 };
    glDrawBuffers(1, drawBuffers);

    GLenum status = glCheckFramebufferStatus(GL_FRAMEBUFFER);
  

    glBindTexture(GL_TEXTURE_2D, 0);
    glBindFramebuffer(GL_FRAMEBUFFER, 0);

    // Setup backgroundFBO (backColorTexture, backDepthTexture)
	/*
	The background target provides the second depth/color reference used by
	the compute pass when deciding how to blend the frame.
	*/
    glGenFramebuffers(1, &backgroundFBO);
    glBindFramebuffer(GL_FRAMEBUFFER, backgroundFBO);

    glGenTextures(1, &backColorTexture);
    glBindTexture(GL_TEXTURE_2D, backColorTexture);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA32F,  DEFAULT_WINDOW_WIDTH, DEFAULT_WINDOW_HEIGHT, 0, GL_RGBA, GL_FLOAT, nullptr);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, backColorTexture, 0);

    glGenTextures(1, &backDepthTexture);
    glBindTexture(GL_TEXTURE_2D, backDepthTexture);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_DEPTH_COMPONENT,  DEFAULT_WINDOW_WIDTH, DEFAULT_WINDOW_HEIGHT, 0, GL_DEPTH_COMPONENT, GL_FLOAT, nullptr);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_TEXTURE_2D, backDepthTexture, 0);

    glDrawBuffers(1, drawBuffers);

    status = glCheckFramebufferStatus(GL_FRAMEBUFFER);
    if (status != GL_FRAMEBUFFER_COMPLETE) {
        std::cerr << "backgroundFBO incomplete: " << status << std::endl;
    } else {
        std::cout << "backgroundFBO complete!" << std::endl;
    }

	glGenFramebuffers(1, &outFBO);
    glBindFramebuffer(GL_FRAMEBUFFER, outFBO);

	/*
	The output texture is an image bound to the compute shader, so it can be
	written as a grid of pixels independently of the regular raster pipeline.
	*/
    glGenTextures(1, &outTexture);
    glBindTexture(GL_TEXTURE_2D, outTexture);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA32F,  DEFAULT_WINDOW_WIDTH, DEFAULT_WINDOW_HEIGHT, 0, GL_RGBA, GL_FLOAT, nullptr);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, outTexture, 0);


    glDrawBuffers(1, drawBuffers);

    status = glCheckFramebufferStatus(GL_FRAMEBUFFER);
    if (status != GL_FRAMEBUFFER_COMPLETE) {
        std::cerr << "outFBO incomplete: " << status << std::endl;
    } else {
        std::cout << "outFBO complete!" << std::endl;
    }


    glBindTexture(GL_TEXTURE_2D, 0);
    glBindFramebuffer(GL_FRAMEBUFFER, 0);


	/*
	Query the GPU limits before using the compute shader.
	The arrays and values are kept here as runtime information for the temporary setup.
	*/
	shaderHandler->Use("compute");
	int work_grp_cnt[3];
	glGetIntegeri_v(GL_MAX_COMPUTE_WORK_GROUP_COUNT, 0, &work_grp_cnt[0]);
	glGetIntegeri_v(GL_MAX_COMPUTE_WORK_GROUP_COUNT, 1, &work_grp_cnt[1]);
	glGetIntegeri_v(GL_MAX_COMPUTE_WORK_GROUP_COUNT, 2, &work_grp_cnt[2]);


	int work_grp_size[3];
	glGetIntegeri_v(GL_MAX_COMPUTE_WORK_GROUP_SIZE, 0, &work_grp_size[0]);
	glGetIntegeri_v(GL_MAX_COMPUTE_WORK_GROUP_SIZE, 1, &work_grp_size[1]);
	glGetIntegeri_v(GL_MAX_COMPUTE_WORK_GROUP_SIZE, 2, &work_grp_size[2]);

	int work_grp_inv;
	glGetIntegerv(GL_MAX_COMPUTE_WORK_GROUP_INVOCATIONS, &work_grp_inv);
}


void Game::tmpuseComputeShader()
{
	
	glBindFramebuffer(GL_FRAMEBUFFER, outFBO);
    glViewport(0, 0, DEFAULT_WINDOW_WIDTH, DEFAULT_WINDOW_HEIGHT);
    glClearColor(0.0f, 0.0f, 0.0f, 1.0f);
    glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);

	
    /*
    The fog distance is scaled for the current compute-shader coordinate system.
    Multiplying by 1000 here is used because THIS IS SHIT
    */
	currentDisplayDistance += (float)renderDistance/360.f * 16;
	
	// int startFog = currentDisplayDistance;
	int startFog = currentDisplayDistance * 1000; // this is because the compute shader is SHIT
	sizeFog = renderDistance * AChunk::sizeX; //this is bad
	
	

	
	shaderHandler->Use("compute");
	if (Shader::GetActiveShader())
	{
		Shader::GetActiveShader()->SetTexture("frontTex", frontColorTexture, GL_TEXTURE0);
		Shader::GetActiveShader()->SetTexture("depthTex", frontDepthTexture, GL_TEXTURE1);
		Shader::GetActiveShader()->SetTexture("backTex", backColorTexture, GL_TEXTURE2);
		Shader::GetActiveShader()->SetInt("startFog", startFog);
		Shader::GetActiveShader()->SetInt("endFog", startFog + sizeFog);
	}

	/*
	Bind the post-process result as an image and dispatch one 16x16 work group
	for each region needed to cover the full window.
	*/
	glBindImageTexture(0, outTexture, 0, GL_FALSE, 0, GL_WRITE_ONLY, GL_RGBA32F);
	glDispatchCompute((DEFAULT_WINDOW_WIDTH + 15) / 16, (DEFAULT_WINDOW_HEIGHT + 15) / 16, 1);
	glMemoryBarrier(GL_SHADER_IMAGE_ACCESS_BARRIER_BIT);

	glBindFramebuffer(GL_READ_FRAMEBUFFER, outFBO);
	// glBindFramebuffer(GL_READ_FRAMEBUFFER, frontGroundFBO);
}