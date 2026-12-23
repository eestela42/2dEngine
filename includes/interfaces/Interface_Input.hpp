#ifndef INTERFACE_INPUT_H
#define INTERFACE_INPUT_H

/*
What the player asks, whatever the real key is: the links are in InputHandler::MapKeys.
To add one: a name here, before KEY_COUNT, and a line in MapKeys.

	keyState[KEY_BOMB] & KEY_PRESS		only in the frame where the key goes down
	keyState[KEY_SHOOT] & KEY_HOLD		as long as it is down
*/
#define KEY_HOLD				(1 << 0)
#define KEY_PRESS				(1 << 1)

enum e_key
{
	KEY_NONE,					// a real key that does nothing
	KEY_MOVE_FORWARD,
	KEY_MOVE_BACKWARD,
	KEY_MOVE_RIGHTWARD,
	KEY_MOVE_LEFTWARD,
	KEY_MOVE_DOWNWARD,
	KEY_SPACE,					// up, or zoom
	KEY_SPRINT,
	KEY_AUTO_MOVE,
	KEY_SHOOT,
	KEY_RELOAD,
	KEY_BOMB,
	KEY_EXPLOSION,				// removes the blocks in a cross around the player
	KEY_SWITCH_CURSOR_MODE,
	KEY_ESCAPE,
	KEY_COUNT
};

/* The input of one frame, given to everyone added with InputHandler::AddCallback */
struct InputFrame {
	const unsigned char *keyState;
	double mouseMoveX;
	double mouseMoveY;
	double scrollX;
	double scrollY;
	float dt;			// seconds since the last frame
};

class I_Input {
public:
    virtual void SendInput(const InputFrame &input) = 0;
};

#endif