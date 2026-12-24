#ifndef TYPES_HPP
#define TYPES_HPP

#include <glm/glm.hpp>
#include <vector>
#include <cstdint>

#include <classes/Bounds.hpp>

struct Vertex
{
    glm::vec3   Position;
	int 		light;
};

struct Vertex_texture
{
    glm::vec3   Position;
	int 		light;
	glm::vec2	texCoord;
	int 		blockType;
};

/* The bytes of some vertices, to copy them to the GPU. Who made them still owns them */
struct t_vbo_data
{
	void	*data = NULL;
	size_t	size = 0;
};

struct info_VAO
{
	std::vector<unsigned char>	vertices;
	std::vector<unsigned int>	indices;
	t_bounds					bounds;
	glm::ivec2 					pos;
	std::uint64_t				sequence;
};

struct vao_delete_operation
{
	glm::ivec2		pos;
	std::uint64_t	sequence;
};


struct VAO_data
{
	u_int 						VAO;
	std::uint64_t				sequence;
};

#endif