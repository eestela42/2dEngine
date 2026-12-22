#ifndef SIMULATION_HPP
#define SIMULATION_HPP

#include <classes/Params.hpp>
#include <classes/Game/Camera.hpp>
#include <classes/Game/Player.hpp>
#include <classes/World/ChunkInstanciator.hpp>
#include <classes/ECS/ECS.hpp>
#include <classes/ECS/Terrain.hpp>

#include <deque>
#include <functional>
#include <mutex>
#include <thread>
#include <vector>

/*
The game without any graphics: chunks, player and ECS, set up from Params.
The headless program and the tests are built on it.

	Simulation sim(params);
	sim.waitForChunks();                    the world around the player is generated
	sim.walk(Simulation::RIGHT, 60);        the player holds D for 60 frames
	sim.entityPositions();                  where the walkers are now

Positions are on the ground: the x and z of the world.
A frame is one input sent to the player. The ECS gets one tick every
run.fps / ECS_TICK_RATE frames, like in the game, unless startEcsThread()
made it run alone at its own speed.

By default frame() waits for the chunk thread each time the player enters a new chunk,
so what happens does not depend on how fast the chunks are made (setWaitForChunks).
*/
class Simulation
{
public:
	/* the keys W S A D: with the default camera, forward is -z and right is +x */
	enum Direction { FORWARD, BACKWARD, LEFT, RIGHT };

	/* keys held and keys pressed during one frame (KEY_... of Interface_Input.hpp) */
	struct Input
	{
		std::vector<int>	hold;
		std::vector<int>	press;
		double				scroll;			// of the mouse wheel, 1 per notch

		Input() : scroll(0) {}
	};

	explicit Simulation(const Params &params);
	~Simulation();

	Simulation(const Simulation &) = delete;
	Simulation &operator=(const Simulation &) = delete;

	/* --- acting */
	void	frame(const Input &input = Input());
	void	frames(int count, const Input &input = Input());
	/* the player holds a direction key, with sprint or not */
	void	walk(Direction direction, int frames, bool sprint = false);
	/* the keys E (explosion around the player) and B (a bomb under the player) */
	void	explode();
	void	placeBomb();
	/* the mouse: aims at a point of the ground, and holds the button */
	void	shootAt(glm::vec2 target, int frames = 1);
	void	reload();
	/* the wheel, one notch down: the next gun */
	void	nextGun();
	void	teleportPlayer(glm::vec2 position);
	/* runs ECS ticks now, without frames */
	void	ecsTicks(int count);
	/* changes a block of the loaded world: 0 for nothing, or a block type like STONE.
	   A chunk made again (after the player went far away) loses the change. */
	bool	setBlock(int x, int z, u_char type);

	/* --- waiting */
	/* true when every chunk around the player is generated, false after the timeout */
	bool	waitForChunks(float timeout_seconds = 10.0f);
	void	setWaitForChunks(bool wait);
	/* the ECS runs on its own thread, at its own speed, like in the game */
	void	startEcsThread();

	/* --- looking */
	glm::vec2				playerPosition();
	/* entities drawn with this model (MODEL_WALKER, MODEL_BOMB), by id */
	std::vector<glm::vec2>	entityPositions(int model = MODEL_WALKER);
	int						entityCount(int model = MODEL_WALKER);
	bool					isBlock(int x, int z);
	int						loadedChunks();
	long					seed();
	int						frameCount() const;
	const Params			&params() const;

	/*
	The meshes the chunk thread makes for the GPU. They are dropped, unless
	collectMeshes(true): then they wait for takeMeshes(), like Game::manageVAO.
	*/
	void	collectMeshes(bool collect);
	void	takeMeshes(const std::function<void(const info_VAO &)> &added,
				const std::function<void(const vao_delete_operation &)> &removed);

	/* --- the parts, for what the methods above do not cover.
	   Touch ecs() directly only while the ECS thread is not running. */
	ChunkInstanciator	&chunks();
	Player				&player();
	t_ecs				&ecs();

	/*
	The walkers of the parameters: entities.count at random around player.start,
	then one per entity line. Same seed, same places. It gives its settings to the ECS too.
	Only before the ECS thread starts.
	*/
	static void	spawnEntities(t_ecs *ecs, const Params &params, long seed);

private:
	bool		chunksReady();
	glm::ivec2	playerChunk();
	void		dropMeshes();

	Params								_params;

	std::deque<info_VAO*>				_meshesAdded;
	std::mutex							_meshesAddedMutex;
	std::deque<vao_delete_operation>	_meshesRemoved;
	std::mutex							_meshesRemovedMutex;
	bool								_stop = false;
	std::mutex							_stopMutex;
	bool								_breakBlock = false;
	int									_displayDistance = 0;

	Camera								_camera;
	Player								_player;
	ChunkInstanciator					*_chunks = NULL;
	t_chunk_map							_chunkMap;
	t_ecs								*_ecs = NULL;
	std::thread							_chunkThread;
	std::thread							_ecsThread;

	bool								_waitForChunks = true;
	bool								_collectMeshes = false;
	int									_frame = 0;
	glm::ivec2							_lastPlayerChunk;
};

#endif
