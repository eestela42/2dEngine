#ifndef GAME_HPP
# define GAME_HPP

#include <iostream>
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

#include <classes/types.hpp>

#include <classes/ECS/ECS.hpp>
#include <classes/ECS/Terrain.hpp>
#include <classes/Game/EntityRenderer.hpp>
#include <classes/Game/Frustum.hpp>
#include <classes/Game/ShadowMap.hpp>
#include <classes/Game/GasRenderer.hpp>
#include <classes/Game/LookRenderer.hpp>

#include <thread>

#include <classes/Game/mesh.hpp>
#include <classes/Params.hpp>


struct DrawInfo
{
	u_int VAO;
	size_t indices_size;
	glm::ivec2 pos;
};



struct pair_hash {
    template <class T1, class T2>
    std::size_t operator () (const std::pair<T1,T2> &p) const {
        auto h1 = std::hash<T1>{}(p.first);
        auto h2 = std::hash<T2>{}(p.second);
        return h1 ^ h2; 
    }
};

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
	VertexArrayObjectHandler *vertexArrayObjectHandler;

	std::vector<std::vector<AChunk*>> *tabChunks;
	std::mutex *tabChunks_mutex;

	/* the entities, on their own thread: only use ecs_send_... and ecs_read_snapshot on it */
	t_chunk_map chunkMap;
	t_ecs *ecs;
	t_entity_renderer *entityRenderer;
	t_ragdolls *ragdolls;		// the bodies of the dead walkers
	int spawnCount = 100;

	bool casse_block = false;
	
	//config
	int renderDistance = 16;

	/* the style: fog, colors, ground and blocks */
	t_look look;
	t_look_renderer lookRenderer;


	void tmpSetupComputeShader();
	void tmpuseComputeShader();

	/* the character of the player */
	t_player_anim playerAnim = {};
	t_body playerBody = {};
	std::chrono::steady_clock::time_point playerAnimTime = std::chrono::steady_clock::now();

	/* or a 3D object in its place, null for the character */
	mesh *model_mesh = nullptr;
	std::map<std::string, unsigned int> modelTextureIds;
	glm::vec3 modelRotation = glm::vec3(180.f, 0.0f, -90.0f);
	float modelScale = 0.10f;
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

	std::vector<DrawInfo> Vao_draw;
	
	
	/* --- the steps of a frame, see Loop */
	/* the new meshes go to the GPU, the old ones leave it */
	void manageVAO();
	/* the chunks */
	void draw();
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
	void drawShadows(const glm::vec3 &playerPosition, const glm::mat4 &proj);
	glm::mat4 playerModelMatrix(const glm::vec3 &playerPosition);

	void setupECS();
	void spawnWalkers(int count, float radius);

	/* manageUI: what is in the menu. drawUI: draws it over the image */
	void setupUI();
	void manageUI();
	void drawUI();

	long int seedUI;
	bool instantChange = false;

	std::unordered_map<std::pair<int, int>, u_int, pair_hash> map_VAO;


	int vao_counter = 0;
	int vao_drawn = 0;

	/* what the camera sees, the rest is not drawn */
	t_frustum frustum;
	bool freezeFrustum = false;

	t_sun sun;
	t_shadow_maps shadows;

	t_gas *gas;
	t_gas_renderer *gasRenderer;
	std::chrono::steady_clock::time_point gasTime = std::chrono::steady_clock::now();
	std::chrono::steady_clock::time_point ragdollTime = std::chrono::steady_clock::now();
	/* the Gas menu */
	int gasType = GAS_SMOKE;
	float gasSize = 1;
	bool gasSource = false;
	glm::vec3 gasSourcePosition;
	glm::vec2 windUI = glm::vec2(0.6f, 0.25f);

	int fpsCounter = 0;

	GLuint frontGroundFBO, frontColorTexture, frontDepthTexture;
	GLuint backgroundFBO, backColorTexture,  backDepthTexture;
	GLuint outFBO, outTexture;
	int displayDistance = 0;
	float currentDisplayDistance = 0;
	float minDisplaySpeed = 0.2f;
	float maxDisplaySpeed = 160;
	float displayDist_f = 0.f;
	int sizeFog = 100;


public :

	Game(const Params &params);
	~Game();

	void StartLoop();
	void Loop();
	std::vector<AChunk*> chunks;

	SkyBox *skyBox;


};

#endif