#include <classes/Game/EntityRenderer.hpp>
#include <classes/Texture/TextureLoader.hpp>

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <vector>

typedef struct s_entity_vertex
{
	glm::vec3	pos;
	glm::vec3	normal;
	glm::vec2	uv;
	glm::vec2	limb;		// swing direction (0 = does not move), height of the joint
}	t_entity_vertex;

/*
A model is a list of boxes, in pixels. y = 0 is the ground, +z is the front.
(u, v) is the top left corner of the box in the texture, unfolded like a Minecraft skin :

	        [ top  ][bottom]
	[right ][front ][ left ][ back ]
*/
typedef struct s_box
{
	float	x, y, z;		// lowest corner
	float	w, h, d;
	float	u, v;
	float	swing;
	float	joint;
}	t_box;

typedef struct s_model_info
{
	const char	*texture;
	float		pixel;		// size of a pixel in blocks
	int			box_count;
	t_box		boxes[6];
}	t_model_info;

static const t_model_info	g_models[MODEL_COUNT] = {
	/* MODEL_WALKER : uses a 64x64 skin */
	{"textures/entity/walker.png", 0.75f / 16, 6, {
		{-4, 24, -4,	8, 8, 8,	0, 0,	0, 0},		// head
		{-4, 12, -2,	8, 12, 4,	16, 16,	0, 0},		// body
		{-8, 12, -2,	4, 12, 4,	40, 16,	-1, 22},	// right arm
		{4, 12, -2,		4, 12, 4,	40, 16,	1, 22},		// left arm
		{-4, 0, -2,		4, 12, 4,	0, 16,	1, 12},		// right leg
		{0, 0, -2,		4, 12, 4,	0, 16,	-1, 12},	// left leg
	}},
	/* MODEL_BOMB */
	{"textures/entity/bomb.png", 1.0f / 16, 2, {
		{-4, 0, -4,		8, 8, 8,	0, 0,	0, 0},
		{-1, 8, -1,		2, 3, 2,	0, 16,	0, 0},		// fuse
	}},
	/* MODEL_BLAST : a rough ball with a radius of 1 block */
	{"textures/entity/blast.png", 1.0f / 8, 3, {
		{-8, -5, -5,	16, 10, 10,	0, 0,	0, 0},
		{-5, -8, -5,	10, 16, 10,	0, 0,	0, 0},
		{-5, -5, -8,	10, 10, 16,	0, 0,	0, 0},
	}},
};

/* origin is the bottom left corner of the face, right and up are its sides. The uv rect is in pixels. */
static void	add_face(std::vector<t_entity_vertex> &out, const t_box *box, float pixel, glm::vec2 texture_size,
	glm::vec3 origin, glm::vec3 right, glm::vec3 up, float u, float v, float w, float h)
{
	const glm::vec2	corners[6] = {{0, 0}, {1, 0}, {1, 1}, {0, 0}, {1, 1}, {0, 1}};
	const glm::vec3	normal = glm::normalize(glm::cross(right, up));

	for (int i = 0; i < 6; i++)
	{
		t_entity_vertex vertex;
		vertex.pos = (origin + right * corners[i].x + up * corners[i].y) * pixel;
		vertex.normal = normal;
		/* the textures are flipped when loaded : v goes up */
		vertex.uv.x = (u + w * corners[i].x) / texture_size.x;
		vertex.uv.y = 1 - (v + h * (1 - corners[i].y)) / texture_size.y;
		vertex.limb = glm::vec2(box->swing, box->joint * pixel);
		out.push_back(vertex);
	}
}

static void	add_box(std::vector<t_entity_vertex> &out, const t_box *b, float pixel, glm::vec2 size)
{
	const glm::vec3	lo(b->x, b->y, b->z);
	const glm::vec3	x(b->w, 0, 0);
	const glm::vec3	y(0, b->h, 0);
	const glm::vec3	z(0, 0, b->d);
	const float		side = b->v + b->d;

	add_face(out, b, pixel, size, lo,				z, y,	b->u, side, b->d, b->h);						// right
	add_face(out, b, pixel, size, lo + z,			x, y,	b->u + b->d, side, b->w, b->h);					// front
	add_face(out, b, pixel, size, lo + x + z,		-z, y,	b->u + b->d + b->w, side, b->d, b->h);			// left
	add_face(out, b, pixel, size, lo + x,			-x, y,	b->u + 2 * b->d + b->w, side, b->w, b->h);		// back
	add_face(out, b, pixel, size, lo + y + z,		x, -z,	b->u + b->d, b->v, b->w, b->d);					// top
	add_face(out, b, pixel, size, lo,				x, z,	b->u + b->d + b->w, b->v, b->w, b->d);			// bottom
}

static void	attribute(GLuint location, int size, size_t stride, size_t offset, GLuint divisor)
{
	glEnableVertexAttribArray(location);
	glVertexAttribPointer(location, size, GL_FLOAT, GL_FALSE, (GLsizei)stride, (void *)offset);
	glVertexAttribDivisor(location, divisor);
}

static void	create_model(t_entity_model *model, const t_model_info *info)
{
	std::vector<t_entity_vertex>	vertices;
	const Texture					texture = TextureLoader::LoadTexture(info->texture);

	model->texture = texture.id;
	glBindTexture(GL_TEXTURE_2D, texture.id);
	glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);	// no mipmap : the faces would mix
	glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);

	for (int i = 0; i < info->box_count; i++)
		add_box(vertices, &info->boxes[i], info->pixel, glm::vec2(texture.width, texture.height));
	model->vertex_count = (GLsizei)vertices.size();
	/* a limb turns around its joint, then the body turns around the feet */
	model->radius = 0;
	for (const t_entity_vertex &vertex : vertices)
	{
		const float joint = vertex.limb.y;
		model->radius = std::max(model->radius, joint + glm::length(vertex.pos - glm::vec3(0, joint, 0)));
	}

	glGenVertexArrays(1, &model->vao);
	glGenBuffers(1, &model->vertex_vbo);
	glGenBuffers(1, &model->instance_vbo);
	glBindVertexArray(model->vao);

	glBindBuffer(GL_ARRAY_BUFFER, model->vertex_vbo);
	glBufferData(GL_ARRAY_BUFFER, vertices.size() * sizeof(t_entity_vertex), vertices.data(), GL_STATIC_DRAW);
	attribute(0, 3, sizeof(t_entity_vertex), offsetof(t_entity_vertex, pos), 0);
	attribute(1, 3, sizeof(t_entity_vertex), offsetof(t_entity_vertex, normal), 0);
	attribute(2, 2, sizeof(t_entity_vertex), offsetof(t_entity_vertex, uv), 0);
	attribute(3, 2, sizeof(t_entity_vertex), offsetof(t_entity_vertex, limb), 0);

	glBindBuffer(GL_ARRAY_BUFFER, model->instance_vbo);
	attribute(4, 4, sizeof(t_instance), offsetof(t_instance, place), 1);
	attribute(5, 4, sizeof(t_instance), offsetof(t_instance, anim), 1);
	attribute(6, 4, sizeof(t_instance), offsetof(t_instance, effect), 1);
	glBindVertexArray(0);
}

t_entity_renderer	*entity_renderer_create(Shader *shader, Shader *shadow_shader)
{
	t_entity_renderer *renderer = new t_entity_renderer();

	renderer->shader = shader;
	renderer->shadow_shader = shadow_shader;
	for (int i = 0; i < MODEL_COUNT; i++)
		create_model(&renderer->models[i], &g_models[i]);
	return renderer;
}

void	entity_renderer_free(t_entity_renderer *renderer)
{
	for (int i = 0; i < MODEL_COUNT; i++)
	{
		glDeleteVertexArrays(1, &renderer->models[i].vao);
		glDeleteBuffers(1, &renderer->models[i].vertex_vbo);
		glDeleteBuffers(1, &renderer->models[i].instance_vbo);
		glDeleteTextures(1, &renderer->models[i].texture);
	}
	delete renderer;
}

/* by the shortest way around the circle */
static float	mix_angle(float a, float b, float blend)
{
	return a + remainderf(b - a, 2 * (float)M_PI) * blend;
}

static t_instance	make_instance(int model, const t_pose *a, const t_pose *b, float blend)
{
	const glm::vec2	pos = glm::mix(a->pos, b->pos, blend);
	const glm::vec3	color = model == MODEL_WALKER ? glm::vec3(1, 0.1f, 0.1f) : glm::vec3(1);
	t_instance		instance;

	instance.place = glm::vec4(pos.x, 0, pos.y, mix_angle(a->yaw, b->yaw, blend));
	instance.anim.x = mix_angle(a->phase, b->phase, blend);
	instance.anim.y = glm::mix(a->swing, b->swing, blend);
	instance.anim.z = glm::mix(a->scale, b->scale, blend);
	instance.anim.w = glm::mix(a->tilt, b->tilt, blend);
	instance.effect = glm::vec4(color * glm::mix(a->flash, b->flash, blend), glm::mix(a->fade, b->fade, blend));
	return instance;
}

/*
Fill renderer->instances with the entities that use this model, and return how many.
Only the ones the frustum sees are sent to the GPU.
*/
static int	collect_instances(t_entity_renderer *renderer, const t_snapshot *snapshot, float blend,
				int model, const t_frustum *frustum)
{
	const float	radius = renderer->models[model].radius;
	int			count = 0;

	for (int i = 0; i < snapshot->count; i++)
	{
		if (snapshot->model[i] != model)
			continue;
		const t_instance instance = make_instance(model, &snapshot->prev[i], &snapshot->curr[i], blend);
		if (frustum_sees_sphere(frustum, glm::vec3(instance.place), radius * instance.anim.z))
			renderer->instances[count++] = instance;
	}
	return count;
}

static void	draw_instances(const t_entity_renderer *renderer, const t_entity_model *model, Shader *shader, int count)
{
	shader->SetTexture("entityTexture", model->texture, GL_TEXTURE0);
	glBindBuffer(GL_ARRAY_BUFFER, model->instance_vbo);
	glBufferData(GL_ARRAY_BUFFER, count * sizeof(t_instance), renderer->instances, GL_STREAM_DRAW);
	glBindVertexArray(model->vao);
	glDrawArraysInstanced(GL_TRIANGLES, 0, model->vertex_count, count);
	glBindVertexArray(0);
}

/*
The ECS ticks 20 times per second : draw between its last two ticks to look smooth.
*/
void	entity_renderer_draw(t_entity_renderer *renderer, t_ecs *ecs,
			const glm::mat4 &view, const glm::mat4 &proj, const t_frustum *frustum)
{
	float				blend;
	const t_snapshot	*snapshot = ecs_read_snapshot(ecs, &blend);

	renderer->total = snapshot->count;
	renderer->drawn = 0;
	renderer->shader->Use();
	renderer->shader->Setmat4("view", view);
	renderer->shader->Setmat4("proj", proj);
	for (int m = 0; m < MODEL_COUNT; m++)
	{
		const int count = collect_instances(renderer, snapshot, blend, m, frustum);

		if (count == 0)
			continue;
		renderer->shader->SetFloat("glow", m == MODEL_BLAST ? 1 : 0);
		draw_instances(renderer, &renderer->models[m], renderer->shader, count);
		renderer->drawn += count;
	}
}

void	entity_renderer_draw_shadows(t_entity_renderer *renderer, t_ecs *ecs,
			const glm::mat4 &sun_matrix, const t_frustum *frustum)
{
	float				blend;
	const t_snapshot	*snapshot = ecs_read_snapshot(ecs, &blend);

	renderer->shadow_shader->Use();
	renderer->shadow_shader->Setmat4("view", glm::mat4(1));
	renderer->shadow_shader->Setmat4("proj", sun_matrix);
	for (int m = 0; m < MODEL_COUNT; m++)
	{
		/* an explosion is light */
		const int count = m == MODEL_BLAST ? 0 : collect_instances(renderer, snapshot, blend, m, frustum);

		if (count > 0)
			draw_instances(renderer, &renderer->models[m], renderer->shadow_shader, count);
	}
}
