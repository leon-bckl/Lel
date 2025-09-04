#ifndef LEL_INPUT_INCLUDED
#define LEL_INPUT_INCLUDED

#include "global.h"

BEGIN_API

struct button_state{
	b8 IsPressed;
	u8 TransitionCount; /* Sum of presses and releases since the last update */
};

#define ButtonDown(button) \
	((button).IsPressed)

#define ButtonIsRepeat(button) \
	((button).IsPressed && (button).TransitionCount == 0)

/* Checks whether the button was pressed at any time since the last update */
#define ButtonWasPressed(button) \
	(((button).IsPressed && (button).TransitionCount >= 1) || \
	 (!(button).IsPressed && (button).TransitionCount >= 2))

/* Checks whether the button was released at any time since the last update */
#define ButtonWasReleased(button) \
	(((button).IsPressed && (button).TransitionCount >= 2) || \
	 (!(button).IsPressed && (button).TransitionCount >= 1))

#define ButtonPressCount(button) \
	(((button).TransitionCount + (((button).TransitionCount & 0x1) == (button).IsPressed)) / 2)

#define ButtonReleaseCount(button) \
	(((button).TransitionCount + (((button).TransitionCount & 0x1) != (button).IsPressed)) / 2)

/* Keyboard */

/*
 * Keyboard Keys according to their physical location on the standard us layout.
 * For non-us keyboards Key_name will return the actual name of the key.
 * For instance Key_Y would be 'Z' on a german keyboard.
 * This allows for a single binding being used across different layouts without requiring the user
 * to rebind it (e.g. wasd will work even for an azerty layout).
 */
#define KEYS \
	KEY(Unknown) \
	KEY(Escape) \
	KEY(Backspace) \
	KEY(Tab) \
	KEY(Grave) \
	KEY(Minus) \
	KEY(Plus) \
	KEY(LeftBracket) \
	KEY(RightBracket) \
	KEY(Backslash) \
	KEY(Semicolon) \
	KEY(Apostrophe) \
	KEY(Period) \
	KEY(Comma) \
	KEY(Slash) \
	KEY(NonUsBackslash) \
	KEY(Enter) \
	KEY(Space) \
	KEY(A) \
	KEY(B) \
	KEY(C) \
	KEY(D) \
	KEY(E) \
	KEY(F) \
	KEY(G) \
	KEY(H) \
	KEY(I) \
	KEY(J) \
	KEY(K) \
	KEY(L) \
	KEY(M) \
	KEY(N) \
	KEY(O) \
	KEY(P) \
	KEY(Q) \
	KEY(R) \
	KEY(S) \
	KEY(T) \
	KEY(U) \
	KEY(V) \
	KEY(W) \
	KEY(X) \
	KEY(Y) \
	KEY(Z) \
	KEY(1) \
	KEY(2) \
	KEY(3) \
	KEY(4) \
	KEY(5) \
	KEY(6) \
	KEY(7) \
	KEY(8) \
	KEY(9) \
	KEY(0) \
	KEY(Left) \
	KEY(Right) \
	KEY(Up) \
	KEY(Down) \
	KEY(CapsLock) \
	KEY(LeftShift) \
	KEY(RightShift) \
	KEY(LeftControl) \
	KEY(RightControl) \
	KEY(LeftCommand) \
	KEY(RightCommand) \
	KEY(LeftAlt) \
	KEY(RightAlt) \
	KEY(Menu) \
	KEY(F1) \
	KEY(F2) \
	KEY(F3) \
	KEY(F4) \
	KEY(F5) \
	KEY(F6) \
	KEY(F7) \
	KEY(F8) \
	KEY(F9) \
	KEY(F10) \
	KEY(F11) \
	KEY(F12) \
	KEY(F13) \
	KEY(F14) \
	KEY(F15) \
	KEY(F16) \
	KEY(F17) \
	KEY(F18) \
	KEY(F19) \
	KEY(F20) \
	KEY(F21) \
	KEY(F22) \
	KEY(F23) \
	KEY(F24) \
	KEY(PrintScreen) \
	KEY(ScrollLock) \
	KEY(Pause) \
	KEY(Insert) \
	KEY(Delete) \
	KEY(Home) \
	KEY(End) \
	KEY(PageUp) \
	KEY(PageDown) \
	KEY(NumLock) \
	KEY(NumEquals) \
	KEY(NumDivide) \
	KEY(NumMultiply) \
	KEY(NumSubtract) \
	KEY(NumAdd) \
	KEY(NumEnter) \
	KEY(NumDecimal) \
	KEY(Num0) \
	KEY(Num1) \
	KEY(Num2) \
	KEY(Num3) \
	KEY(Num4) \
	KEY(Num5) \
	KEY(Num6) \
	KEY(Num7) \
	KEY(Num8) \
	KEY(Num9)

ENUM(keyboard_key, u32){
#define KEY(x) Key_ ## x,
	KEYS
#undef KEY
	Key_MAX
};

enum{
	KeyModifier_Shift   = BIT(1),
	KeyModifier_Control = BIT(2),
	KeyModifier_Alt     = BIT(3),
	KeyModifier_Command = BIT(4)
};

struct input_char{
	u32 Codepoint;
	u32 Modifiers;
};

#define MAX_INPUT_CHARS 32

struct keyboard_state{
	struct button_state Keys[Key_MAX];
	u32                 CharCount;
	struct input_char   Chars[MAX_INPUT_CHARS];
};

INLINE b32 KeyDown(const struct keyboard_state* Keyboard, enum_keyboard_key Key)
{
	return ButtonDown(Keyboard->Keys[Key]);
}

INLINE b32 KeyIsRepeat(const struct keyboard_state* Keyboard, enum_keyboard_key Key)
{
	return ButtonIsRepeat(Keyboard->Keys[Key]);
}

INLINE b32 KeyWasPressed(const struct keyboard_state* Keyboard, enum_keyboard_key Key)
{
	return ButtonWasPressed(Keyboard->Keys[Key]);
}

INLINE b32 KeyWasReleased(const struct keyboard_state* Keyboard, enum_keyboard_key Key)
{
	return ButtonWasReleased(Keyboard->Keys[Key]);
}

INLINE u32 KeyPressCount(const struct keyboard_state* Keyboard, enum_keyboard_key Key)
{
	return ButtonPressCount(Keyboard->Keys[Key]);
}

INLINE u32 KeyReleaseCount(const struct keyboard_state* Keyboard, enum_keyboard_key Key)
{
	return ButtonReleaseCount(Keyboard->Keys[Key]);
}

/* Mouse */

#define MOUSE_BUTTONS \
	MOUSE_BUTTON(Unknown) \
	MOUSE_BUTTON(Left) \
	MOUSE_BUTTON(Right) \
	MOUSE_BUTTON(Middle) \
	MOUSE_BUTTON(Extra1) \
	MOUSE_BUTTON(Extra2)

ENUM(mouse_button, u32){
#define MOUSE_BUTTON(x) MouseButton_ ## x,
	MOUSE_BUTTONS
#undef MOUSE_BUTTON
	MouseButton_MAX
};

struct mouse_state{
	b32                 IsInside; /* XPos and YPos should only be considered if this is true */
	i32                 XPos; /* Mouse x and y positions are only valid if the cursor is not currently being captured */
	i32                 YPos;
	f32                 RelYPos;
	f32                 RelXPos;
	f32                 HorizontalScroll;
	f32                 VerticalScroll;
	f32                 Magnification; /* For trackpads that support the two-finger zoom gesture */
	struct button_state Buttons[MouseButton_MAX];
};

INLINE b32 MouseButtonDown(const struct mouse_state* Mouse, enum_mouse_button Button)
{
	return ButtonDown(Mouse->Buttons[Button]);
}

INLINE b32 MouseButtonIsRepeat(const struct mouse_state* Mouse, enum_mouse_button Button)
{
	return ButtonIsRepeat(Mouse->Buttons[Button]);
}

INLINE b32 MouseButtonWasPressed(const struct mouse_state* Mouse, enum_mouse_button Button)
{
	return ButtonWasPressed(Mouse->Buttons[Button]);
}

INLINE b32 MouseButtonWasReleased(const struct mouse_state* Mouse, enum_mouse_button Button)
{
	return ButtonWasReleased(Mouse->Buttons[Button]);
}

INLINE u32 MouseButtonPressCount(const struct mouse_state* Mouse, enum_mouse_button Button)
{
	return ButtonPressCount(Mouse->Buttons[Button]);
}

INLINE u32 MouseButtonReleaseCount(const struct mouse_state* Mouse, enum_mouse_button Button)
{
	return ButtonReleaseCount(Mouse->Buttons[Button]);
}

/* Gamepad */

#define GAMEPAD_BUTTONS \
	GAMEPAD_BUTTON(Unknown) \
	GAMEPAD_BUTTON(A) \
	GAMEPAD_BUTTON(B) \
	GAMEPAD_BUTTON(X) \
	GAMEPAD_BUTTON(Y) \
	GAMEPAD_BUTTON(DpadUp) \
	GAMEPAD_BUTTON(DpadDown) \
	GAMEPAD_BUTTON(DpadLeft) \
	GAMEPAD_BUTTON(DpadRight) \
	GAMEPAD_BUTTON(LeftShoulder) \
	GAMEPAD_BUTTON(RightShoulder) \
	GAMEPAD_BUTTON(LeftTrigger) \
	GAMEPAD_BUTTON(RightTrigger) \
	GAMEPAD_BUTTON(LeftStickUp) \
	GAMEPAD_BUTTON(LeftStickDown) \
	GAMEPAD_BUTTON(LeftStickLeft) \
	GAMEPAD_BUTTON(LeftStickRight) \
	GAMEPAD_BUTTON(LeftStick) \
	GAMEPAD_BUTTON(RightStickUp) \
	GAMEPAD_BUTTON(RightStickDown) \
	GAMEPAD_BUTTON(RightStickLeft) \
	GAMEPAD_BUTTON(RightStickRight) \
	GAMEPAD_BUTTON(RightStick) \
	GAMEPAD_BUTTON(Options) \
	GAMEPAD_BUTTON(Menu) \
	GAMEPAD_BUTTON(Home)

/* The button names refer to their respective physical locations on an X-Box controller */
ENUM(gamepad_button, u32){
#define GAMEPAD_BUTTON(x) GamepadButton_ ## x,
	GAMEPAD_BUTTONS
#undef GAMEPAD_BUTTON
	GamepadButton_MAX
};

struct gamepad_state{
	b32                 IsActive;
	f32                 DPadXAxis;
	f32                 DPadYAxis;
	f32                 LeftTrigger;
	f32                 RightTrigger;
	f32                 RightStickXAxis;
	f32                 RightStickYAxis;
	f32                 LeftStickXAxis;
	f32                 LeftStickYAxis;
	struct button_state Buttons[GamepadButton_MAX];
};

INLINE b32 GamepadButtonDown(const struct gamepad_state* Gamepad, enum_gamepad_button Button)
{
	return ButtonDown(Gamepad->Buttons[Button]);
}

INLINE b32 GamepadButtonIsRepeat(const struct gamepad_state* Gamepad, enum_gamepad_button Button)
{
	return ButtonIsRepeat(Gamepad->Buttons[Button]);
}

INLINE b32 GamepadButtonWasPressed(const struct gamepad_state* Gamepad, enum_gamepad_button Button)
{
	return ButtonWasPressed(Gamepad->Buttons[Button]);
}

INLINE b32 GamepadButtonWasReleased(const struct gamepad_state* Gamepad, enum_gamepad_button Button)
{
	return ButtonWasReleased(Gamepad->Buttons[Button]);
}

INLINE u32 GamepadButtonPressCount(const struct gamepad_state* Gamepad, enum_gamepad_button Button)
{
	return ButtonPressCount(Gamepad->Buttons[Button]);
}

INLINE u32 GamepadButtonReleaseCount(const struct gamepad_state* Gamepad, enum_gamepad_button Button)
{
	return ButtonReleaseCount(Gamepad->Buttons[Button]);
}

/* Combined input */

#define MAX_GAMEPADS 4

struct input_state{
	struct keyboard_state Keyboard;
	struct mouse_state    Mouse;
	struct gamepad_state  Gamepads[MAX_GAMEPADS];
};

/* Called by the platform layer before processing new input */
INLINE void InputStateNewFrame(struct input_state* Input)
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

END_API

#endif /* LEL_INPUT_INCLUDED */
