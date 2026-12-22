#include <classes/Game/Simulation.hpp>
#include <classes/ECS/Systems/SystemUtils.hpp>
#include <classes/World/Chunk2D.hpp>

#include <chrono>
#include <cmath>
#include <random>

Simulation::Simulation(const Params &params)
	: _params(params), _camera(NULL), _player(NULL, _camera)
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

	_ecs = new ECS(_chunks->getTabChunks(), _chunks->getTabChunks_mutex(),
		_player.GetPosition(), _player.GetPositionMutex(),
		_stop, _stopMutex, &_entityPos, _entityPosMutex);
	_ecs->setTicksPerSecond(params.ecs_ticks_per_second);
	spawnEntities(*_ecs, params, _chunks->getCurrentSeed());
	_ecs->setupSystems();

	_lastPlayerChunk = playerChunk();
	_chunkThread = std::thread(&ChunkInstanciator::update, _chunks);
}

Simulation::~Simulation()
{
	_stopMutex.lock();
	_stop = true;
	_stopMutex.unlock();
	if (_ecsThread.joinable())
		_ecsThread.join();
	if (_chunkThread.joinable())
		_chunkThread.join();
	dropMeshes();
	delete _ecs;
	delete _chunks;
	dropMeshes();
}

int	Simulation::spawnEntities(ECS &ecs, const Params &params, long seed)
{
	std::mt19937							random((std::mt19937::result_type)seed);
	std::uniform_real_distribution<float>	spread(-params.entities_spread, params.entities_spread);
	const glm::vec2							center = params.player_start;

	/* entity positions are x, z of the world, then the height */
	for (int i = 0; i < params.entities_count; i++)
	{
		const float x = center.x + spread(random);
		const float z = center.y + spread(random);
		ecs.addEntity((int)std::lround(x), (int)std::lround(z), 0);
	}
	for (const glm::vec2 &at : params.entities_at)
		ecs.addEntity((int)std::lround(at.x), (int)std::lround(at.y), 0);
	return params.entities_count + (int)params.entities_at.size();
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
	const int framesPerCycle = std::max(1, _params.run_fps / _params.ecs_ticks_per_second);
	if (!_ecsThread.joinable() && _frame % framesPerCycle == 0)
		_ecs->cycle();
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

void	Simulation::teleportPlayer(glm::vec2 position)
{
	_player.SetPosition(glm::vec3(position.x, 0.0f, position.y));
	_lastPlayerChunk = playerChunk();
	if (_waitForChunks)
		waitForChunks();
}

void	Simulation::ecsCycles(int count)
{
	for (int i = 0; i < count; i++)
		_ecs->cycle();
}

bool	Simulation::setBlock(int x, int z, u_char type)
{
	AChunk *chunk = borrowChunk(x, z);

	if (!chunk)
		return false;
	const glm::ivec2 pos = chunk->getPos();
	chunk->pubChangeBlock(x - pos.x * (int)AChunk::sizeX, z - pos.y * (int)AChunk::sizeY, 0, type);
	const bool done = chunk->pubBlockType(x - pos.x * (int)AChunk::sizeX, z - pos.y * (int)AChunk::sizeY, 0) == type;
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
		_ecsThread = std::thread(&ECS::update, _ecs);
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

std::vector<glm::vec2>	Simulation::entityPositions()
{
	std::lock_guard<std::mutex>	lock(_entityPosMutex);
	std::vector<glm::vec2>		positions;

	if (!_entityPos)
		return positions;
	const glm::vec3	*entity = (const glm::vec3 *)_entityPos->data();
	const size_t	count = _entityPos->size() / sizeof(glm::vec3);
	for (size_t i = 0; i < count; i++)
		positions.push_back(glm::vec2(entity[i].x, entity[i].y));
	return positions;
}

int	Simulation::entityCount()
{
	return (int)entityPositions().size();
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
	/* getChunk takes the entity coordinates: x, z of the world, then the height */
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

ECS	&Simulation::ecs()
{
	return *_ecs;
}
