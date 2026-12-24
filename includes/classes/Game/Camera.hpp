#ifndef CAMERA_HPP
#define CAMERA_HPP

#include <glm/glm.hpp>
#include <glm/gtc/matrix_transform.hpp>

#include <interfaces/Interface_Input.hpp>

class Window; /* only a pointer here: the headless build has no Window */

/* Where it is when it follows the player (camera.xxx in params.conf) */
typedef struct s_camera_settings
{
	float	distance = 11.0f;	// from the player, blocks
	float	pitch = 42.0f;		// how much it looks down: 0 the horizon, 89 straight down
	float	yaw = 0.0f;			// turned around the player, degrees
	float	fov = 45.0f;		// field of view from top to bottom, degrees
}	t_camera_settings;

/*
Two modes, changed with the cursor (Left Alt):
- it follows the player, turned around a point above it
- free: it flies, and the mouse turns it
*/
class Camera : public I_Input
{
public:
	Camera(Window *window, const t_camera_settings &settings);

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
	float yaw;			// -90: looks at -z
	float pitch;		// under 0: looks down
	float fov;
	const float sensitivity = 0.05f;
	const glm::vec3 cameraUp = glm::vec3(0.0f, 1.0f, 0.0f);
	glm::vec3 direction;
	float focusDistance;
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
