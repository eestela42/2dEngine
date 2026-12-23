#include <classes/VAO/VertexArrayObjectHandler.hpp>

VertexArrayObjectHandler::VertexArrayObjectHandler() {}

VertexArrayObjectHandler::~VertexArrayObjectHandler() {
	for (auto const& x : vaoMap)
	{
		delete x.second;
	}
}

glm::vec2 VertexArrayObjectHandler::SeenDepths(const t_frustum &frustum,
	glm::vec3 position, glm::vec3 direction) const {
	glm::vec2 seen(FLT_MAX, 0);

	for (auto const& x : vaoMap)
	{
		if (!frustum_sees_box(&frustum, &x.second->bounds))
			continue;
		const glm::vec2 depths = box_depths(&x.second->bounds, position, direction);
		seen.x = std::min(seen.x, depths.x);
		seen.y = std::max(seen.y, depths.y);
	}
	return glm::vec2(glm::clamp(seen.x, 0.0f, seen.y), seen.y);
}

int VertexArrayObjectHandler::DrawAllElements(const t_frustum &frustum) {
	int drawn = 0;

	for (auto const& x : vaoMap)
	{
		if (!frustum_sees_box(&frustum, &x.second->bounds))
			continue;
		glBindVertexArray(x.second->GetVAO());
		glDrawElements(GL_TRIANGLES, x.second->GetIndicesSize(), GL_UNSIGNED_INT, nullptr);
		drawn++;
	}
	glBindVertexArray(0);
	return drawn;
}

int VertexArrayObjectHandler::DrawAllArray(const t_frustum &frustum) {
	int drawn = 0;

	for (auto const& x : vaoMap)
	{
		if (!frustum_sees_box(&frustum, &x.second->bounds))
			continue;
		glBindVertexArray(x.second->GetVAO());
		glDrawArrays(GL_POINTS, 0, x.second->GetIndicesSize());
		drawn++;
	}
	glBindVertexArray(0);
	return drawn;
}

u_int VertexArrayObjectHandler::AddVAO(VertexArrayObject *vao) {
	indexCount++;
    vaoMap[indexCount] = vao;
    return indexCount;
}

void VertexArrayObjectHandler::RemoveVAO(u_int VAO) {
	delete vaoMap[VAO];

	vaoMap.erase(VAO);
}

