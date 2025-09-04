#include "input.h"

/* Button */

b32 CALL ButtonDown(const struct button_state Button)
{
	return Button.IsPressed;
}

b32 CALL ButtonIsRepeat(const struct button_state Button)
{
	return Button.IsPressed && Button.TransitionCount == 0;
}

b32 CALL ButtonWasPressed(const struct button_state Button)
{
	return (Button.IsPressed && Button.TransitionCount >= 1) ||
	       (!Button.IsPressed && Button.TransitionCount >= 2);
}

b32 CALL ButtonWasReleased(const struct button_state Button)
{
	return (Button.IsPressed && Button.TransitionCount >= 2) ||
	       (!Button.IsPressed && Button.TransitionCount >= 1);
}

u32 CALL ButtonPressCount(const struct button_state Button)
{
	return (Button.TransitionCount + ((Button.TransitionCount & 0x1) == Button.IsPressed)) / 2;
}

u32 CALL ButtonReleaseCount(const struct button_state Button)
{
	return (Button.TransitionCount + ((Button.TransitionCount & 0x1) != Button.IsPressed)) / 2;
}

/* Key */

b32 CALL KeyDown(const struct keyboard_state* Keyboard, enum_keyboard_key Key)
{
	return ButtonDown(Keyboard->Keys[Key]);
}

b32 CALL KeyIsRepeat(const struct keyboard_state* Keyboard, enum_keyboard_key Key)
{
	return ButtonIsRepeat(Keyboard->Keys[Key]);
}

b32 CALL KeyWasPressed(const struct keyboard_state* Keyboard, enum_keyboard_key Key)
{
	return ButtonWasPressed(Keyboard->Keys[Key]);
}

b32 CALL KeyWasReleased(const struct keyboard_state* Keyboard, enum_keyboard_key Key)
{
	return ButtonWasReleased(Keyboard->Keys[Key]);
}

u32 CALL KeyPressCount(const struct keyboard_state* Keyboard, enum_keyboard_key Key)
{
	return ButtonPressCount(Keyboard->Keys[Key]);
}

u32 CALL KeyReleaseCount(const struct keyboard_state* Keyboard, enum_keyboard_key Key)
{
	return ButtonReleaseCount(Keyboard->Keys[Key]);
}

/* Mosue */

b32 CALL MouseButtonDown(const struct mouse_state* Mouse, enum_mouse_button Button)
{
	return ButtonDown(Mouse->Buttons[Button]);
}

b32 CALL MouseButtonIsRepeat(const struct mouse_state* Mouse, enum_mouse_button Button)
{
	return ButtonIsRepeat(Mouse->Buttons[Button]);
}

b32 CALL MouseButtonWasPressed(const struct mouse_state* Mouse, enum_mouse_button Button)
{
	return ButtonWasPressed(Mouse->Buttons[Button]);
}

b32 CALL MouseButtonWasReleased(const struct mouse_state* Mouse, enum_mouse_button Button)
{
	return ButtonWasReleased(Mouse->Buttons[Button]);
}

u32 CALL MouseButtonPressCount(const struct mouse_state* Mouse, enum_mouse_button Button)
{
	return ButtonPressCount(Mouse->Buttons[Button]);
}

u32 CALL MouseButtonReleaseCount(const struct mouse_state* Mouse, enum_mouse_button Button)
{
	return ButtonReleaseCount(Mouse->Buttons[Button]);
}

/* Gamepad */

b32 CALL GamepadButtonDown(const struct gamepad_state* Gamepad, enum_gamepad_button Button)
{
	return ButtonDown(Gamepad->Buttons[Button]);
}

b32 CALL GamepadButtonIsRepeat(const struct gamepad_state* Gamepad, enum_gamepad_button Button)
{
	return ButtonIsRepeat(Gamepad->Buttons[Button]);
}

b32 CALL GamepadButtonWasPressed(const struct gamepad_state* Gamepad, enum_gamepad_button Button)
{
	return ButtonWasPressed(Gamepad->Buttons[Button]);
}

b32 CALL GamepadButtonWasReleased(const struct gamepad_state* Gamepad, enum_gamepad_button Button)
{
	return ButtonWasReleased(Gamepad->Buttons[Button]);
}

u32 CALL GamepadButtonPressCount(const struct gamepad_state* Gamepad, enum_gamepad_button Button)
{
	return ButtonPressCount(Gamepad->Buttons[Button]);
}

u32 CALL GamepadButtonReleaseCount(const struct gamepad_state* Gamepad, enum_gamepad_button Button)
{
	return ButtonReleaseCount(Gamepad->Buttons[Button]);
}

/* Input State */

void CALL InputStateNewFrame(struct input_state* Input)
{
	for(u32 i = 0; i < Key_MAX; ++i)
		Input->Keyboard.Keys[i].TransitionCount = 0;

	Input->Keyboard.CharCount = 0;

	for(u32 i = 0; i < MouseButton_MAX; ++i)
		Input->Mouse.Buttons[i].TransitionCount = 0;

	Input->Mouse.RelXPos = 0.0f;
	Input->Mouse.RelYPos = 0.0f;
	Input->Mouse.HorizontalScroll = 0.0f;
	Input->Mouse.VerticalScroll = 0.0f;
	Input->Mouse.Magnification = 0.0f;

	for(u32 i = 0; i < MAX_GAMEPADS; ++i)
	{
		if(Input->Gamepads[i].IsActive)
		{
			for(u32 b = 0; b < GamepadButton_MAX; ++b)
				Input->Gamepads[i].Buttons[b].TransitionCount = 0;
		}
	}
}
