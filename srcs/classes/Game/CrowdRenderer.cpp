#include <classes/Game/CrowdRenderer.hpp>
#include <classes/Game/EntityModels.hpp>

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstring>
#include <map>
#include <string>
#include <vector>

/* The same in the shaders. 0 is for the ragdolls */
enum e_binding
{
	BIND_BEFORE = 1,
	BIND_NOW,
	BIND_VIEWS,
	BIND_COMMANDS,
	BIND_LISTS
};

#define CULL_GROUP		64			// local_size_x of shaders/entity_cull
#define THREADS			4			// that copy the poses: the others are for the simulation

static double	now_us()
{
	return std::chrono::duration<double, std::micro>(std::chrono::steady_clock::now().time_since_epoch()).count();
}

/* times the flash of the pose. More than 1: brighter than what the sun lights */
static glm::vec3	flash_color(int model)
{
	switch (model)
	{
	case MODEL_WALKER:	return glm::vec3(0.45f, 0.02f, 0.01f);
	case MODEL_BULLET:	return glm::vec3(9, 3.6f, 0.8f);
	case MODEL_SPIT:	return glm::vec3(0.22f, 0.7f, 0.05f);
	}
	return glm::vec3(1.6f, 0.35f, 0.08f);		// the bomb gets red hot
}

/*** The models ***/

/* Alive or dead: the same shape and the same pictures */
static bool	is_walker(int model)
{
	return model == MODEL_WALKER || model == MODEL_BODY;
}

/* The sphere around the model, with its limbs wherever the walk can bring them */
static t_crowd_shape	find_shape(int model, const std::vector<t_entity_vertex> &vertices)
{
	t_crowd_shape	shape = {0, 0, 0, is_walker(model) ? DETAIL_COUNT : DETAIL_IMPOSTOR};
	float			lowest = 0, highest = 0;

	for (const t_entity_vertex &vertex : vertices)
	{
		lowest = std::min(lowest, vertex.pos.y);
		highest = std::max(highest, vertex.pos.y);
	}
	shape.middle = (lowest + highest) / 2;
	for (const t_entity_vertex &vertex : vertices)
		for (int step = -8; step <= 8; step++)
		{
			const float		angle = vertex.limb.x * WALKER_SWING_ANGLE * step / 8;
			const float		y = vertex.pos.y - vertex.limb.y, z = vertex.pos.z;
			const glm::vec3	pos(vertex.pos.x, vertex.limb.y + std::cos(angle) * y - std::sin(angle) * z - shape.middle,
				std::sin(angle) * y + std::cos(angle) * z);

			shape.radius = std::max(shape.radius, glm::length(pos));
		}
	/* a body falls around its feet, on any side */
	if (model == MODEL_BODY)
	{
		shape.radius += shape.middle;
		shape.middle = 0;
	}
	/* a bullet is long, not high: what counts is how big it looks */
	shape.height = std::max(highest - lowest, model == MODEL_BULLET ? 2 * shape.radius : 0);
	return shape;
}

/* Vertices that are the same become one, with several indices: the GPU computes it once */
static void	add_mesh(const std::vector<t_entity_vertex> &mesh, t_draw_command *command,
				std::vector<t_entity_vertex> &vertices, std::vector<uint32_t> &indices)
{
	std::map<std::string, uint32_t>	known;

	command->first_vertex = (GLint)vertices.size();
	command->first_index = (GLuint)indices.size();
	command->indices = (GLuint)mesh.size();
	for (const t_entity_vertex &vertex : mesh)
	{
		const auto found = known.insert({std::string((const char *)&vertex, sizeof(vertex)), (uint32_t)known.size()});

		if (found.second)
			vertices.push_back(vertex);
		indices.push_back(found.first->second);
	}
}

static void	attribute(GLuint location, int size, size_t offset)
{
	glEnableVertexAttribArray(location);
	glVertexAttribPointer(location, size, GL_FLOAT, GL_FALSE, sizeof(t_entity_vertex), (void *)offset);
}

static void	create_models(t_crowd_renderer *crowd)
{
	const uint32_t					square[6] = {0, 1, 2, 2, 1, 3};
	std::vector<t_entity_vertex>	vertices;
	std::vector<uint32_t>			indices;

	for (int m = 0; m < MODEL_COUNT; m++)
	{
		t_draw_command *commands = &crowd->commands[m * DETAIL_COUNT];

		crowd->shapes[m] = find_shape(m, entity_model(m));
		add_mesh(entity_model(m), &commands[DETAIL_FULL], vertices, indices);
		add_mesh(entity_model_simple(m), &commands[DETAIL_SIMPLE], vertices, indices);
		/* its shader only looks at gl_VertexID */
		commands[DETAIL_IMPOSTOR].indices = 6;
		commands[DETAIL_IMPOSTOR].first_index = (GLuint)indices.size();
		indices.insert(indices.end(), square, square + 6);
	}
	glGenVertexArrays(1, &crowd->vao);
	glGenBuffers(1, &crowd->vertices);
	glGenBuffers(1, &crowd->indices);
	glBindVertexArray(crowd->vao);
	glBindBuffer(GL_ARRAY_BUFFER, crowd->vertices);
	glBufferData(GL_ARRAY_BUFFER, vertices.size() * sizeof(t_entity_vertex), vertices.data(), GL_STATIC_DRAW);
	attribute(0, 3, offsetof(t_entity_vertex, pos));
	attribute(1, 3, offsetof(t_entity_vertex, normal));
	attribute(2, 2, offsetof(t_entity_vertex, uv));
	attribute(3, 3, offsetof(t_entity_vertex, limb));
	glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, crowd->indices);
	glBufferData(GL_ELEMENT_ARRAY_BUFFER, indices.size() * sizeof(uint32_t), indices.data(), GL_STATIC_DRAW);
	glBindVertexArray(0);
}

/*** The buffers ***/

/*
GL_STATIC_DRAW even for what changes: with GL_DYNAMIC_DRAW, Mesa (d3d12) keeps the buffer in the memory of the CPU,
and a shader that writes there is 100 times slower.
*/
static void	resize_buffer(GLuint buffer, size_t size)
{
	glBindBuffer(GL_SHADER_STORAGE_BUFFER, buffer);
	glBufferData(GL_SHADER_STORAGE_BUFFER, size, NULL, GL_STATIC_DRAW);
}

/* Twice as much as before when it is too small: it does not happen often */
static void	make_room(t_crowd_renderer *crowd, int entities)
{
	if (entities <= crowd->poses_room)
		return;
	crowd->poses_room = std::max(entities, 2 * crowd->poses_room);
	for (GLuint buffer : crowd->poses)
		resize_buffer(buffer, crowd->poses_room * sizeof(t_crowd_pose));
}

/* All the lists, one after the other: each one has room for everybody. Fill where they start in the commands */
static void	place_lists(t_crowd_renderer *crowd, t_draw_command *commands, int views)
{
	size_t room = 0;

	for (int v = 0; v < views; v++)
		for (int m = 0; m < MODEL_COUNT; m++)
			for (int d = 0; d < DETAIL_COUNT; d++)
			{
				t_draw_command *command = &commands[v * CROWD_COMMANDS + m * DETAIL_COUNT + d];

				*command = crowd->commands[m * DETAIL_COUNT + d];
				command->first_instance = (GLuint)room;
				if (d < crowd->shapes[m].details)
					room += crowd->sources[m].count;
			}
	if (room <= crowd->lists_room)
		return;
	crowd->lists_room = std::max(room, 2 * crowd->lists_room);
	resize_buffer(crowd->lists, crowd->lists_room * sizeof(GLuint));
}

void	crowd_renderer_create(t_crowd_renderer *crowd, ShaderHandler *shaders, GLuint atlas)
{
	crowd->cull_shader = shaders->GetShader("entity_cull");
	crowd->shaders[0] = shaders->GetShader("entity");
	crowd->shaders[1] = shaders->GetShader("entity_shadow");
	crowd->impostor_shaders[0] = shaders->GetShader("impostor");
	crowd->impostor_shaders[1] = shaders->GetShader("impostor_shadow");
	crowd->atlas = atlas;
	crowd->workers.wanted = THREADS;
	create_models(crowd);

	const t_draw_command	*walker = &crowd->commands[MODEL_WALKER * DETAIL_COUNT + DETAIL_FULL];
	const t_crowd_shape		*shape = &crowd->shapes[MODEL_WALKER];
	impostors_create(&crowd->impostors, shaders->GetShader("impostor_bake"), atlas, crowd->vao,
		walker->indices, walker->first_index, walker->first_vertex, shape->middle, shape->radius);

	glGenBuffers(2, crowd->poses);
	glGenBuffers(1, &crowd->views);
	glGenBuffers(1, &crowd->draws);
	glGenBuffers(1, &crowd->lists);
	glGenBuffers(CROWD_READ_BACK, crowd->read_back);
	resize_buffer(crowd->views, CROWD_MAX_VIEWS * sizeof(t_entity_view));
	resize_buffer(crowd->draws, CROWD_MAX_VIEWS * CROWD_COMMANDS * sizeof(t_draw_command));
	resize_buffer(crowd->lists, sizeof(GLuint));
	for (GLuint buffer : crowd->read_back)
		{
		glBindBuffer(GL_COPY_WRITE_BUFFER, buffer);
		glBufferData(GL_COPY_WRITE_BUFFER, CROWD_COMMANDS * sizeof(t_draw_command), NULL, GL_STREAM_READ);
	}

	/* the number of the entity: one for each instance, from the list of what is drawn */
	glBindVertexArray(crowd->vao);
	glBindBuffer(GL_ARRAY_BUFFER, crowd->lists);
	glEnableVertexAttribArray(4);
	glVertexAttribIPointer(4, 1, GL_UNSIGNED_INT, sizeof(GLuint), NULL);
	glVertexAttribDivisor(4, 1);
	glBindVertexArray(0);
}

void	crowd_renderer_free(t_crowd_renderer *crowd)
{
	workers_stop(&crowd->workers);
	impostors_free(&crowd->impostors);
	for (GLuint buffer : {crowd->vertices, crowd->indices, crowd->poses[0], crowd->poses[1], crowd->views, crowd->draws, crowd->lists})
		glDeleteBuffers(1, &buffer);
	glDeleteBuffers(CROWD_READ_BACK, crowd->read_back);
	for (GLsync fence : crowd->read_ready)
		glDeleteSync(fence);
	glDeleteVertexArrays(1, &crowd->vao);
}

/*** Each frame ***/

/* From the snapshot, once per tick: a million poses are 2 x 16 MB */
static void	send_poses(t_crowd_renderer *crowd, const t_snapshot *snapshot)
{
	int				first[MODEL_COUNT + 1] = {};
	t_crowd_pose	*poses[2] = {};
	const double	start = now_us();

	if (crowd->snapshot == snapshot && crowd->time == snapshot->time)
		return;
	crowd->snapshot = snapshot;
	crowd->time = snapshot->time;
	make_room(crowd, snapshot->count);
	for (int i = 0; i < 2 && snapshot->count > 0; i++)
	{
		glBindBuffer(GL_SHADER_STORAGE_BUFFER, crowd->poses[i]);
		/* what it had is not needed: OpenGL gives other memory if the GPU still reads the old one */
		poses[i] = (t_crowd_pose *)glMapBufferRange(GL_SHADER_STORAGE_BUFFER, 0,
			snapshot->count * sizeof(t_crowd_pose), GL_MAP_WRITE_BIT | GL_MAP_INVALIDATE_BUFFER_BIT);
	}
	const double	mapped = now_us();
	if (poses[0] && poses[1])
		crowd_poses(&crowd->workers, snapshot, poses[0], poses[1], first);
	const double	filled = now_us();
	for (int i = 0; i < 2; i++)
		if (poses[i])
		{
			glBindBuffer(GL_SHADER_STORAGE_BUFFER, crowd->poses[i]);
			glUnmapBuffer(GL_SHADER_STORAGE_BUFFER);
		}
	for (int m = 0; m < MODEL_COUNT; m++)
		if (!crowd->sources[m].outside)
			crowd->sources[m] = {crowd->poses[0], crowd->poses[1], first[m], first[m + 1] - first[m], false};
	crowd->times.fill += filled - mapped;
	crowd->times.upload += mapped - start + now_us() - filled;
}

void	crowd_renderer_use(t_crowd_renderer *crowd, int model, GLuint before, GLuint now, int first, int slots)
{
	if (before)
		crowd->sources[model] = {before, now, first, slots, true};
	else
	{
		crowd->sources[model] = {};
		crowd->snapshot = NULL;			// it has to be read again
	}
}

static void	bind_poses(const t_crowd_source *source)
{
	glBindBufferBase(GL_SHADER_STORAGE_BUFFER, BIND_BEFORE, source->before);
	glBindBufferBase(GL_SHADER_STORAGE_BUFFER, BIND_NOW, source->now);
}

/* How many entities the camera saw, for the menu. Some frames late: the GPU is never waited for */
static void	count_drawn(t_crowd_renderer *crowd)
{
	const int	slot = crowd->frame++ % CROWD_READ_BACK;

	glBindBuffer(GL_COPY_WRITE_BUFFER, crowd->read_back[slot]);
	if (crowd->read_ready[slot] && glClientWaitSync(crowd->read_ready[slot], 0, 0) != GL_TIMEOUT_EXPIRED)
	{
		t_draw_command commands[CROWD_COMMANDS];

		glGetBufferSubData(GL_COPY_WRITE_BUFFER, 0, sizeof(commands), commands);
		crowd->drawn = 0;
		for (const t_draw_command &command : commands)
			crowd->drawn += command.instances;
	}
	glDeleteSync(crowd->read_ready[slot]);
	glBindBuffer(GL_COPY_READ_BUFFER, crowd->draws);
	glCopyBufferSubData(GL_COPY_READ_BUFFER, GL_COPY_WRITE_BUFFER, 0, 0, CROWD_COMMANDS * sizeof(t_draw_command));
	crowd->read_ready[slot] = glFenceSync(GL_SYNC_GPU_COMMANDS_COMPLETE, 0);
}

/* The GPU makes the lists */
static void	cull(t_crowd_renderer *crowd, int views)
{
	Shader *shader = crowd->cull_shader;

	/* poses that a simulation has just written on the GPU */
	glMemoryBarrier(GL_SHADER_STORAGE_BARRIER_BIT);
	shader->Use();
	shader->SetFloat("blend", crowd->blend);
	shader->SetInt("viewCount", views);
	shader->SetInt("commandsPerView", CROWD_COMMANDS);
	glBindBufferBase(GL_SHADER_STORAGE_BUFFER, BIND_VIEWS, crowd->views);
	glBindBufferBase(GL_SHADER_STORAGE_BUFFER, BIND_COMMANDS, crowd->draws);
	glBindBufferBase(GL_SHADER_STORAGE_BUFFER, BIND_LISTS, crowd->lists);
	for (int m = 0; m < MODEL_COUNT; m++)
	{
		const t_crowd_shape		*shape = &crowd->shapes[m];
		const t_crowd_source	*source = &crowd->sources[m];

		if (source->count == 0)
			continue;
		bind_poses(source);
		shader->SetInt("firstEntity", source->first);
		shader->SetInt("entityCount", source->count);
		shader->SetInt("firstCommand", m * DETAIL_COUNT);
		shader->SetFloat("attacks", is_walker(m));
		shader->SetFloat("lying", m == MODEL_BODY);
		shader->SetInt("details", shape->details);
		shader->SetFloat4("shape", shape->middle, shape->radius, shape->height, 0);
		glDispatchCompute((source->count + CULL_GROUP - 1) / CULL_GROUP, 1, 1);
	}
	glMemoryBarrier(GL_COMMAND_BARRIER_BIT | GL_VERTEX_ATTRIB_ARRAY_BARRIER_BIT | GL_BUFFER_UPDATE_BARRIER_BIT);
}

void	crowd_renderer_update(t_crowd_renderer *crowd, const t_snapshot *snapshot, float blend,
			const t_entity_view *views, int count)
{
	t_draw_command commands[CROWD_MAX_VIEWS * CROWD_COMMANDS];

	send_poses(crowd, snapshot);
	crowd->blend = blend;
	crowd->total = 0;
	for (const t_crowd_source &source : crowd->sources)
		crowd->total += source.count;
	std::copy(views, views + count, crowd->seen);
	place_lists(crowd, commands, count);
	glBindBuffer(GL_SHADER_STORAGE_BUFFER, crowd->draws);
	glBufferSubData(GL_SHADER_STORAGE_BUFFER, 0, count * CROWD_COMMANDS * sizeof(t_draw_command), commands);
	glBindBuffer(GL_SHADER_STORAGE_BUFFER, crowd->views);
	glBufferSubData(GL_SHADER_STORAGE_BUFFER, 0, count * sizeof(t_entity_view), views);
	cull(crowd, count);
	count_drawn(crowd);
}

/* A part of the commands of a view: some details of a model */
static void	draw_details(const t_crowd_renderer *crowd, Shader *shader, int view, int model, int detail, int count)
{
	const glm::vec3	flash = flash_color(model);
	const int		first = view * CROWD_COMMANDS + model * DETAIL_COUNT + detail;

	if (crowd->sources[model].count == 0)
		return;
	bind_poses(&crowd->sources[model]);
	shader->SetFloat("attacks", is_walker(model));
	shader->SetFloat("lying", model == MODEL_BODY);
	shader->SetFloat("staggering", crowd->staggering && model == MODEL_WALKER);
	shader->SetFloat4("flashColor", flash.r, flash.g, flash.b, 0);
	glMultiDrawElementsIndirect(GL_TRIANGLES, GL_UNSIGNED_INT, (void *)(first * sizeof(t_draw_command)), count, 0);
}

void	crowd_renderer_draw(t_crowd_renderer *crowd, int i, bool shadow)
{
	const t_entity_view	*view = &crowd->seen[i];
	const t_crowd_shape	*walker = &crowd->shapes[MODEL_WALKER];

	if (crowd->total == 0)
		return;
	glBindBuffer(GL_DRAW_INDIRECT_BUFFER, crowd->draws);
	glBindVertexArray(crowd->vao);

	Shader *shader = crowd->shaders[shadow];
	shader->Use();
	shader->Setmat4("matrix", view->matrix);
	shader->SetFloat("blend", crowd->blend);
	shader->SetTexture("entityTexture", crowd->atlas, GL_TEXTURE0);
	for (int m = 0; m < MODEL_COUNT; m++)
		draw_details(crowd, shader, i, m, DETAIL_FULL, 2);

	shader = crowd->impostor_shaders[shadow];
	shader->Use();
	shader->Setmat4("matrix", view->matrix);
	shader->SetFloat("blend", crowd->blend);
	shader->SetFloat4("eye", view->eye.x, view->eye.y, view->eye.z, view->eye.w);
	shader->SetFloat4("shape", walker->middle, walker->radius, 0, 0);
	impostors_send(&crowd->impostors, shader);
	for (int m : {MODEL_WALKER, MODEL_BODY})
		draw_details(crowd, shader, i, m, DETAIL_IMPOSTOR, 1);
	glBindVertexArray(0);
	glBindBuffer(GL_DRAW_INDIRECT_BUFFER, 0);
}
