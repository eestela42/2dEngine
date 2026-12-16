#include <classes/ECS/Systems/SystemMove.hpp>
#include <classes/ECS/Systems/SystemUtils.hpp>
#include <algorithm>
#include <cmath>
#include <mutex>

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
    glm::vec3 *positions = array<glm::vec3>(0);
    glm::vec3 *movements = array<glm::vec3>(1);
    auto &tabChunks     = *static_cast<std::vector<std::vector<AChunk*>>*>(data[0]);
    auto &tabChunks_mutex = *static_cast<std::mutex*>(data[1]);
    auto &entityPos_mutex = *static_cast<std::mutex*>(data[2]);

    const glm::vec3 size(1.f);   // same box as before: 1 voxel cube (adjust for your player)

    for (unsigned int entity_id : entity_ids)
    {
        if (!hasRequiredFlags(entity_id))
            continue;

        glm::vec3 &pos = positions[entity_id];
        glm::vec3 &movement = movements[entity_id];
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
                break;

            glm::bvec3 hit;
            bool ok = collide(pos, step, size, tabChunks, tabChunks_mutex, chunk, hit);
            chunk->deleter();          // always release, success or failure
            if (!ok)
                break;                // a neighbor chunk isn't loaded: don't move this frame

            // Stop pushing on blocked axes for the remaining substeps
            if (hit.x) step.x = 0;
            if (hit.y) step.y = 0;
            if (hit.z) step.z = 0;
        }
    }
}

