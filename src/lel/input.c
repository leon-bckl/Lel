#include "input.h"

/* Button */

b32 CALL ButtonDown(const ButtonState button)
{
	return button.isPressed;
}

b32 CALL ButtonIsRepeat(const ButtonState button)
{
	return button.isPressed && button.transitionCount == 0;
}

b32 CALL ButtonWasPressed(const ButtonState button)
{
	return (button.isPressed && button.transitionCount >= 1) ||
	       (!button.isPressed && button.transitionCount >= 2);
}

b32 CALL ButtonWasReleased(const ButtonState button)
{
	return (button.isPressed && button.transitionCount >= 2) ||
	       (!button.isPressed && button.transitionCount >= 1);
}

u32 CALL ButtonPressCount(const ButtonState button)
{
	return (button.transitionCount + ((button.transitionCount & 0x1) == button.isPressed)) / 2;
}

u32 CALL ButtonReleaseCount(const ButtonState button)
{
	return (button.transitionCount + ((button.transitionCount & 0x1) != button.isPressed)) / 2;
}

/* Key */

b32 CALL KeyDown(const KeyboardState* keyboard, KeyboardKey key)
{
	return ButtonDown(keyboard->keys[key]);
}

b32 CALL KeyIsRepeat(const KeyboardState* keyboard, KeyboardKey key)
{
	return ButtonIsRepeat(keyboard->keys[key]);
}

b32 CALL KeyWasPressed(const KeyboardState* keyboard, KeyboardKey key)
{
	return ButtonWasPressed(keyboard->keys[key]);
}

b32 CALL KeyWasReleased(const KeyboardState* keyboard, KeyboardKey key)
{
	return ButtonWasReleased(keyboard->keys[key]);
}

u32 CALL KeyPressCount(const KeyboardState* keyboard, KeyboardKey key)
{
	return ButtonPressCount(keyboard->keys[key]);
}

u32 CALL KeyReleaseCount(const KeyboardState* keyboard, KeyboardKey key)
{
	return ButtonReleaseCount(keyboard->keys[key]);
}

/* Mouse */

b32 CALL MouseButtonDown(const MouseState* mouse, MouseButton button)
{
	return ButtonDown(mouse->buttons[button]);
}

b32 CALL MouseButtonIsRepeat(const MouseState* mouse, MouseButton button)
{
	return ButtonIsRepeat(mouse->buttons[button]);
}

b32 CALL MouseButtonWasPressed(const MouseState* mouse, MouseButton button)
{
	return ButtonWasPressed(mouse->buttons[button]);
}

b32 CALL MouseButtonWasReleased(const MouseState* mouse, MouseButton button)
{
	return ButtonWasReleased(mouse->buttons[button]);
}

u32 CALL MouseButtonPressCount(const MouseState* mouse, MouseButton button)
{
	return ButtonPressCount(mouse->buttons[button]);
}

u32 CALL MouseButtonReleaseCount(const MouseState* mouse, MouseButton button)
{
	return ButtonReleaseCount(mouse->buttons[button]);
}

/* Gamepad */

b32 CALL GamepadButtonDown(const GamepadState* gamepad, GamepadButton button)
{
	return ButtonDown(gamepad->buttons[button]);
}

b32 CALL GamepadButtonIsRepeat(const GamepadState* gamepad, GamepadButton button)
{
	return ButtonIsRepeat(gamepad->buttons[button]);
}

b32 CALL GamepadButtonWasPressed(const GamepadState* gamepad, GamepadButton button)
{
	return ButtonWasPressed(gamepad->buttons[button]);
}

b32 CALL GamepadButtonWasReleased(const GamepadState* gamepad, GamepadButton button)
{
	return ButtonWasReleased(gamepad->buttons[button]);
}

u32 CALL GamepadButtonPressCount(const GamepadState* gamepad, GamepadButton button)
{
	return ButtonPressCount(gamepad->buttons[button]);
}

u32 CALL GamepadButtonReleaseCount(const GamepadState* gamepad, GamepadButton button)
{
	return ButtonReleaseCount(gamepad->buttons[button]);
}

/* Input State */

void CALL InputStateNewFrame(InputState* input)
{
	for(u32 i = 0; i < Key_MAX; ++i)
		input->keyboard.keys[i].transitionCount = 0;

	input->keyboard.charCount = 0;

	for(u32 i = 0; i < MouseButton_MAX; ++i)
		input->mouse.buttons[i].transitionCount = 0;

	input->mouse.relXPos = 0.0f;
	input->mouse.relYPos = 0.0f;
	input->mouse.horizontalScroll = 0.0f;
	input->mouse.verticalScroll = 0.0f;
	input->mouse.magnification = 0.0f;

	for(u32 i = 0; i < MAX_GAMEPADS; ++i)
	{
		if(input->gamepads[i].isActive)
		{
			for(u32 b = 0; b < GamepadButton_MAX; ++b)
				input->gamepads[i].buttons[b].transitionCount = 0;
		}
	}
}
