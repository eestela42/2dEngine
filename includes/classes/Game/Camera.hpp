#ifndef CAMERA_HPP
#define CAMERA_HPP

#include <glm/glm.hpp>
#include <glm/gtc/matrix_transform.hpp>

#include <interfaces/Interface_Input.hpp>

struct Params;
class Window; /* only a pointer here: the headless build has no Window */

/*
Two modes, changed with the cursor (Left Alt):
- it follows the player, turned around a point above it
- free: it flies, and the mouse turns it
*/
class Camera : public I_Input
{
public:
	Camera(Window *window);

	/* angle, distance and field of view from the parameters */
	void ApplyParams(const Params &params);
	float GetFov() const;		// degrees, vertical

	void SendInput(const InputFrame &input) override;
	void SetFollowPosition(const glm::vec3 &playerPosition);
	glm::vec3 GetPosition(const glm::vec3 &playerPosition) const;
	const glm::vec3 &GetDirection() const;
	glm::mat4 GetViewMatrix(const glm::vec3 &playerPosition) const;
	void DrawUI();

private:
	void UpdateDirection();
	void FocusOn(const glm::vec3 &target);
	void Zoom(float distance);

	Window *window;
	float yaw = -90.0f;
	float pitch = -42.0f;
	float fov = 45.0f;
	const float sensitivity = 0.05f;
	const glm::vec3 cameraUp = glm::vec3(0.0f, 1.0f, 0.0f);
	glm::vec3 direction;
	float focusDistance = 11.0f;
	const float focusHeight = 1.0f;
	glm::vec3 followPosition = glm::vec3(0.0f);
	glm::vec3 freePosition = glm::vec3(0.0f);
	const float speed = 0.15f;
	bool freeCamera = false;
	bool autoMove = false;
	bool firstMouse = true;
	float lastX = 0.0f;
	float lastY = 0.0f;
};

#endif
