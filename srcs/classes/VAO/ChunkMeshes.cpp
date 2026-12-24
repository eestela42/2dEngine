#include <classes/VAO/ChunkMeshes.hpp>

#include <algorithm>
#include <cfloat>

#define FIRST_ROOM	(1 << 18)		// vertices or indices: then twice more each time it is full

/* The buffers change when they grow: the VAO must know the new ones */
static void	attach(const t_chunk_meshes *meshes)
{
	glVertexArrayVertexBuffer(meshes->vao, 0, meshes->vertices, 0, meshes->stride);
	glVertexArrayElementBuffer(meshes->vao, meshes->indices);
}

/* A bigger buffer, with what the old one had */
static void	grow(GLuint *buffer, t_ranges *ranges, int needed, int size)
{
	const int	old_room = ranges->room;
	int			room = std::max(old_room, FIRST_ROOM);
	GLuint		bigger;

	while (room - old_room < needed)
		room *= 2;
	glCreateBuffers(1, &bigger);
	glNamedBufferData(bigger, (GLsizeiptr)room * size, NULL, GL_STATIC_DRAW);
	if (old_room > 0)
		glCopyNamedBufferSubData(*buffer, bigger, 0, 0, (GLsizeiptr)old_room * size);
	glDeleteBuffers(1, buffer);
	*buffer = bigger;
	ranges_grow(ranges, room);
}

static int	take(t_chunk_meshes *meshes, GLuint *buffer, t_ranges *ranges, int count, int size)
{
	int first = ranges_take(ranges, count);

	if (first >= 0)
		return first;
	grow(buffer, ranges, count, size);
	attach(meshes);
	return ranges_take(ranges, count);
}

void	chunk_meshes_create(t_chunk_meshes *meshes, Shader *shader)
{
	*meshes = {};
	glCreateVertexArrays(1, &meshes->vao);
	glCreateBuffers(1, &meshes->commands);
	for (const t_vertexAttribute &attribute : shader->GetVertexAttributes())
	{
		if (attribute.type == GL_FLOAT)
			glVertexArrayAttribFormat(meshes->vao, attribute.location, attribute.size, GL_FLOAT, GL_FALSE, meshes->stride);
		else
			glVertexArrayAttribIFormat(meshes->vao, attribute.location, attribute.size, attribute.type, meshes->stride);
		glVertexArrayAttribBinding(meshes->vao, attribute.location, 0);
		glEnableVertexArrayAttrib(meshes->vao, attribute.location);
		meshes->stride += attribute.size * 4;
	}
}

void	chunk_meshes_free(t_chunk_meshes *meshes)
{
	for (GLuint buffer : {meshes->vertices, meshes->indices, meshes->commands})
		glDeleteBuffers(1, &buffer);
	glDeleteVertexArrays(1, &meshes->vao);
}

int		chunk_meshes_add(t_chunk_meshes *meshes, const info_VAO *info)
{
	t_chunk_mesh	mesh = {};
	int				id = (int)meshes->meshes.size();

	mesh.vertices = (int)info->vertices.size() / meshes->stride;
	mesh.indices = (int)info->indices.size();
	mesh.bounds = info->bounds;
	mesh.first_vertex = take(meshes, &meshes->vertices, &meshes->vertex_ranges, mesh.vertices, meshes->stride);
	mesh.first_index = take(meshes, &meshes->indices, &meshes->index_ranges, mesh.indices, sizeof(GLuint));
	if (mesh.vertices > 0)
		glNamedBufferSubData(meshes->vertices, (GLintptr)mesh.first_vertex * meshes->stride, info->vertices.size(), info->vertices.data());
	if (mesh.indices > 0)
		glNamedBufferSubData(meshes->indices, (GLintptr)mesh.first_index * sizeof(GLuint), mesh.indices * sizeof(GLuint), info->indices.data());
	meshes->count++;
	if (meshes->free_ids.empty())
		meshes->meshes.push_back(mesh);
	else
	{
		id = meshes->free_ids.back();
		meshes->free_ids.pop_back();
		meshes->meshes[id] = mesh;
	}
	return id;
}

void	chunk_meshes_remove(t_chunk_meshes *meshes, int id)
{
	const t_chunk_mesh *mesh = &meshes->meshes[id];

	ranges_give(&meshes->vertex_ranges, mesh->first_vertex, mesh->vertices);
	ranges_give(&meshes->index_ranges, mesh->first_index, mesh->indices);
	meshes->meshes[id] = {};
	meshes->free_ids.push_back(id);
	meshes->count--;
}

int		chunk_meshes_draw(t_chunk_meshes *meshes, const t_frustum *frustum)
{
	meshes->seen.clear();
	for (const t_chunk_mesh &mesh : meshes->meshes)
		if (mesh.indices > 0 && frustum_sees_box(frustum, &mesh.bounds))
			meshes->seen.push_back({(GLuint)mesh.indices, 1, (GLuint)mesh.first_index, mesh.first_vertex, 0});
	if (meshes->seen.empty())
		return 0;
	/* new memory each time: the GPU can still read the commands of the last view */
	glNamedBufferData(meshes->commands, meshes->seen.size() * sizeof(t_chunk_command), meshes->seen.data(), GL_STREAM_DRAW);
	glBindVertexArray(meshes->vao);
	glBindBuffer(GL_DRAW_INDIRECT_BUFFER, meshes->commands);
	glMultiDrawElementsIndirect(GL_TRIANGLES, GL_UNSIGNED_INT, NULL, (GLsizei)meshes->seen.size(), 0);
	glBindBuffer(GL_DRAW_INDIRECT_BUFFER, 0);
	glBindVertexArray(0);
	return (int)meshes->seen.size();
}

glm::vec2	chunk_meshes_depths(const t_chunk_meshes *meshes, const t_frustum *frustum, glm::vec3 position, glm::vec3 direction)
{
	glm::vec2 seen(FLT_MAX, 0);

	for (const t_chunk_mesh &mesh : meshes->meshes)
	{
		if (mesh.indices == 0 || !frustum_sees_box(frustum, &mesh.bounds))
			continue;
		const glm::vec2 depths = box_depths(&mesh.bounds, position, direction);
		seen.x = std::min(seen.x, depths.x);
		seen.y = std::max(seen.y, depths.y);
	}
	return glm::vec2(glm::clamp(seen.x, 0.0f, seen.y), seen.y);
}
