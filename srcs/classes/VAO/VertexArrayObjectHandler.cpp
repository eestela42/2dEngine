#include <classes/VAO/VertexArrayObjectHandler.hpp>

VertexArrayObjectHandler::VertexArrayObjectHandler() {}

VertexArrayObjectHandler::~VertexArrayObjectHandler() {
	for (auto const& x : vaoMap)
	{
		delete x.second;
	}
}



void VertexArrayObjectHandler::Draw(u_int type) {
	switch (type) {
		case 0:
			DrawElements();
			break;
		case 1:
			DrawArray();
			break;
	}
}

void VertexArrayObjectHandler::DrawElements() {	
	if (activeVAO) {	
		glDrawElements(GL_TRIANGLES, vaoMap[activeVAO]->GetIndicesSize(), GL_UNSIGNED_INT, nullptr);	
	}
}

void VertexArrayObjectHandler::DrawArray() {	
	if (activeVAO) {	
		glDrawArrays(GL_POINTS, 0, vaoMap[activeVAO - 1]->GetIndicesSize());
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

int VertexArrayObjectHandler::DrawAll(u_int type, const t_frustum &frustum) {
	switch (type) {
		case 0:
			return DrawAllElements(frustum);
		case 1:
			return DrawAllArray(frustum);
	}
	return 0;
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
	Unbind();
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
	Unbind();
	return drawn;
}

u_int VertexArrayObjectHandler::AddVAO(VertexArrayObject *vao) {
	indexCount++;
    vaoMap[indexCount] = vao;
	activeVAO = indexCount;
    return indexCount;
}

void VertexArrayObjectHandler::RemoveVAO(u_int VAO) {
	delete vaoMap[VAO];

	vaoMap.erase(VAO);
	if (VAO == activeVAO) {
		activeVAO = 0;
	}
}

void VertexArrayObjectHandler::Bind(u_int VAO) {
	if (VAO && activeVAO != VAO) {
		if (activeVAO) {
			vaoMap[activeVAO]->Unbind();
		}
		vaoMap[VAO]->Bind();
		activeVAO = VAO;
	}
}

void VertexArrayObjectHandler::Unbind() {
	if (activeVAO) {
		vaoMap[activeVAO]->Unbind();
	}
	glBindVertexArray(0);
}

VertexArrayObject *VertexArrayObjectHandler::GetVAO(u_int VAO) {
	return (vaoMap[VAO]);
}
