#ifndef GAME_HPP
# define GAME_HPP

#include <iostream>
#include <map>
#include <chrono>
#include <deque>

#include <glm/gtc/matrix_transform.hpp>
#include <glm/gtc/type_ptr.hpp>
#include <glm/gtc/quaternion.hpp>
#include <glm/gtx/quaternion.hpp>

#include <classes/Window.hpp>
#include <classes/Game/InputHandler.hpp>
#include <classes/Game/Camera.hpp>
#include <classes/Game/Player.hpp>
#include <classes/ShaderHandler.hpp>

#include <classes/Texture/TextureLoader.hpp>

#include <classes/World/ChunkClassic.hpp>
#include <classes/World/ChunkInstanciator.hpp>

#include <classes/Game/SkyBox.hpp>
#include <classes/VAO/ChunkMeshes.hpp>
#include <classes/VAO/VertexArrayObject.hpp>

#include <classes/types.hpp>

#include <classes/ECS/ECS.hpp>
#include <classes/ECS/Terrain.hpp>
#include <classes/Game/EntityRenderer.hpp>
#include <classes/Gpu/GpuCrowd.hpp>
#include <classes/Frustum.hpp>
#include <classes/Game/ShadowMap.hpp>
#include <classes/Game/GasRenderer.hpp>
#include <classes/Game/LookRenderer.hpp>

#include <thread>

#include <classes/Game/mesh.hpp>
#include <classes/Params.hpp>


/*
The game with its window: owns everything, and draws it. docs/README.md has the big picture.
Only the main thread runs these functions. What the other threads share with it is behind a mutex.
*/
class Game
{
	VertexArrayObject *player_model_VAO = nullptr;

private :

	/* the starting conditions (see Params.hpp) */
	Params params;

	Window *window;
	InputHandler *inputHandler;
	Camera *camera;
	Player *player;
	ShaderHandler *shaderHandler;
	ChunkInstanciator *chunkInstanciator;
	t_chunk_meshes chunkMeshes;

	/*
	The entities: only use ecs_send_... and readEntities on them.
	The walkers are on the GPU (gpuCrowd) and tickEntities runs the ECS between two frames, as OpenGL has one thread.
	NULL: this GPU can not, or entities.gpu = 0. Then the ECS does everything, on its own thread.
	*/
	t_chunk_map chunkMap;
	t_ecs *ecs;
	t_gpu_crowd *gpuCrowd = nullptr;
	float tickAge = 0;			// seconds since the last tick, when they are on the GPU
	t_entity_renderer *entityRenderer;
	t_ragdolls *ragdolls;		// the bodies of the dead walkers
	int spawnCount;				// in the menu

	int renderDistance;			// in the menu

	/* the style: fog, colors, ground and blocks */
	t_look look;
	t_look_renderer lookRenderer;


	/* the character of the player */
	t_player_anim playerAnim = {};
	t_body playerBody = {};

	/* or a 3D object in its place, null for the character */
	mesh *model_mesh = nullptr;
	std::map<std::string, unsigned int> modelTextureIds;
	glm::vec3 modelRotation = glm::vec3(180.f, 0.0f, -90.0f);
	float modelScale;
	float modelGroundOffset = 0.0f;
	bool modelGroundOffsetDirty = true;


	/* meshes made by the chunk thread, waiting for manageVAO: to send to the GPU, and to remove from it */
	std::mutex					dequeueVAO_mutex;
	std::deque<info_VAO*>		dequeueVAO;

	std::mutex					dequeueDeleteVAO_mutex;
	std::deque<vao_delete_operation> dequeueDeleteVAO;

	//HOTFIX
	std::map<std::pair<int, int>, VAO_data> pos_to_vao;


	std::mutex					endThreads_mutex;
	bool 						endThreads = false;

	
	
	/* --- the steps of a frame, see Loop */
	/* the new meshes go to the GPU, the old ones leave it */
	void manageVAO();
	/* frameTime, for all the steps below */
	void measureFrame();
	void sendLight(Shader *shader, const glm::vec3 &playerPosition);
	void updateGas();
	void animatePlayer(const glm::vec3 &playerPosition);
	void updateRagdolls();
	glm::mat4 projectionMatrix() const;
	void aimWithMouse();
	/* the gun and its ammo, at the bottom of the window */
	void drawGunUI();
	int shotsSeen = 0;		// shots that already had their flash
	/* --- only when the player is a 3D object */
	void loadPlayerObject();
	void drawPlayerObject(const glm::vec3 &playerPosition, const glm::mat4 &view, const glm::mat4 &proj);
	/* the shadow maps. Something new needs to be drawn there too to have a shadow */
	void placeShadows(const glm::vec3 &playerPosition, const glm::mat4 &proj);
	void updateCrowd(const glm::vec3 &playerPosition, const glm::mat4 &view, const glm::mat4 &proj);
	void drawShadows(const glm::vec3 &playerPosition);
	glm::mat4 playerModelMatrix(const glm::vec3 &playerPosition);

	void setupECS();
	void createGpuCrowd();
	void tickEntities();
	void fight();
	void walk();
	int fightTicks = 0;
	const t_snapshot *readEntities(float *blend);
	/* run.seconds: how long each frame and each tick took */
	std::vector<float> frameTimes, tickTimes, gpuTickTimes;
	std::chrono::steady_clock::time_point runStart;
	bool runIsOver(float early = 0);
	void printTimes();
	void savePicture();
	void spawnWalkers(int count, float radius);

	/* manageUI: what is in the menu. drawUI: draws it over the image */
	void setupUI();
	void manageUI();
	void drawUI();

	long int seedUI;
	bool instantChange = false;


	int vao_counter = 0;
	int vao_drawn = 0;

	/* what the camera sees, the rest is not drawn */
	t_frustum frustum;
	bool freezeFrustum = false;

	t_sun sun;
	t_shadow_maps shadows;

	t_gas *gas;
	t_gas_renderer *gasRenderer;
	/* the Gas menu */
	int gasType = GAS_SMOKE;
	float gasSize = 1;
	bool gasSource = false;
	glm::vec3 gasSourcePosition;

	std::chrono::steady_clock::time_point frameStart;
	float frameTime = 0;		// seconds since the last frame, 0.1 at most
	int fpsCounter = 0;

	/* the scene is drawn there, then on the screen */
	GLuint sceneFBO, sceneColor, sceneDepth;
	void createSceneBuffer();

	SkyBox *skyBox;

public :

	Game(const Params &params);
	~Game();

	void StartLoop();
	void Loop();

};

#endif