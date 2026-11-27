#include <classes/ECS/System.hpp>
#include <cmath>


AChunk *getChunk(std::vector<std::vector<AChunk*>> &tabChunks, std::mutex &tabChunks_mutex, glm::vec3 pos)
{
	tabChunks_mutex.lock();
	const int size_tab = static_cast<int>(tabChunks.size());
	if (size_tab == 0)
	{
		tabChunks_mutex.unlock();
		return NULL;
	}

	const glm::ivec3 posChunk(
		static_cast<int>(std::floor(pos.x / AChunk::sizeX)),
		static_cast<int>(std::floor(pos.y / AChunk::sizeY)),
		static_cast<int>(std::floor(pos.z / AChunk::sizeZ)));

	const int tabX = mod_floor(posChunk.x, size_tab);
	const int tabY = mod_floor(posChunk.y, size_tab);
	if (tabY >= static_cast<int>(tabChunks[tabX].size()))
	{
		tabChunks_mutex.unlock();
		return NULL;
	}

	AChunk* chunk = tabChunks[tabX][tabY];
	if (chunk == NULL)
	{
		tabChunks_mutex.unlock();
		return NULL;
	}
	chunk->borrow();
	tabChunks_mutex.unlock();

	if (chunk->getPos().x != posChunk.x || chunk->getPos().y != posChunk.y)
	{
		tabChunks_mutex.lock();
		chunk->deleter();
		tabChunks_mutex.unlock();
		return NULL;
	}

	return chunk;
}

void checkChangedChunk(bool &changedChunkX, bool &changedChunkY, glm::ivec3 pos, glm::ivec3 newPos)
{
	if (newPos.x / 16 != pos.x / 16)
		changedChunkX = true;
	if (newPos.y / 16 != pos.y / 16)
		changedChunkY = true;
}

glm::ivec3 getModPos(glm::vec3 pos)
{
	glm::ivec3 modPos = glm::vec3(((int)pos.x % 16 + 16) % 16, ((int)pos.y % 16 + 16) % 16, pos.z);
	// if (modPos.x < 0)
	// 	modPos.x *= -1;
	// if (modPos.y < 0)
	// 	modPos.y *= -1;
	return modPos;
}


constexpr float EPS          = 1e-4f;
constexpr int   CHUNK_SHIFT  = 4;     // 16 voxels per chunk
constexpr int   CHUNK_MASK   = 15;
constexpr int   CHUNK_HEIGHT = 1;   // <- set to your real chunk height
constexpr int   MAXV         = 4;     // max voxels per axis: ceil(size) + ceil(|move|) + 1

// Returns false if a needed chunk isn't loaded (nothing is modified in that case).
// On success: pos = resolved position, hit[axis] = true if that axis was blocked.
bool collide(glm::vec3 &pos, const glm::vec3 &movement, const glm::vec3 &size,
             std::vector<std::vector<AChunk*>> &tabChunks, std::mutex &tabChunks_mutex,
             AChunk *chunk, glm::bvec3 &hit)
{
    hit = glm::bvec3(false);

    const glm::vec3 end = pos + movement;
    const glm::ivec3 lo(glm::floor(glm::min(pos, end)));
    const glm::ivec3 hi(glm::floor(glm::max(pos, end) + size - EPS));
    assert(hi.x - lo.x < MAXV && hi.y - lo.y < MAXV && hi.z - lo.z < MAXV);

    // ---- 1. Fetch each chunk the swept box touches, once (max 2x2 in XY) ----
    struct Entry { glm::ivec2 key; AChunk *c; bool owned; };
    Entry cache[4];
    int n = 0;

    // The caller's chunk is already known: no lookup, and we never release it.
    cache[n++] = { { (int)std::floor(pos.x) >> CHUNK_SHIFT,
                     (int)std::floor(pos.y) >> CHUNK_SHIFT }, chunk, false };

    auto release = [&] {
        for (int i = 0; i < n; ++i)
            if (cache[i].owned && cache[i].c) cache[i].c->deleter();
    };

    bool ok = true;
    for (int cy = lo.y >> CHUNK_SHIFT; cy <= hi.y >> CHUNK_SHIFT && ok; ++cy)
    for (int cx = lo.x >> CHUNK_SHIFT; cx <= hi.x >> CHUNK_SHIFT && ok; ++cx) {
        bool known = false;
        for (int i = 0; i < n; ++i)
            if (cache[i].key == glm::ivec2(cx, cy)) { known = true; break; }
        if (known) continue;

        // Voxel-space point inside that chunk (z is irrelevant for the lookup)
        AChunk *c = getChunk(tabChunks, tabChunks_mutex,
                             glm::vec3(cx << CHUNK_SHIFT, cy << CHUNK_SHIFT, pos.z));
        if (!c) { ok = false; break; }
        cache[n++] = { { cx, cy }, c, true };
    }
    if (!ok) { release(); return false; }

    // ---- 2. Gather solidity into a small local array ----
    bool solid[MAXV][MAXV][MAXV] = {};
    for (int x = lo.x; x <= hi.x; ++x)
    for (int y = lo.y; y <= hi.y; ++y) {
        AChunk *c = nullptr;
        const glm::ivec2 key(x >> CHUNK_SHIFT, y >> CHUNK_SHIFT);
        for (int i = 0; i < n; ++i)
            if (cache[i].key == key) { c = cache[i].c; break; }

        for (int z = lo.z; z <= hi.z; ++z) {
            if (z < 0 || z >= CHUNK_HEIGHT) continue;   // out of the world = empty
            solid[x - lo.x][y - lo.y][z - lo.z] =
                c->pubIsFilled(x & CHUNK_MASK, y & CHUNK_MASK, z);
        }
    }
    release();   // chunks no longer needed: everything below is pure math

    // ---- 3. Pure collision on local data ----
    auto blocked = [&](const glm::vec3 &p) {
		const glm::ivec3 span = hi - lo;   // max valid index per axis
		const glm::ivec3 a = glm::clamp(glm::ivec3(glm::floor(p)) - lo,
										glm::ivec3(0), span);
		const glm::ivec3 b = glm::clamp(glm::ivec3(glm::floor(p + size - EPS)) - lo,
										glm::ivec3(0), span);
		for (int x = a.x; x <= b.x; ++x)
		for (int y = a.y; y <= b.y; ++y)
		for (int z = a.z; z <= b.z; ++z)
			if (solid[x][y][z]) return true;
		return false;
	};

    // Axis by axis, each axis sees the position resolved by the previous one
    for (int axis = 0; axis < 3; ++axis) {
        if (movement[axis] == 0.f) continue;
        glm::vec3 np = pos;
        np[axis] += movement[axis];

        if (!blocked(np)) { pos = np; continue; }

        hit[axis] = true;
        if (movement[axis] > 0)   // snap flush against the face we hit
            pos[axis] = std::floor(np[axis] + size[axis] - EPS) - size[axis] - EPS;
        else
            pos[axis] = std::floor(np[axis]) + 1.f;
    }
    return true;
}

// int collide(glm::vec3* pos,glm::vec3* movement, std::vector<std::vector<AChunk*>> *tabChunks, std::mutex *tabChunks_mutex, AChunk *chunk, bool &collideX, bool &collideY, bool &collideZ)
// {
// 	glm::vec3 newPos = *pos + *movement;
// 	AChunk *chunkDirX = chunk;
	

// /*
// Get the chunk for each 2d direction (X and Y)
// Plus another one for diagonal
// */

// 	if (movement->x)
// 	{
// 		int checkPos;
// 		if (movement->x > 0)
// 			checkPos = newPos.x + 1;
// 		else
// 			checkPos = newPos.x;
// 		if (checkPos / 16 != (int)pos->x / 16)
// 		{
// 			chunkDirX = getChunk(*tabChunks, *tabChunks_mutex, glm::vec3(checkPos, pos->y, pos->z));
// 		}
// 	}

// 	AChunk *chunkDirY = chunk;
// 	if (movement->y)
// 	{
// 		int checkPos;
// 		if (movement->y > 0)
// 			checkPos = newPos.y + 1;
// 		else
// 			checkPos = newPos.y;
// 		if (checkPos / 16 != (int)pos->y / 16)
// 		{
// 			chunkDirY = getChunk(*tabChunks, *tabChunks_mutex, glm::vec3(pos->x, checkPos, pos->z));
// 		}
// 	}

// 	AChunk *chunkDirXY = chunk;
// 	if (chunkDirX && chunk != chunkDirX && chunkDirY && chunk != chunkDirY)
// 	{
// 		glm::vec3 tmpPos = newPos;
// 		if (movement->x > 0)
// 			tmpPos.x += 1;
// 		if (movement->y > 0)
// 			tmpPos.y += 1;
// 		chunkDirXY = getChunk(*tabChunks, *tabChunks_mutex, tmpPos);
// 	}

	
// 	glm::vec3 offsets[] = {
// 		{0, 0, 0}, {1, 0, 0}, {0, 1, 0}, {1, 1, 0},
// 		{0, 0, 1}, {1, 0, 1}, {0, 1, 1}, {1, 1, 1}
// 	};


// 	/*
// 	If a chunk is missing / not accessible
// 	free the others and leave
// 	*/
// 	if (!chunkDirX || !chunkDirY || !chunkDirXY)
// 	{
// 		if (chunkDirX && chunkDirX != chunk)
// 			chunkDirX->deleter();
// 		if (chunkDirY && chunkDirY != chunk)
// 			chunkDirY->deleter();
// 		if (chunkDirXY && chunkDirXY != chunk)
// 			chunkDirXY->deleter();
// 		std::cout << "chunk not found" << std::endl;
// 		return 0;
// 	}

// 	glm::ivec3 modPos = getModPos(*pos);


// 	/*
// 	Check every different offsets
// 	*/
// 	for (glm::vec3& offset : offsets) {
// 		AChunk *chunk_test = chunk;
// 		glm::ivec3 modTestPos;
// 		glm::ivec3 testPos;

// 		bool changedChunkX, changedChunkY;
// 		changedChunkX = changedChunkY = false;
		
// 		testPos = {newPos.x + offset.x, pos->y + offset.y, pos->z + offset.z};
// 		modTestPos = getModPos(testPos);

// 		/*
// 		Get the right chunk
// 		*/
// 		checkChangedChunk(changedChunkX, changedChunkY, *pos, testPos);
// 		if (changedChunkX && changedChunkY)
// 			chunk_test = chunkDirXY;
// 		else if (changedChunkX)
// 			chunk_test = chunkDirX;
// 		else if (changedChunkY)
// 			chunk_test = chunkDirY;
		
// 		if (chunk_test->pubIsFilled(modTestPos.x, modTestPos.y, modTestPos.z))
// 			collideX = true;


// 		testPos = {pos->x + offset.x, newPos.y + offset.y, pos->z + offset.z};
// 		modTestPos = getModPos(testPos);

// 		chunk_test = chunk;
// 		checkChangedChunk(changedChunkX, changedChunkY, *pos, testPos);
// 		if (changedChunkX && changedChunkY)
// 			chunk_test = chunkDirXY;
// 		else if (changedChunkX)
// 			chunk_test = chunkDirX;
// 		else if (changedChunkY)
// 			chunk_test = chunkDirY;

// 		if (chunk_test->pubIsFilled(modTestPos.x, modTestPos.y, modTestPos.z))
// 			collideY = true;
		


// 		testPos = {pos->x + offset.x, pos->y + offset.y, newPos.z + offset.z};
// 		modTestPos = getModPos(testPos);

// 		chunk_test = chunk;
// 		checkChangedChunk(changedChunkX, changedChunkY, *pos, testPos);
// 		if (changedChunkX && changedChunkY)
// 			chunk_test = chunkDirXY;
// 		else if (changedChunkX)
// 			chunk_test = chunkDirX;
// 		else if (changedChunkY)
// 			chunk_test = chunkDirY;
			
// 		if (chunk_test->pubIsFilled(modTestPos.x, modTestPos.y, modTestPos.z))
// 			collideZ = true;
// 	}

// 	/* free */
// 	if (chunkDirX && chunkDirX != chunk)
// 		chunkDirX->deleter();
// 	if (chunkDirY && chunkDirY != chunk)
// 		chunkDirY->deleter();
// 	if (chunkDirXY && chunkDirXY != chunk)
// 		chunkDirXY->deleter();


// 	return 1;
// }

ASystem::ASystem()
{
}

ASystem::~ASystem()
{
}


std::bitset<8> ASystem::getFlagCompo()
{

	return flag_components;
}

std::bitset<8> ASystem::getFlagInfo()
{
	return flag_info;
}

void ASystem::apply(std::vector<void*> &data)
{
	return ;
}

SystemIsOnGround::SystemIsOnGround()
{
	flag_components.set(0);
	flag_info.set(0);
}

SystemIsOnGround::~SystemIsOnGround()
{
}

void SystemIsOnGround::apply(std::vector<void*> &data)
{
	std::bitset<8> *flag_info = (std::bitset<8>*)data[0];
	glm::vec3* pos = (glm::vec3*)data[1];
	std::vector<std::vector<AChunk*>> *tabChunks = (std::vector<std::vector<AChunk*>>*)data[2];
	std::mutex *tabChunks_mutex = (std::mutex*)data[3];

	AChunk *chunk = getChunk(*tabChunks, *tabChunks_mutex, *pos);

	if (!chunk)
	{
		flag_info->reset(0);
		return ;
	}

	glm::vec3 modPos = getModPos(*pos);

	bool isFilled = chunk->pubIsFilled(modPos.x, modPos.y, modPos.z - 1);

	if (isFilled)
	{
		flag_info->set(0);

		tabChunks_mutex->lock();
		chunk->deleter();
		tabChunks_mutex->unlock();
		return ;
	}
	flag_info->reset(0);

	tabChunks_mutex->lock();
	chunk->deleter();
	tabChunks_mutex->unlock();

}


SystemGarvity::SystemGarvity()
{
	flag_components.set(1);
}

SystemGarvity::~SystemGarvity()
{
}

void SystemGarvity::apply(std::vector<void*> &data)
{
	std::bitset<8> *flag_info = (std::bitset<8>*)data[0];
	
	glm::vec3* movement = (glm::vec3*)data[1];

	if (flag_info->test(0) && movement->z <= 0) //is on ground
	{
		movement->z = 0;
		return ;
	}
	if (movement->z > -1)
		movement->z -= 0.1;

}

SystemMove::SystemMove()
{
	flag_components.set(0);
	flag_components.set(1);
	flag_info.set(0);
	flag_info.set(1);
}

SystemMove::~SystemMove()
{
}

void SystemMove::apply(std::vector<void*> &data)
{
    glm::vec3 &pos      = *(glm::vec3*)data[1];
    glm::vec3 &movement = *(glm::vec3*)data[2];
    auto &tabChunks     = *(std::vector<std::vector<AChunk*>>*)data[3];
    auto &tabChunks_mutex = *(std::mutex*)data[4];
    auto &entityPos_mutex = *(std::mutex*)data[5];

    const glm::vec3 size(1.f);   // same box as before: 1 voxel cube (adjust for your player)

    std::lock_guard<std::mutex> lock(entityPos_mutex);

    // collide() handles at most ~1 voxel of movement per call: substep if needed
    float longest = std::max({ std::abs(movement.x), std::abs(movement.y), std::abs(movement.z) });
    int steps = std::max(1, (int)std::ceil(longest));
    glm::vec3 step = movement / (float)steps;

    for (int i = 0; i < steps; ++i)
    {
        // Re-fetch each substep: the entity may have crossed into another chunk
        AChunk *chunk = getChunk(tabChunks, tabChunks_mutex, pos);
        if (!chunk)
            return;

        glm::bvec3 hit;
        bool ok = collide(pos, step, size, tabChunks, tabChunks_mutex, chunk, hit);
        chunk->deleter();          // always release, success or failure
        if (!ok)
            return;                // a neighbor chunk isn't loaded: don't move this frame

        // Stop pushing on blocked axes for the remaining substeps
        if (hit.x) step.x = 0;
        if (hit.y) step.y = 0;
        if (hit.z) step.z = 0;
    }
}

// void SystemMove::apply(std::vector<void*> &data)
// {
// 	glm::vec3* pos = (glm::vec3*)data[1];
// 	glm::vec3* movement = (glm::vec3*)data[2];

// 	std::vector<std::vector<AChunk*>> *tabChunks = (std::vector<std::vector<AChunk*>>*)data[3];
// 	std::mutex *tabChunks_mutex = (std::mutex*)data[4];


// 	std::mutex *entityPos_mutex = (std::mutex*)data[5];

// 	AChunk *chunk = getChunk(*tabChunks, *tabChunks_mutex, *pos);

// 	if (!chunk)
// 		return ;

// 	entityPos_mutex->lock();

// 	bool collideX = false, collideY = false, collideZ = false;

	
// 	if (!collide(pos, movement, tabChunks, tabChunks_mutex, chunk, collideX, collideY, collideZ))
// 	{
// 		// std::cout << "move collide" << std::endl;
// 		// std::cout << "move collide" << std::endl;
// 		entityPos_mutex->unlock();
// 		chunk->deleter();
// 		return ;
// 	}


//     if (!collideX)
// 		pos->x += movement->x;
//     if (!collideY)
// 		pos->y += movement->y;
//     if (!collideZ)
// 		pos->z += movement->z;

// 	entityPos_mutex->unlock();

// }

SystemChase::SystemChase()
{
	flag_components.set(0);
	flag_components.set(1);
	flag_info.set(0);
	flag_info.set(2);
}

SystemChase::~SystemChase()
{
}

void SystemChase::apply(std::vector<void*> &data)
{
	std::bitset<8> *flag_info = (std::bitset<8>*)data[0];
	glm::vec3 pos = *(glm::vec3*)data[1];
	glm::vec3* movement = (glm::vec3*)data[2];
	std::vector<std::vector<AChunk*>> *tabChunks = (std::vector<std::vector<AChunk*>>*)data[3];
	std::mutex *tabChunks_mutex = (std::mutex*)data[4];
	glm::vec3 playerPos = *(glm::vec3*)data[5];

	movement->x = 0;
	movement->y = 0;

	AChunk *chunk = getChunk(*tabChunks, *tabChunks_mutex, pos);

	if (!chunk)
		return ;

	

	glm::vec3 direction = playerPos - pos;
	direction.z = 0;
	direction = glm::normalize(direction);
	direction *= 0.5f;
	
	
	movement->x = direction.x;
	movement->y = direction.y;

	// bool collideX = false, collideY = false, collideZ = false;
	// if (!collide(&pos, movement, tabChunks, tabChunks_mutex, chunk, collideX, collideY, collideZ))
	// {
	// 	// std::cout << "chase collide" << std::endl;
	// 	tabChunks_mutex->lock();
	// 	chunk->deleter();
	// 	tabChunks_mutex->unlock();
	// 	return ;
	// }

	// if (flag_info->test(0) && (collideX || collideY))
	// 	movement->z = 0.5;
	// if (collideX)
	// 	movement->x = 0;
	// if (collideY)
	// 	movement->y = 0;


	tabChunks_mutex->lock();
	chunk->deleter();
	tabChunks_mutex->unlock();
}



