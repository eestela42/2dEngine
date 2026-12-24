#ifndef CHUNK_MESHES_HPP
#define CHUNK_MESHES_HPP

#include <classes/Frustum.hpp>
#include <classes/Ranges.hpp>
#include <classes/Shader.hpp>
#include <classes/types.hpp>
#include <glad/glad.h>
#include <vector>

/*
The meshes of all the chunks, in one buffer of vertices and one of indices.
So a view (the camera, a shadow map) is one call to OpenGL, and not one for each chunk.

	id = chunk_meshes_add(&meshes, info);	chunk_meshes_remove(&meshes, id);
	chunk_meshes_draw(&meshes, &frustum);	what the frustum sees, with the active shader
*/

/* A part of the buffers. indices 0: this id is free */
typedef struct s_chunk_mesh
{
	int			first_vertex;
	int			vertices;
	int			first_index;
	int			indices;
	t_bounds	bounds;
}	t_chunk_mesh;

/* The format of OpenGL */
typedef struct s_chunk_command
{
	GLuint	indices;
	GLuint	instances;
	GLuint	first_index;
	GLint	first_vertex;
	GLuint	first_instance;
}	t_chunk_command;

typedef struct s_chunk_meshes
{
	GLuint							vao;
	GLuint							vertices;
	GLuint							indices;
	GLuint							commands;
	int								stride;			// bytes of a vertex
	t_ranges						vertex_ranges;
	t_ranges						index_ranges;
	std::vector<t_chunk_mesh>		meshes;			// by id
	std::vector<int>				free_ids;
	int								count;
	std::vector<t_chunk_command>	seen;			// by the view that is drawn
}	t_chunk_meshes;

/* shader: its attributes are the ones of the vertices */
void		chunk_meshes_create(t_chunk_meshes *meshes, Shader *shader);
void		chunk_meshes_free(t_chunk_meshes *meshes);
int			chunk_meshes_add(t_chunk_meshes *meshes, const info_VAO *info);
void		chunk_meshes_remove(t_chunk_meshes *meshes, int id);
/* Returns how many chunks were drawn */
int			chunk_meshes_draw(t_chunk_meshes *meshes, const t_frustum *frustum);
/* The distances of the closest and the furthest parts of what the frustum sees, (0, 0) for nothing */
glm::vec2	chunk_meshes_depths(const t_chunk_meshes *meshes, const t_frustum *frustum, glm::vec3 position, glm::vec3 direction);

#endif
