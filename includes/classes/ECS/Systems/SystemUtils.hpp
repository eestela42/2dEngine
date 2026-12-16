#ifndef ECS_SYSTEM_UTILS_HPP
#define ECS_SYSTEM_UTILS_HPP

#include <classes/World/AChunk.hpp>
#include <mutex>
#include <vector>

AChunk *getChunk(std::vector<std::vector<AChunk*>> &tabChunks, std::mutex &tabChunks_mutex, glm::vec3 pos);
glm::ivec3 getModPos(glm::vec3 pos);
bool collide(glm::vec3 &pos, const glm::vec3 &movement, const glm::vec3 &size,
	std::vector<std::vector<AChunk*>> &tabChunks, std::mutex &tabChunks_mutex,
	AChunk *chunk, glm::bvec3 &hit);

#endif
