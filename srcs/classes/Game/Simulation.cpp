#include <classes/Game/Simulation.hpp>
#include <classes/World/Chunk2D.hpp>

#include <chrono>
#include <cmath>

Simulation::Simulation(const Params &params)
	: _params(params), _camera(NULL), _player(NULL, _camera), _snapshot(new t_snapshot())
{
	Chunk2D::stonePercent = params.world_stone_percent;
	_player.ApplyParams(params);

	_chunks = new ChunkInstanciator(params.world_render_distance,
		_player.GetPosition(), _player.GetPositionMutex(),
		_meshesAdded, _meshesAddedMutex, _meshesRemoved, _meshesRemovedMutex,
		_stop, _stopMutex, _breakBlock, _displayDistance);
	if (params.world_seed != 0)
		_chunks->changeSeed(params.world_seed);
	_player.SetupChunks(_chunks->getTabChunks(), _chunks->getTabChunks_mutex());

	_chunkMap.tab = &_chunks->getTabChunks();
	_chunkMap.mutex = &_chunks->getTabChunks_mutex();
	_ecs = ecs_create(terrain_from_chunks(&_chunkMap));
	_player.SetupECS(_ecs);
	ecs_set_player(_ecs, playerPosition());
	spawnEntities(_ecs, params, _chunks->getCurrentSeed());

	_lastPlayerChunk = playerChunk();
	_chunkThread = std::thread(&ChunkInstanciator::update, _chunks);
}

Simulation::~Simulation()
{
	ecs_stop(_ecs);
	if (_ecsThread.joinable())
		_ecsThread.join();
	_stopMutex.lock();
	_stop = true;
	_stopMutex.unlock();
	if (_chunkThread.joinable())
		_chunkThread.join();
	dropMeshes();
	ecs_free(_ecs);
	delete _chunks;
	dropMeshes();
}

void	Simulation::spawnEntities(t_ecs *ecs, const Params &params, long seed)
{
	/* the random of the ECS (xorshift) must not be 0 */
	ecs->random = (uint32_t)seed * 2654435761u + 1;
	if (ecs->random == 0)
		ecs->random = 2463534242u;
	ecs_spawn_walkers(ecs, params.entities_count, params.player_start, params.entities_radius);
	for (const glm::vec2 &at : params.entities_at)
		ecs_spawn_walker(ecs, at);
}

/* ---------------------------------------------------------------- acting */

void	Simulation::frame(const Input &input)
{
	unsigned char	state[KEY_LAST + 1] = {0};
	InputFrame		frameInput = {state, 0, 0, 0, 0};

	for (int key : input.hold)
		state[key] |= KEY_HOLD;
	for (int key : input.press)
		state[key] |= KEY_PRESS;
	_player.SendInput(frameInput);
	ecs_set_player(_ecs, playerPosition());
	_frame++;

	if (_waitForChunks)
	{
		const glm::ivec2 chunk = playerChunk();
		if (chunk != _lastPlayerChunk)
		{
			_lastPlayerChunk = chunk;
			waitForChunks();
		}
	}
	const int framesPerTick = std::max(1, _params.run_fps / ECS_TICK_RATE);
	if (!_ecsThread.joinable() && _frame % framesPerTick == 0)
		ecs_tick(_ecs);
	if (!_collectMeshes)
		dropMeshes();
}

void	Simulation::frames(int count, const Input &input)
{
	for (int i = 0; i < count; i++)
		frame(input);
}

void	Simulation::walk(Direction direction, int count, bool sprint)
{
	const int	keys[4] = {KEY_MOVE_FORWARD, KEY_MOVE_BACKWARD, KEY_MOVE_LEFTWARD, KEY_MOVE_RIGHTWARD};
	Input		input;

	input.hold.push_back(keys[direction]);
	if (sprint)
		input.hold.push_back(KEY_SPRINT);
	frames(count, input);
}

void	Simulation::explode()
{
	Input input;

	input.press.push_back(KEY_DELETE_MORE_BLOCK);
	frame(input);
}

void	Simulation::throwBomb()
{
	Input input;

	input.press.push_back(KEY_BOMB);
	frame(input);
}

void	Simulation::teleportPlayer(glm::vec2 position)
{
	_player.SetPosition(glm::vec3(position.x, 0.0f, position.y));
	ecs_set_player(_ecs, position);
	_lastPlayerChunk = playerChunk();
	if (_waitForChunks)
		waitForChunks();
}

void	Simulation::ecsTicks(int count)
{
	for (int i = 0; i < count; i++)
		ecs_tick(_ecs);
}

bool	Simulation::setBlock(int x, int z, u_char type)
{
	AChunk *chunk = borrowChunk(x, z);

	if (!chunk)
		return false;
	const glm::ivec2 pos = chunk->getPos();
	const int localX = x - pos.x * (int)AChunk::sizeX;
	const int localZ = z - pos.y * (int)AChunk::sizeY;
	chunk->pubChangeBlock(localX, localZ, 0, type);
	const bool done = chunk->pubBlockType(localX, localZ, 0) == type;
	std::lock_guard<std::mutex> lock(_chunks->getTabChunks_mutex());
	chunk->deleter();
	return done;
}

/* ---------------------------------------------------------------- waiting */

bool	Simulation::waitForChunks(float timeout_seconds)
{
	const auto deadline = std::chrono::steady_clock::now()
		+ std::chrono::duration_cast<std::chrono::steady_clock::duration>(
			std::chrono::duration<float>(timeout_seconds));

	while (!chunksReady())
	{
		if (std::chrono::steady_clock::now() > deadline)
			return false;
		if (!_collectMeshes)
			dropMeshes();
		std::this_thread::sleep_for(std::chrono::milliseconds(1));
	}
	return true;
}

void	Simulation::setWaitForChunks(bool wait)
{
	_waitForChunks = wait;
}

void	Simulation::startEcsThread()
{
	if (!_ecsThread.joinable())
		_ecsThread = std::thread(ecs_run, _ecs);
}

/* Every slot of the chunk table holds the generated chunk it must hold around the player */
bool	Simulation::chunksReady()
{
	const glm::ivec2					center = playerChunk();
	std::lock_guard<std::mutex>			lock(_chunks->getTabChunks_mutex());
	std::vector<std::vector<AChunk*>>	&tab = _chunks->getTabChunks();
	const int							size = (int)tab.size();
	const int							half = size / 2;

	for (int dx = -half; dx <= half; dx++)
	{
		for (int dz = -half; dz <= half; dz++)
		{
			const glm::ivec2	pos = center + glm::ivec2(dx, dz);
			const int			column = mod_floor(pos.x, size);
			const int			row = mod_floor(pos.y, size);

			if (row >= (int)tab[column].size())
				return false;
			AChunk *chunk = tab[column][row];
			if (!chunk || chunk->getPos() != pos || !chunk->getIsGenerated())
				return false;
		}
	}
	return true;
}

/* ---------------------------------------------------------------- looking */

glm::vec2	Simulation::playerPosition()
{
	std::lock_guard<std::mutex> lock(_player.GetPositionMutex());
	const glm::vec3 position = _player.GetPosition();
	return glm::vec2(position.x, position.z);
}

glm::ivec2	Simulation::playerChunk()
{
	const glm::vec2 position = playerPosition();
	return glm::ivec2((int)std::floor(position.x / AChunk::sizeX), (int)std::floor(position.y / AChunk::sizeY));
}

std::vector<glm::vec2>	Simulation::entityPositions(int model)
{
	std::vector<glm::vec2> positions;

	/* the ECS thread owns the entities: read what it published */
	if (_ecsThread.joinable())
	{
		ecs_read_snapshot(_ecs, _snapshot.get());
		for (int i = 0; i < _snapshot->count; i++)
			if (_snapshot->model[i] == model)
				positions.push_back(_snapshot->curr[i].pos);
		return positions;
	}
	for (int id = 0; id < _ecs->end; id++)
		if (ecs_has(_ecs, id, COMP_POSITION | COMP_RENDER) && _ecs->render[id].model == model)
			positions.push_back(_ecs->position[id]);
	return positions;
}

int	Simulation::entityCount(int model)
{
	return (int)entityPositions(model).size();
}

bool	Simulation::isBlock(int x, int z)
{
	AChunk *chunk = borrowChunk(x, z);

	if (!chunk)
		return false;
	const glm::ivec2 pos = chunk->getPos();
	const bool filled = chunk->pubIsFilled(x - pos.x * (int)AChunk::sizeX, z - pos.y * (int)AChunk::sizeY, 0);
	std::lock_guard<std::mutex> lock(_chunks->getTabChunks_mutex());
	chunk->deleter();
	return filled;
}

int	Simulation::loadedChunks()
{
	std::lock_guard<std::mutex>	lock(_chunks->getTabChunks_mutex());
	int							count = 0;

	for (const std::vector<AChunk*> &line : _chunks->getTabChunks())
		for (const AChunk *chunk : line)
			count += chunk != NULL;
	return count;
}

long	Simulation::seed()
{
	return _chunks->getCurrentSeed();
}

int	Simulation::frameCount() const
{
	return _frame;
}

const Params	&Simulation::params() const
{
	return _params;
}

/* the chunk holding the block x z, borrowed: give it back with deleter() */
AChunk	*Simulation::borrowChunk(int x, int z)
{
	/* getChunk takes x, z of the world, then the height */
	return getChunk(_chunks->getTabChunks(), _chunks->getTabChunks_mutex(), glm::vec3(x, z, 0));
}

/* ---------------------------------------------------------------- meshes */

void	Simulation::collectMeshes(bool collect)
{
	_collectMeshes = collect;
}

void	Simulation::takeMeshes(const std::function<void(const info_VAO &)> &added,
			const std::function<void(const vao_delete_operation &)> &removed)
{
	std::deque<info_VAO*>				add;
	std::deque<vao_delete_operation>	remove;

	_meshesAddedMutex.lock();
	add.swap(_meshesAdded);
	_meshesAddedMutex.unlock();
	for (info_VAO *info : add)
	{
		if (added)
			added(*info);
		delete info;
	}

	_meshesRemovedMutex.lock();
	remove.swap(_meshesRemoved);
	_meshesRemovedMutex.unlock();
	for (const vao_delete_operation &operation : remove)
		if (removed)
			removed(operation);
}

void	Simulation::dropMeshes()
{
	takeMeshes(nullptr, nullptr);
}

ChunkInstanciator	&Simulation::chunks()
{
	return *_chunks;
}

Player	&Simulation::player()
{
	return _player;
}

t_ecs	&Simulation::ecs()
{
	return *_ecs;
}
