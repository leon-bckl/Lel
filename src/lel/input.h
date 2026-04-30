#ifndef LEL_INPUT_H
#define LEL_INPUT_H

#include "global.h"

BEGIN_API

/* Generic Button */

typedef struct ButtonState{
	b8 isPressed;
	u8 transitionCount; /* Sum of presses and releases since the last update */
} ButtonState;

API b32 CALL ButtonDown(const ButtonState button);
API b32 CALL ButtonIsRepeat(const ButtonState button);
/* Checks whether the button was pressed at any time since the last update */
API b32 CALL ButtonWasPressed(const ButtonState button);
/* Checks whether the button was released at any time since the last update */
API b32 CALL ButtonWasReleased(const ButtonState button);
API u32 CALL ButtonPressCount(const ButtonState button);
API u32 CALL ButtonReleaseCount(const ButtonState button);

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

ENUM(KeyboardKey, u32){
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

typedef struct InputChar{
	u32 codepoint;
	u32 modifiers;
} InputChar;

#define MAX_INPUT_CHARS 32

typedef struct KeyboardState{
	ButtonState keys[Key_MAX];
	u32         charCount;
	InputChar   chars[MAX_INPUT_CHARS];
} KeyboardState;

API b32 CALL KeyDown(const KeyboardState* keyboard, KeyboardKey key);
API b32 CALL KeyIsRepeat(const KeyboardState* keyboard, KeyboardKey key);
API b32 CALL KeyWasPressed(const KeyboardState* keyboard, KeyboardKey key);
API b32 CALL KeyWasReleased(const KeyboardState* keyboard, KeyboardKey key);
API u32 CALL KeyPressCount(const KeyboardState* keyboard, KeyboardKey key);
API u32 CALL KeyReleaseCount(const KeyboardState* keyboard, KeyboardKey key);

/* Mouse */

#define MOUSE_BUTTONS \
	MOUSE_BUTTON(Unknown) \
	MOUSE_BUTTON(Left) \
	MOUSE_BUTTON(Right) \
	MOUSE_BUTTON(Middle) \
	MOUSE_BUTTON(Extra1) \
	MOUSE_BUTTON(Extra2)

ENUM(MouseButton, u32){
#define MOUSE_BUTTON(x) MouseButton_ ## x,
	MOUSE_BUTTONS
#undef MOUSE_BUTTON
	MouseButton_MAX
};

typedef struct MouseState{
	b32         isInside; /* xPos and yPos should only be considered if this is true */
	i32         xPos; /* Mouse x and y positions are only valid if the cursor is not currently being captured */
	i32         yPos;
	f32         relYPos;
	f32         relXPos;
	f32         horizontalScroll;
	f32         verticalScroll;
	f32         magnification; /* For trackpads that support the two-finger zoom gesture */
	ButtonState buttons[MouseButton_MAX];
} MouseState;

API b32 CALL MouseButtonDown(const MouseState* mouse, MouseButton button);
API b32 CALL MouseButtonIsRepeat(const MouseState* mouse, MouseButton button);
API b32 CALL MouseButtonWasPressed(const MouseState* mouse, MouseButton button);
API b32 CALL MouseButtonWasReleased(const MouseState* mouse, MouseButton button);
API u32 CALL MouseButtonPressCount(const MouseState* mouse, MouseButton button);
API u32 CALL MouseButtonReleaseCount(const MouseState* mouse, MouseButton button);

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
ENUM(GamepadButton, u32){
#define GAMEPAD_BUTTON(x) GamepadButton_ ## x,
	GAMEPAD_BUTTONS
#undef GAMEPAD_BUTTON
	GamepadButton_MAX
};

typedef struct GamepadState{
	b32         isActive;
	f32         dPadXAxis;
	f32         dPadYAxis;
	f32         leftTrigger;
	f32         rightTrigger;
	f32         rightStickXAxis;
	f32         rightStickYAxis;
	f32         leftStickXAxis;
	f32         leftStickYAxis;
	ButtonState buttons[GamepadButton_MAX];
} GamepadState;

API b32 CALL GamepadButtonDown(const GamepadState* gamepad, GamepadButton button);
API b32 CALL GamepadButtonIsRepeat(const GamepadState* gamepad, GamepadButton button);
API b32 CALL GamepadButtonWasPressed(const GamepadState* gamepad, GamepadButton button);
API b32 CALL GamepadButtonWasReleased(const GamepadState* gamepad, GamepadButton button);
API u32 CALL GamepadButtonPressCount(const GamepadState* gamepad, GamepadButton button);
API u32 CALL GamepadButtonReleaseCount(const GamepadState* gamepad, GamepadButton button);

/* Combined input */

#define MAX_GAMEPADS 4

typedef struct InputState{
	KeyboardState keyboard;
	MouseState    mouse;
	GamepadState  gamepads[MAX_GAMEPADS];
} InputState;

/* Called by the platform layer before processing new input */
API void CALL InputStateNewFrame(InputState* input);

END_API

#endif /* LEL_INPUT_H */
