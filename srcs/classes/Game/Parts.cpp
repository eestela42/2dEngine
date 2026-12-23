#include <classes/Game/Parts.hpp>

#include <algorithm>
#include <cmath>

#define ROUND_IS_THINNER	0.12f	// how much a round part looks thinner than its box, on average
#define TEXEL_PER_PIXEL	8		// pixels of the atlas for a pixel of the model

/*
A side of a part is a grid: its lines are where the round edges start (-1 and 1 are the edges).
More lines when it is very round.
*/
static std::vector<float>	grid_lines(float edge)
{
	if (edge <= 0)
		return {-1, 1};
	const float	flat = 1 - edge;
	const float	middle = (1 + flat) / 2;
	if (edge > 0.9f)
		return {-1, -middle, -middle / 2, middle / 2, middle, 1};
	if (edge > 0.6f)
		return {-1, -middle, middle, 1};
	return {-1, -flat, flat, 1};
}

/* A point of the box, brought to the round shape inside of it */
static void	round_point(const t_part *part, float radius, glm::vec3 half, t_entity_vertex *vertex)
{
	const glm::vec3 core = glm::max(half - radius, glm::vec3(0));

	if (radius > 0)
	{
		const glm::vec3 inside = glm::clamp(vertex->pos, -core, core);
		vertex->normal = glm::normalize(vertex->pos - inside);
		vertex->pos = inside + vertex->normal * radius;
	}
	/* larger or thinner at the bottom */
	const float width = glm::mix(part->bottom, 1.0f, (vertex->pos.y / half.y + 1) / 2);
	vertex->pos.x *= width;
	vertex->pos.z *= width;
}

/* normal = right x up. at: the corner of this side in the unfolded box, in pixels */
static void	add_side(std::vector<t_entity_vertex> &out, const t_part *part, float pixel,
				glm::vec3 normal, glm::vec3 right, glm::vec3 up, glm::vec2 at)
{
	const glm::vec3	half = glm::vec3(part->w, part->h, part->d) * 0.5f;
	const glm::vec3	center = glm::vec3(part->x, part->y, part->z) + half;
	const float		radius = part->round * std::min(half.x, std::min(half.y, half.z)) * 0.999f;
	const float		width = glm::dot(glm::abs(right), half), height = glm::dot(glm::abs(up), half);
	const std::vector<float>	columns = grid_lines(radius / width), rows = grid_lines(radius / height);
	const int		corners[6][2] = {{0, 0}, {1, 0}, {1, 1}, {0, 0}, {1, 1}, {0, 1}};
	const glm::vec2	material(part->material % ATLAS_SIDE, part->material / ATLAS_SIDE);

	for (size_t row = 0; row + 1 < rows.size(); row++)
		for (size_t column = 0; column + 1 < columns.size(); column++)
			for (const int *corner : corners)
			{
				const float		a = columns[column + corner[0]], b = rows[row + corner[1]];
				t_entity_vertex	vertex;

				vertex.pos = (normal + right * a + up * b) * half;
				vertex.normal = normal;
				round_point(part, radius, half, &vertex);
				vertex.pos = (vertex.pos + center) * pixel;
				vertex.limb = glm::vec3(part->swing, part->joint * pixel, part->bone);
				/* it stays inside of its material: the edge is stretched on a part too big for it */
				const glm::vec2 texel = (at + glm::vec2((a + 1) * width, (b + 1) * height)) * (float)TEXEL_PER_PIXEL;
				const glm::vec2 margin(4);
				const float		room = ATLAS_MATERIAL - 2 * margin.x;
				vertex.uv = (material * (float)ATLAS_MATERIAL + margin + glm::min(texel, glm::vec2(room))) / (float)ATLAS_SIZE;
				out.push_back(vertex);
			}
}

/* The six sides of a part */
static void	add_part(std::vector<t_entity_vertex> &out, const t_part *part, float pixel)
{
	const glm::vec3	x(1, 0, 0), y(0, 1, 0), z(0, 0, 1);

	/* the sides turn around the box, so a cloth goes on from one to the next */
	add_side(out, part, pixel, z, x, y, {part->d, 0});						// front
	add_side(out, part, pixel, x, -z, y, {part->d + part->w, 0});			// left
	add_side(out, part, pixel, -x, z, y, {0, 0});							// right
	add_side(out, part, pixel, -z, -x, y, {part->d, part->h});				// back
	add_side(out, part, pixel, y, x, -z, {0, part->h});						// top
	add_side(out, part, pixel, -y, x, z, {part->w, part->h});				// bottom
}

std::vector<t_entity_vertex>	parts_mesh(const std::vector<t_part> &parts, float pixel)
{
	std::vector<t_entity_vertex>	out;

	for (const t_part &part : parts)
		add_part(out, &part, pixel);
	return out;
}

std::vector<t_entity_vertex>	parts_mesh_simple(const std::vector<t_part> &parts, float pixel)
{
	std::vector<t_entity_vertex>	out;

	for (const t_part &part : parts)
	{
		const size_t	start = out.size();
		const float		width = 1 - ROUND_IS_THINNER * part.round;
		const glm::vec3	center = (glm::vec3(part.x, part.y, part.z) + glm::vec3(part.w, part.h, part.d) * 0.5f) * pixel;
		t_part			box = part;

		box.round = 0;
		add_part(out, &box, pixel);
		for (size_t i = start; i < out.size(); i++)
		{
			const glm::vec3 side = out[i].pos - center;

			out[i].pos = center + side * glm::vec3(width, 1, width);
			out[i].normal = glm::normalize(out[i].normal + glm::sign(side) * 0.6f * part.round);
		}
	}
	return out;
}
