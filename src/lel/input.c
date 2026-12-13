#include "input.h"

/* Button */

b32 CALL button_down(const ButtonState button)
{
	return button.isDown;
}

b32 CALL button_repeat(const ButtonState button)
{
	return button.isDown && button.transitionCount == 0;
}

b32 CALL button_pressed(const ButtonState button)
{
	return (button.isDown && button.transitionCount >= 1) ||
	       (!button.isDown && button.transitionCount >= 2);
}

b32 CALL button_released(const ButtonState button)
{
	return (button.isDown && button.transitionCount >= 2) ||
	       (!button.isDown && button.transitionCount >= 1);
}

u32 CALL button_press_count(const ButtonState button)
{
	return (button.transitionCount + ((button.transitionCount & 0x1) == button.isDown)) / 2;
}

u32 CALL button_release_count(const ButtonState button)
{
	return (button.transitionCount + ((button.transitionCount & 0x1) != button.isDown)) / 2;
}

/* Key */

b32 CALL key_down(const KeyboardState* keyboard, KeyboardKey key)
{
	return button_down(keyboard->keys[key]);
}

b32 CALL key_repeat(const KeyboardState* keyboard, KeyboardKey key)
{
	return button_repeat(keyboard->keys[key]);
}

b32 CALL key_pressed(const KeyboardState* keyboard, KeyboardKey key)
{
	return button_pressed(keyboard->keys[key]);
}

b32 CALL key_released(const KeyboardState* keyboard, KeyboardKey key)
{
	return button_released(keyboard->keys[key]);
}

u32 CALL key_press_count(const KeyboardState* keyboard, KeyboardKey key)
{
	return button_press_count(keyboard->keys[key]);
}

u32 CALL key_release_count(const KeyboardState* keyboard, KeyboardKey key)
{
	return button_release_count(keyboard->keys[key]);
}

/* Mouse */

b32 CALL mouse_down(const MouseState* mouse, MouseButton button)
{
	return button_down(mouse->buttons[button]);
}

b32 CALL mouse_repeat(const MouseState* mouse, MouseButton button)
{
	return button_repeat(mouse->buttons[button]);
}

b32 CALL mouse_pressed(const MouseState* mouse, MouseButton button)
{
	return button_pressed(mouse->buttons[button]);
}

b32 CALL mouse_released(const MouseState* mouse, MouseButton button)
{
	return button_released(mouse->buttons[button]);
}

u32 CALL mouse_press_count(const MouseState* mouse, MouseButton button)
{
	return button_press_count(mouse->buttons[button]);
}

u32 CALL mouse_release_count(const MouseState* mouse, MouseButton button)
{
	return button_release_count(mouse->buttons[button]);
}

/* Gamepad */

b32 CALL gamepad_down(const GamepadState* gamepad, GamepadButton button)
{
	return button_down(gamepad->buttons[button]);
}

b32 CALL gamepad_repeat(const GamepadState* gamepad, GamepadButton button)
{
	return button_repeat(gamepad->buttons[button]);
}

b32 CALL gamepad_pressed(const GamepadState* gamepad, GamepadButton button)
{
	return button_pressed(gamepad->buttons[button]);
}

b32 CALL gamepad_released(const GamepadState* gamepad, GamepadButton button)
{
	return button_released(gamepad->buttons[button]);
}

u32 CALL gamepad_press_count(const GamepadState* gamepad, GamepadButton button)
{
	return button_press_count(gamepad->buttons[button]);
}

u32 CALL gamepad_release_count(const GamepadState* gamepad, GamepadButton button)
{
	return button_release_count(gamepad->buttons[button]);
}

/* Input State */

void CALL input_new_frame(InputState* input)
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
