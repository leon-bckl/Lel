#ifndef LEL_INPUT_INCLUDED
#define LEL_INPUT_INCLUDED

#include "global.h"

BEGIN_API

/*
 * Keyboard Keys according to their physical location on the standard us layout.
 * For non-us keyboards Key_name will return the actual name of the key.
 * For instance Key_Y would be 'Z' on a german keyboard.
 * This allows for a single binding being used across different layouts without requiring the user
 * to rebind it.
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
	Key_MAX_VALUE
};

enum mouse_button{
	MouseButton_Left,
	MouseButton_Right,
	MouseButton_Middle,
	MouseButton_Extra1,
	MouseButton_Extra2,
	MouseButton_MAX_VALUE
};

struct input_state{
	b8                 Keys[Key_MAX_VALUE];
	b8                 Buttons[MouseButton_MAX_VALUE];
	u32                MouseX;
	u32                MouseY;
	float              RelMouseX;   // Platform specific values
	float              RelMouseY;   // For accurate relative movement within a window use MouseX and MouseY
	float              VerticalScroll;
	u32                CharCount;
	char               Chars[32];
};

END_API

#endif // LEL_INPUT_INCLUDED
