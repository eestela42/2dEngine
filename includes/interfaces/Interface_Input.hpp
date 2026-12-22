#ifndef INTERFACE_INPUT_H
#define INTERFACE_INPUT_H

/*
What the player asks, whatever the real key is: the links are in InputHandler::MapKeys.
To add one: a number here (and KEY_LAST), a line in MapKeys.

	keyState[KEY_BOMB] & KEY_PRESS		only in the frame where the key goes down
	keyState[KEY_SHOOT] & KEY_HOLD		as long as it is down
*/
#define KEY_HOLD				(1 << 0)
#define KEY_PRESS				(1 << 1)

#define KEY_MOVE_FORWARD		1
#define KEY_MOVE_BACKWARD		2
#define KEY_MOVE_RIGHTWARD		3
#define KEY_MOVE_LEFTWARD		4
#define KEY_SPRINT				5
#define KEY_MOVE_DOWNWARD		6

#define KEY_ENTER				7
#define KEY_ESCAPE				8

#define KEY_ROTATE_X_POSITIVE	9
#define KEY_ROTATE_X_NEGATIVE	10
#define KEY_ROTATE_Y_POSITIVE	11
#define KEY_ROTATE_Y_NEGATIVE	12
#define KEY_ROTATE_Z_POSITIVE	13
#define KEY_ROTATE_Z_NEGATIVE	14

#define KEY_SPACE				15

#define KEY_DELETE_ONE_BLOCK	16
#define KEY_DELETE_MORE_BLOCK	17


#define KEY_DISPLAY_INFO        18

#define KEY_SWITCH_CURSOR_MODE	19

#define KEY_BOMB				20



#define KEY_SHOOT				21
#define KEY_RELOAD				22

#define KEY_LAST				22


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