#include <classes/Game/InputHandler.hpp>

#include <algorithm>
#include "../../../imgui/imgui.h"

InputHandler::InputHandler(GLFWwindow *window) : window(window) {
    MapKeys();
    glfwGetCursorPos(window, &posX, &posY);
	lastTime = glfwGetTime();
	glfwSetWindowUserPointer(window, this);
	glfwSetScrollCallback(window, ScrollCallback);
}

void InputHandler::AddCallback(I_Input *newCallback) {
    callbackVector.push_back(newCallback);
}

void InputHandler::SetKey(u_int key, bool isDown, bool &wasDown)
{
	if (isDown)
	{
		keyState[key] |= KEY_HOLD;
		if (!wasDown)
			keyState[key] |= KEY_PRESS;
	}
	wasDown = isDown;
}

void InputHandler::HandleInput()
{
	double newPosX, newPosY, mouseMoveX, mouseMoveY;
    glfwGetCursorPos(window, &newPosX, &newPosY);
	mouseMoveX = newPosX - posX;
	mouseMoveY = newPosY - posY;
	posX = newPosX;
	posY = newPosY;

	for (u_int key = 0; key <= KEY_LAST; key++)
		keyState[key] = 0;

	for (int i = 0; i <= GLFW_KEY_LAST; i++) {
		const u_int key = keyMap[i];
		if (!key)
			continue;

		SetKey(key, glfwGetKey(window, i) == GLFW_PRESS, keyWasDown[i]);
	}

	/* on the menu, the mouse is for the menu */
	const bool onMenu = ImGui::GetIO().WantCaptureMouse;
	SetKey(KEY_SHOOT, !onMenu && glfwGetMouseButton(window, GLFW_MOUSE_BUTTON_LEFT) == GLFW_PRESS, mouseWasDown);
	if (onMenu)
		scrollX = scrollY = 0.0;

	/* not more than 0.1 s at once, after a freeze */
	const double now = glfwGetTime();
	const float dt = static_cast<float>(std::min(0.1, now - lastTime));
	lastTime = now;

	const InputFrame inputFrame{keyState, mouseMoveX, mouseMoveY, scrollX, scrollY, dt};
	scrollX = 0.0;
	scrollY = 0.0;
	for (I_Input *callback : callbackVector)
		callback->SendInput(inputFrame);
}

void InputHandler::ScrollCallback(GLFWwindow *window, double xOffset, double yOffset)
{
	InputHandler *handler = static_cast<InputHandler*>(glfwGetWindowUserPointer(window));
	if (handler)
	{
		handler->scrollX += xOffset;
		handler->scrollY += yOffset;
	}
}

void InputHandler::MapKeys() {
    keyMap[GLFW_KEY_W] = KEY_MOVE_FORWARD;
    keyMap[GLFW_KEY_S] = KEY_MOVE_BACKWARD;
    keyMap[GLFW_KEY_D] = KEY_MOVE_RIGHTWARD;
    keyMap[GLFW_KEY_A] = KEY_MOVE_LEFTWARD;
    keyMap[GLFW_KEY_LEFT_SHIFT] = KEY_SPRINT;
    keyMap[GLFW_KEY_LEFT_CONTROL] = KEY_MOVE_DOWNWARD;

	

    keyMap[GLFW_KEY_ENTER] = KEY_ENTER;
    keyMap[GLFW_KEY_ESCAPE] = KEY_ESCAPE;
	keyMap[GLFW_KEY_SPACE] = KEY_SPACE;

    keyMap[GLFW_KEY_KP_8] = KEY_ROTATE_X_NEGATIVE;
    keyMap[GLFW_KEY_KP_5] = KEY_ROTATE_X_POSITIVE;
    keyMap[GLFW_KEY_KP_4] = KEY_ROTATE_Y_NEGATIVE;
    keyMap[GLFW_KEY_KP_6] = KEY_ROTATE_Y_POSITIVE;
    keyMap[GLFW_KEY_KP_7] = KEY_ROTATE_Z_NEGATIVE;
    keyMap[GLFW_KEY_KP_9] = KEY_ROTATE_Z_POSITIVE;
	keyMap[GLFW_KEY_Q] = KEY_DELETE_ONE_BLOCK;
	keyMap[GLFW_KEY_E] = KEY_DELETE_MORE_BLOCK;
	keyMap[GLFW_KEY_B] = KEY_BOMB;
	keyMap[GLFW_KEY_R] = KEY_RELOAD;
	keyMap[GLFW_KEY_P] = KEY_DISPLAY_INFO;
	keyMap[GLFW_KEY_LEFT_ALT] = KEY_SWITCH_CURSOR_MODE;


}

InputHandler::~InputHandler() {}