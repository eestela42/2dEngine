#ifndef SIMULATION_HPP
#define SIMULATION_HPP

#include <classes/Params.hpp>
#include <classes/Game/Camera.hpp>
#include <classes/Game/Player.hpp>
#include <classes/World/ChunkInstanciator.hpp>
#include <classes/ECS/ECS.hpp>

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
	sim.entityPositions();                  where the entities are now

Positions are on the ground: the x and z of the world.
A frame is one input sent to the player. The ECS gets one cycle every
run.fps / ecs.ticks_per_second frames, like in the game, unless startEcsThread()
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
	};

	explicit Simulation(const Params &params);
	~Simulation();

	Simulation(const Simulation &) = delete;
	Simulation &operator=(const Simulation &) = delete;

	/* --- acting */
	void	frame(const Input &input = Input());
	void	frames(int count, const Input &input = Input());
	void	walk(Direction direction, int frames, bool sprint = false);
	void	explode();
	void	teleportPlayer(glm::vec2 position);
	/* runs ECS cycles now, without frames */
	void	ecsCycles(int count);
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
	std::vector<glm::vec2>	entityPositions();
	int						entityCount();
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

	/* --- the parts, for what the methods above do not cover */
	ChunkInstanciator	&chunks();
	Player				&player();
	ECS					&ecs();

	/* entities.count at random around player.start, then one per entity line; same seed, same places */
	static int	spawnEntities(ECS &ecs, const Params &params, long seed);

private:
	bool		chunksReady();
	glm::ivec2	playerChunk();
	void		dropMeshes();
	AChunk		*borrowChunk(int x, int z);

	Params								_params;

	std::deque<info_VAO*>				_meshesAdded;
	std::mutex							_meshesAddedMutex;
	std::deque<vao_delete_operation>	_meshesRemoved;
	std::mutex							_meshesRemovedMutex;
	bool								_stop = false;
	std::mutex							_stopMutex;
	bool								_breakBlock = false;
	int									_displayDistance = 0;
	std::vector<unsigned char>			*_entityPos = NULL;
	std::mutex							_entityPosMutex;

	Camera								_camera;
	Player								_player;
	ChunkInstanciator					*_chunks = NULL;
	ECS									*_ecs = NULL;
	std::thread							_chunkThread;
	std::thread							_ecsThread;

	bool								_waitForChunks = true;
	bool								_collectMeshes = false;
	int									_frame = 0;
	glm::ivec2							_lastPlayerChunk;
};

#endif
