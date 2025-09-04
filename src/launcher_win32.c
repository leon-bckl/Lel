#include "lel/input.h"
#include "lel/win32.h"
#include "lel/memory.h"
#include "lel/render.h"
#include "lel/string.h"
#include "lel/application.h"
#include "lel/os.h"

// Globals

static struct os_interface       g_Win32;
static struct os_init_config     g_Config;

static usize                     g_AllocationGranularity;

static wchar_t                   g_BasePath[MAX_PATH];
static wchar_t                   g_UserPath[MAX_PATH];
static wchar_t                   g_SavePath[MAX_PATH];
static wchar_t                   g_TempPath[MAX_PATH];
static wchar_t                   g_CurrPath[MAX_PATH];

static HKL                       g_USKeyboardLayout;
static enum_keyboard_key         g_KeysByKeyCode[256]; // Mapping between windows key codes and enum_keyboard_key

static u64                       g_TimerFrequency;

static HWND                      g_MainWindow;

static b32                       g_Interrupted;

#define WIN32_FUNC(name, ret, args) static ret(WINAPI*name)args;
USER32_FUNCS
#undef WIN32_FUNC

// Helpers

static void DebugLog(enum_os_debug_message_type Type, struct string Message)
{
	UNUSED(Type);

	if(Message.Length > 0)
	{
		if(Message.Data[Message.Length] == '\0')
		{
			OutputDebugStringA((const char*)Message.Data);
		}
		else
		{
			char Buffer[2048];
			const usize Len = MIN(sizeof(Buffer), Message.Length) - 1;

			MemoryCopy(Buffer, Message.Data, Len);
			Buffer[Len] = '\0';
			OutputDebugStringA(Buffer);
		}
	}

	OutputDebugStringA("\n");
}

static void DebugLogf(enum_os_debug_message_type Type, struct string Fmt, struct string Arg)
{
	u8                   BufferData[2048] = {0};
	struct string_buffer Buffer = STR_BUFFER(BufferData);
	DebugLog(Type, StringFormat1(&Buffer, Fmt, Arg));
}

static void DebugLogfW(enum_os_debug_message_type Type, struct string Fmt, const wchar_t* Arg)
{
	u8        Buffer[2048] = {0};
	const int Len = WideCharToMultiByte(CP_UTF8, 0, Arg, -1, (char*)Buffer, (int)ARRAY_COUNT(Buffer), NULL, NULL);

	if(Len > 0)
		DebugLogf(Type, Fmt, MakeString(Buffer, (usize)Len));
}

struct window_user_data{
	struct application_interface* App;
	struct input_state*           Input;
	struct render_interface*      Renderer;
	b32                           WasMaximized;
	RECT                          Rect;
	wchar_t                       LowSurrogate;
};

static b32 ConvertToWindowsPath(struct string Path, wchar_t* Buffer, DWORD BufferSize)
{
	if(Path.Length == 0)
	{
		*Buffer = '\0';
		return true;
	}
	else if(Path.Length >= BufferSize)
	{
		DebugLog(OsDebugMessage_Error, STR("ConvertToWindowsPath: Buffer size not large enough"));
		return false;
	}

	const int PathLen = MultiByteToWideChar(CP_UTF8, 0, (const char*)Path.Data, (int)Path.Length, Buffer, BufferSize);

	if(PathLen)
	{
		Buffer[PathLen] = '\0';

		for(wchar_t* c = Buffer; *c; ++c)
		{
			if(*c == '/')
				*c = '\\';
		}

		return true;
	}

	DebugLog(OsDebugMessage_Error, STR("ConvertToWindowsPath: MultiByteToWideChar failed"));

	return false;
}

static DWORD WideStringLength(const wchar_t* Str)
{
	DWORD Result = 0;

	while(*(Str++))
		++Result;

	return Result;
}

static b32 AssemblePath(enum_os_path_prefix Prefix, struct string Path, wchar_t* Buffer, DWORD BufferSize)
{
	if(Prefix != OsPathPrefix_None && !OsIsSafeRelativePath(Path))
	{
		ASSERT(!"Unsafe relative path");
		DebugLogf(OsDebugMessage_Error, STR("Unsafe relative path: "), Path);
		return false;
	}

	const wchar_t* BasePath;

	switch(Prefix)
	{
	case OsPathPrefix_None:
		BasePath = L"";
		break;
	case OsPathPrefix_Base:
		BasePath = g_BasePath;
		break;
	case OsPathPrefix_User:
		BasePath = g_UserPath;
		break;
	case OsPathPrefix_Save:
		BasePath = g_SavePath;
		break;
	case OsPathPrefix_Temp:
		BasePath = g_TempPath;
		break;
	case OsPathPrefix_Curr:
		BasePath = g_CurrPath;
		break;
	default:
		ASSERT(!"Invalid path prefix");
		return false;
	}

	DWORD Len = (DWORD)WideStringLength(BasePath);

	if(BufferSize <= Len)
	{
		DebugLog(OsDebugMessage_Error, STR("AssemblePath: Buffer not large enough"));
		return false;
	}

	MemoryCopy(Buffer, BasePath, Len * sizeof(wchar_t));
	Buffer[Len] = '\0';

	if(!ConvertToWindowsPath(Path, Buffer + Len, BufferSize - Len))
		return false;

	return true;
}

/*
 * Windowing
 */

static void SetWindowUserData(HWND Window, struct window_user_data* UserData)
{
	SetWindowLongPtrW(Window, GWLP_USERDATA, (LONG_PTR)UserData);
	SetWindowPos(Window, NULL, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOOWNERZORDER | SWP_NOREDRAW | SWP_NOSIZE);
}

static struct window_user_data* GetWindowUserData(HWND Window)
{
	return (struct window_user_data*)GetWindowLongPtrW(Window, GWLP_USERDATA);
}

static void UpdateAndRenderApplication(struct application_interface* App, struct input_state* Input, struct render_interface* Renderer, b32 ExitForced);

static WINDOW_PROC(WindowProc)
{
	struct window_user_data* WindowData = GetWindowUserData(hWnd);

	if(!WindowData) // This is NULL at startup
		return DefWindowProcW(hWnd, Msg, wParam, lParam);

	struct application_interface* App = WindowData->App;
	struct input_state* Input = WindowData->Input;

	switch(Msg)
	{
	case WM_INPUT:
		if(App && Input)
		{
			RAWINPUT RawInput;
			UINT RawInputSize = sizeof(RawInput);

			if(GET_RAWINPUT_CODE_WPARAM(wParam) != RIM_INPUT)
				return 0;

			if(GetRawInputData((HRAWINPUT)(lParam), RID_INPUT, &RawInput, &RawInputSize, sizeof(RAWINPUTHEADER)) != (UINT)-1)
			{
				if(RawInput.header.dwType == RIM_TYPEKEYBOARD)
				{
					const RAWKEYBOARD* Keyboard = &RawInput.data.keyboard;
					UINT ScanCode = Keyboard->MakeCode;
					UINT KeyCode = Keyboard->VKey;
					BOOL IsExtendedKey = (Keyboard->Flags & RI_KEY_E0) != 0;

					if(KeyCode == 0xFF)
					{
						DefWindowProcW(hWnd, Msg, wParam, lParam);
						return 0;
					}

					if((Keyboard->Flags & RI_KEY_E1) != 0)
					{
						if(KeyCode == VK_PAUSE)
							ScanCode = 0x45;
						else
							ScanCode = MapVirtualKeyW(KeyCode, MAPVK_VK_TO_VSC);
					}

					if(KeyCode == VK_SHIFT){ // Differentiate between left and right shift
						KeyCode = MapVirtualKeyW(ScanCode, MAPVK_VSC_TO_VK_EX);
					}
					else if(IsExtendedKey){ // Extended key: take the other version of the key on the right side of the keyboard
						switch(KeyCode)
						{
						case VK_CONTROL: KeyCode = VK_RCONTROL;  break;
						case VK_MENU:    KeyCode = VK_RMENU;     break;
						case VK_RETURN:  KeyCode = VK_SEPARATOR; break;
						default:
							break;
						}
					}
					else // Non-extended key: translate to vk on standard us layout using the scan code
					{
						switch(KeyCode)
						{
						case VK_CONTROL: KeyCode = VK_LCONTROL; break;
						case VK_MENU:    KeyCode = VK_LMENU;    break;
						case VK_LEFT:    KeyCode = VK_NUMPAD4;  break;
						case VK_RIGHT:   KeyCode = VK_NUMPAD6;  break;
						case VK_UP:      KeyCode = VK_NUMPAD8;  break;
						case VK_DOWN:    KeyCode = VK_NUMPAD2;  break;
						case VK_CLEAR:   KeyCode = VK_NUMPAD5;  break;
						case VK_INSERT:  KeyCode = VK_NUMPAD0;  break;
						case VK_DELETE:  KeyCode = VK_DECIMAL;  break;
						case VK_HOME:    KeyCode = VK_NUMPAD7;  break;
						case VK_END:     KeyCode = VK_NUMPAD1;  break;
						case VK_PRIOR:   KeyCode = VK_NUMPAD9;  break;
						case VK_NEXT:    KeyCode = VK_NUMPAD3;  break;
						default:
							// Map key code to US layout
							if((KeyCode >= 'A' && KeyCode <= 'Z') ||
							   (KeyCode >= '0' && KeyCode <= '9') ||
							   (KeyCode >= VK_OEM_1 && KeyCode <= VK_OEM_3) ||
							   (KeyCode >= VK_OEM_4 && KeyCode <= VK_OEM_8))
							   {
								UINT k = MapVirtualKeyExW(ScanCode, MAPVK_VSC_TO_VK, g_USKeyboardLayout);

								if(k != 0)
									KeyCode = k;
							}
						}
					}

					if(KeyCode < ARRAY_COUNT(g_KeysByKeyCode))
					{
						struct button_state* State = &Input->Keyboard.Keys[g_KeysByKeyCode[KeyCode]];

						State->IsPressed = (Keyboard->Flags & RI_KEY_BREAK) == 0;
						++State->TransitionCount;
					}
				}
				else if(RawInput.header.dwType == RIM_TYPEMOUSE)
				{
					const RAWMOUSE* Mouse = &RawInput.data.mouse;

					// Buttons

					if(Mouse->usButtonFlags)
					{
						if(Mouse->usButtonFlags & RI_MOUSE_LEFT_BUTTON_DOWN)
						{
							Input->Mouse.Buttons[MouseButton_Left].IsPressed = true;
							++Input->Mouse.Buttons[MouseButton_Left].TransitionCount;
						}
						else if(Mouse->usButtonFlags & RI_MOUSE_LEFT_BUTTON_UP)
						{
							Input->Mouse.Buttons[MouseButton_Left].IsPressed = false;
							++Input->Mouse.Buttons[MouseButton_Left].TransitionCount;
						}

						if(Mouse->usButtonFlags & RI_MOUSE_RIGHT_BUTTON_DOWN)
						{
							Input->Mouse.Buttons[MouseButton_Right].IsPressed = true;
							++Input->Mouse.Buttons[MouseButton_Right].TransitionCount;
						}
						else if(Mouse->usButtonFlags & RI_MOUSE_RIGHT_BUTTON_UP)
						{
							Input->Mouse.Buttons[MouseButton_Right].IsPressed = false;
							++Input->Mouse.Buttons[MouseButton_Right].TransitionCount;
						}

						if(Mouse->usButtonFlags & RI_MOUSE_MIDDLE_BUTTON_DOWN)
						{
							Input->Mouse.Buttons[MouseButton_Middle].IsPressed = true;
							++Input->Mouse.Buttons[MouseButton_Middle].TransitionCount;
						}
						else if(Mouse->usButtonFlags & RI_MOUSE_MIDDLE_BUTTON_UP)
						{
							Input->Mouse.Buttons[MouseButton_Middle].IsPressed = false;
							++Input->Mouse.Buttons[MouseButton_Middle].TransitionCount;
						}

						if(Mouse->usButtonFlags & RI_MOUSE_BUTTON_4_DOWN)
						{
							Input->Mouse.Buttons[MouseButton_Extra1].IsPressed = true;
							++Input->Mouse.Buttons[MouseButton_Extra1].TransitionCount;
						}
						else if(Mouse->usButtonFlags & RI_MOUSE_BUTTON_4_UP)
						{
							Input->Mouse.Buttons[MouseButton_Extra1].IsPressed = false;
							++Input->Mouse.Buttons[MouseButton_Extra1].TransitionCount;
						}

						if(Mouse->usButtonFlags & RI_MOUSE_BUTTON_5_DOWN)
						{
							Input->Mouse.Buttons[MouseButton_Extra2].IsPressed = true;
							++Input->Mouse.Buttons[MouseButton_Extra2].TransitionCount;
						}
						else if(Mouse->usButtonFlags & RI_MOUSE_BUTTON_5_UP)
						{
							Input->Mouse.Buttons[MouseButton_Extra2].IsPressed = false;
							++Input->Mouse.Buttons[MouseButton_Extra2].TransitionCount;
						}

						// Wheel

						if(Mouse->usButtonFlags & RI_MOUSE_WHEEL)
							Input->Mouse.VerticalScroll += (f32)(SHORT)Mouse->usButtonData / (f32)WHEEL_DELTA;
					}

					// Movement

					if((Mouse->usFlags & MOUSE_MOVE_ABSOLUTE) == MOUSE_MOVE_ABSOLUTE)
					{
						b32 IsVirtualDesktop = (Mouse->usFlags & MOUSE_VIRTUAL_DESKTOP) == MOUSE_VIRTUAL_DESKTOP;
						int Width = GetSystemMetrics(IsVirtualDesktop ? SM_CXVIRTUALSCREEN : SM_CXSCREEN);
						int Height = GetSystemMetrics(IsVirtualDesktop ? SM_CYVIRTUALSCREEN : SM_CYSCREEN);
						f32 X = ((f32)Mouse->lLastX / 65535.0f) * (f32)Width;
						f32 Y = ((f32)Mouse->lLastY / 65535.0f) * (f32)Height;

						static f32 PrevX = -1.0f;
						static f32 PrevY = -1.0f;

						if(PrevX >= 0.0f){ // Prevent initial high relative movement
							Input->Mouse.RelXPos += X - PrevX;
							Input->Mouse.RelYPos += Y - PrevY;
						}

						PrevX = X;
						PrevY = Y;
					}
					else if(Mouse->lLastX != 0 || Mouse->lLastY != 0)
					{
						Input->Mouse.RelXPos += (f32)Mouse->lLastX;
						Input->Mouse.RelYPos += (f32)Mouse->lLastY;
					}
				}
			}

			DefWindowProcW(hWnd, Msg, wParam, lParam);
		}

		return 0;
	case WM_MOUSEMOVE:
		if(App && Input)
		{
			Input->Mouse.XPos = MAX(GET_X_LPARAM(lParam), 0);
			Input->Mouse.YPos = MAX(GET_Y_LPARAM(lParam), 0);
		}

		return 0;
	case WM_CHAR:
	case WM_SYSCHAR:
		{
			u32 Codepoint;
			wchar_t InputChar = LOWORD(wParam);

			if(IS_LOW_SURROGATE(InputChar))
			{
				WindowData->LowSurrogate = InputChar;
				Codepoint = 0;
			}
			else if(IS_HIGH_SURROGATE(InputChar))
			{
				WindowData->LowSurrogate = 0;
				Codepoint = ((WindowData->LowSurrogate & 0x3FF) | (InputChar & 0x3FF)) + 0x10000;
			}
			else
			{
				WindowData->LowSurrogate = 0;
				Codepoint = InputChar;
			}

			if(Codepoint != 0 && Input->Keyboard.CharCount < MAX_INPUT_CHARS)
			{
				u32 Modifiers = 0;

				if(Input->Keyboard.Keys[Key_LeftShift].IsPressed || Input->Keyboard.Keys[Key_RightShift].IsPressed)
					Modifiers |= KeyModifier_Shift;

				if(Input->Keyboard.Keys[Key_LeftControl].IsPressed || Input->Keyboard.Keys[Key_RightControl].IsPressed)
					Modifiers |= KeyModifier_Control;

				if(Input->Keyboard.Keys[Key_LeftAlt].IsPressed || Input->Keyboard.Keys[Key_RightAlt].IsPressed)
					Modifiers |= KeyModifier_Alt;

				if(Input->Keyboard.Keys[Key_LeftCommand].IsPressed || Input->Keyboard.Keys[Key_RightCommand].IsPressed)
					Modifiers |= KeyModifier_Command;

				// ctrl + alpha key will not produce a character but a control code from 1 to 26.
				// Catch that and convert them back to the actual characters that are expected.
				// TODO: This might not work on non-English keyboards (but does it even matter?)
				if(Codepoint < 26 && (Modifiers & KeyModifier_Control))
				{
					if(Modifiers & KeyModifier_Shift)
						Codepoint += 'A' - 1;
					else
						Codepoint += 'a' - 1;
				}

				Input->Keyboard.Chars[Input->Keyboard.CharCount].Codepoint = Codepoint;
				Input->Keyboard.Chars[Input->Keyboard.CharCount].Modifiers = Modifiers;
				++Input->Keyboard.CharCount;
			}
		}

		return 0;
	case WM_PAINT:
		/* UpdateAndRenderApplication(WindowData->App, WindowData->Input, WindowData->Renderer, false); */
		break;
	case WM_ACTIVATEAPP:
		if(wParam){ // Gained focus
			App->OnEvent(WindowData->App, AppEvent_GainedFocus);

			/* enum_fullscreen_mode Mode = RendererGetFullscreenMode(WindowData->Renderer); */

			/* if(Mode != WindowData->FullscreenMode){ */
			/* 	if(WindowData->WasMaximized){ // Only restore window if it was manually maximized when focus was lost */
			/* 		SetWindowPos(hWnd, NULL, WindowData->Rect.left, WindowData->Rect.top, 0, 0, SWP_NOSIZE); // Restore position */
			/* 		ShowWindow(hWnd, SW_RESTORE); */
			/* 	} */

			/* 	RendererSetFullscreenMode(WindowData->Renderer, WindowData->FullscreenMode); */
			/* } */
		}
		else // Lost focus
		{
			App->OnEvent(WindowData->App, AppEvent_LostFocus);

			/* WindowData->FullscreenMode = RendererGetFullscreenMode(WindowData->Renderer); */

			/* if(WindowData->FullscreenMode == Fullscreen_Exclusive) */
			/* 	RendererSetFullscreenMode(WindowData->Renderer, Fullscreen_None); */

			/* // Lost focus while in exclusive fullscreen so maximize the window */
			/* if(!IsZoomed(hWnd) && WindowData->FullscreenMode == Fullscreen_Exclusive){ */
			/* 	GetWindowRect(hWnd, &WindowData->Rect); */
			/* 	SetWindowPos(hWnd, NULL, 0, 0, 0, 0, SWP_NOSIZE); // Move window to screen corner to reduce visual flicker */
			/* 	ShowWindow(hWnd, SW_SHOWMAXIMIZED); */
			/* 	WindowData->WasMaximized = true; */
			/* }else{ */
			/* 	WindowData->WasMaximized = false; */
			/* } */
		}

		return 0;
	case WM_GETMINMAXINFO:
		{
			MINMAXINFO* MinMaxInfo = (MINMAXINFO*)lParam;
			MinMaxInfo->ptMinTrackSize.x = 256;
			MinMaxInfo->ptMinTrackSize.y = 256;
		}

		return 0;
	case WM_CLOSE:
		App->State = AppState_ExitRequested;
		return 0;
	case WM_DESTROY:
		return 0;
	}

	return DefWindowProcW(hWnd, Msg, wParam, lParam);
}

#define MAIN_WINDOWCLASS_NAME L"LelMainWindow"

static HWND CreateWindow(struct string Title, u32 Width, u32 Height, struct window_user_data* UserData)
{
	static b32 WindowClassRegistered = false;

	if(!WindowClassRegistered)
	{
		// Register main window class
		WNDCLASSEXW WindowClass;
		HINSTANCE ExecutableInstance = GetModuleHandleW(NULL);

		WindowClass.cbSize = sizeof(WindowClass);
		WindowClass.style = CS_OWNDC | CS_HREDRAW | CS_VREDRAW;
		WindowClass.lpfnWndProc = WindowProc;
		WindowClass.cbClsExtra = 0;
		WindowClass.cbWndExtra = 0;
		WindowClass.hInstance = ExecutableInstance;
		WindowClass.hIcon = (HICON)(LoadImageW(ExecutableInstance, L"Lel", IMAGE_ICON, 0, 0, LR_SHARED));
		WindowClass.hCursor = NULL;
		WindowClass.hbrBackground = NULL;
		WindowClass.lpszMenuName = NULL;
		WindowClass.lpszClassName = MAIN_WINDOWCLASS_NAME;
		WindowClass.hIconSm = NULL;

		if(!RegisterClassExW(&WindowClass))
			return NULL;

		WindowClassRegistered = true;
	}

	wchar_t TitleW[256];
	int TitleLen = MultiByteToWideChar(CP_UTF8, 0, (const char*)Title.Data, (int)MIN(Title.Length, ARRAY_COUNT(TitleW) - 1), TitleW, ARRAY_COUNT(TitleW));

	TitleW[TitleLen] = '\0';

	HWND Window = CreateWindowExW(0, // DEBUG ? WS_EX_TOPMOST : 0,
	                              MAIN_WINDOWCLASS_NAME,
	                              TitleW,
	                              WS_OVERLAPPEDWINDOW,
	                              CW_USEDEFAULT,
	                              CW_USEDEFAULT,
	                              (int)Width,
	                              (int)Height,
	                              NULL,
	                              NULL,
	                              GetModuleHandleW(NULL),
	                              NULL);

	if(!Window)
		return NULL;

	ShowWindow(Window, SW_SHOWNORMAL); // NOTE: Initial call to ShowWindow ignores the second parameter
	SetWindowUserData(Window, UserData);

	// Register raw input

	RAWINPUTDEVICE RawInput[2];

	RawInput[0].usUsagePage = HID_USAGE_PAGE_GENERIC;
	RawInput[0].usUsage = HID_USAGE_GENERIC_KEYBOARD;
	RawInput[0].dwFlags = 0;
	RawInput[0].hwndTarget = Window;

	RawInput[1].usUsagePage = HID_USAGE_PAGE_GENERIC;
	RawInput[1].usUsage = HID_USAGE_GENERIC_MOUSE;
	RawInput[1].dwFlags = 0;
	RawInput[1].hwndTarget = Window;

	RegisterRawInputDevices(RawInput, ARRAY_COUNT(RawInput), sizeof(RAWINPUTDEVICE));

	return Window;
}

/*
 * Win32 os interface
 */

static OS_COMMIT_MEMORY(Win32CommitMemory)
{
	void* MemoryPageAligned = (void*)ALIGN_DOWN((uptr)Memory, g_Win32.PageSize);
	usize AlignmentOffset = (uptr)Memory - (uptr)MemoryPageAligned;
	usize PageAlignedSize = ALIGN_UP(Size + AlignmentOffset, g_Win32.PageSize);
	return VirtualAlloc(MemoryPageAligned, PageAlignedSize, MEM_COMMIT, PAGE_READWRITE) != NULL;
}

static OS_DECOMMIT_MEMORY(Win32DecommitMemory)
{
	void* MemoryPageAligned = (void*)ALIGN_DOWN((uptr)Memory, g_Win32.PageSize);
	usize AlignmentOffset = (uptr)Memory - (uptr)MemoryPageAligned;
	usize PageAlignedSize = ALIGN_UP(Size + AlignmentOffset, g_Win32.PageSize);
	VirtualFree(MemoryPageAligned, PageAlignedSize, MEM_DECOMMIT);
}

static OS_NANOSECONDS(Win32Nanoseconds)
{
	LARGE_INTEGER Count;
	QueryPerformanceCounter(&Count);
	return (u64)Count.QuadPart * 1000000000ULL / g_TimerFrequency;
}

static OS_TIME(Win32LocalTime)
{
	SYSTEMTIME SystemTime;

	GetLocalTime(&SystemTime);

	DateTime->Year        = (u16)SystemTime.wYear;
	DateTime->Millisecond = (u16)SystemTime.wMilliseconds;
	DateTime->Second      = (u8)SystemTime.wSecond;
	DateTime->Minute      = (u8)SystemTime.wMinute;
	DateTime->Hour        = (u8)SystemTime.wHour;
	DateTime->Day         = (u8)SystemTime.wDay;
	DateTime->Month       = (u8)SystemTime.wMonth;
	DateTime->DayOfWeek   = (u8)SystemTime.wDayOfWeek + 1;
}

static OS_SLEEP(Win32Sleep)
{
	Sleep(Milliseconds);
}

static OS_CONSOLE_MESSAGE(Win32ConsoleMessage)
{
	const HANDLE OutHandle = GetStdHandle(Type == OsConsole_Stdout ? STD_OUTPUT_HANDLE : STD_ERROR_HANDLE);
	DWORD Mode;
	const BOOL RedirectedToFile = !GetConsoleMode(OutHandle, &Mode);

	if(RedirectedToFile)
	{
		WriteFile(OutHandle, Message.Data, (DWORD)Message.Length, NULL, NULL);
	}
	else
	{
		wchar_t MsgW[4096];
		const usize BufferSize = ARRAY_COUNT(MsgW);

		while(Message.Length > 0)
		{
			usize TempLen = MIN(Message.Length, BufferSize);

			// Make sure the buffer does not end with a partial utf8 character
			if((Message.Data[TempLen - 1] & 0xC0) == 0x80 || Utf8CharSize(Message.Data[TempLen - 1]) > 1)
			{
				while(TempLen > 0 && (Message.Data[TempLen] & 0xC0) == 0x80)
					--TempLen;
			}

			const int MsgLen = MultiByteToWideChar(CP_UTF8, 0, (const char*)Message.Data, (int)Message.Length, MsgW, ARRAY_COUNT(MsgW));

			if(MsgLen > 0)
				WriteConsoleW(OutHandle, MsgW, MsgLen, NULL, NULL);

			Message.Length -= TempLen;
			Message.Data += TempLen;
		}
	}
}

static OS_USER_MESSAGE(Win32UserMessage)
{
	{
		enum_os_debug_message_type DebugMessageType;

		switch(Type)
		{
		case OsMessage_Warning:
			DebugMessageType = OsDebugMessage_Warning;
			break;
		case OsMessage_Error:
		case OsMessage_FatalError:
			DebugMessageType = OsDebugMessage_Error;
			break;
		default:
			DebugMessageType = OsDebugMessage_Info;
		}

		DebugLog(DebugMessageType, Message);
	}

	wchar_t MsgW[1024];
	int MsgLen = MultiByteToWideChar(CP_UTF8, 0, (const char*)Message.Data, (int)Message.Length, MsgW, ARRAY_COUNT(MsgW) - 1);

	MsgW[MsgLen] = '\0';

	if(MessageBoxW)
	{
		UINT MessageBoxType = MB_OK;

		switch(Type)
		{
		case OsMessage_Warning:
			MessageBoxType |= MB_ICONWARNING;
			break;
		case OsMessage_Error:
		case OsMessage_FatalError:
			MessageBoxType |= MB_ICONERROR;
			break;
		default:
			MessageBoxType |= MB_ICONINFORMATION;
		}

		const wchar_t* MsgTypeStr[] = {
			L"Info",
			L"Warning",
			L"Error",
			L"Fatal Error"
		};

		MessageBoxW(NULL, MsgW, MsgTypeStr[Type], MessageBoxType);
	}
	else
	{
		const struct string MsgTypeStr[] = {
			CSTR("Info"),
			CSTR("Warning"),
			CSTR("Error"),
			CSTR("Fatal Error")
		};

		enum_os_console_out Out = Type >= OsMessage_Warning ? OsConsole_Stderr : OsConsole_Stdout;
		Win32ConsoleMessage(Out, MsgTypeStr[Type]);
		Win32ConsoleMessage(Out, STR(": "));
		Win32ConsoleMessage(Out, Message);
		Win32ConsoleMessage(Out, STR("\n"));
	}

	if(Type == OsMessage_FatalError)
		ExitProcess(1);
}

static OS_DEBUG_MESSAGE(Win32DebugMessage)
{
	DebugLog(Type, Message);
}

static OS_MAKE_DIRECTORY(Win32MakeDirectory)
{
	wchar_t PathBuffer[MAX_PATH];

	if(AssemblePath(Prefix, Path, PathBuffer, ARRAY_COUNT(PathBuffer)))
	{
		for(wchar_t* p = PathBuffer; *p; ++p)
		{
			while(*p && *p != '/' && *p != '\\')
				++p;

			wchar_t curr = *p;

			*p = '\0';

			DWORD attributes = GetFileAttributesW(PathBuffer);

			if(attributes == INVALID_FILE_ATTRIBUTES || (attributes & FILE_ATTRIBUTE_DIRECTORY) == 0)
			{
				if(!CreateDirectoryW(PathBuffer, NULL))
					return false;
			}

			*p = curr;
		}
	}

	return true;
}

static OS_FIND_FILE(Win32FindFile)
{
	wchar_t PathBuffer[MAX_PATH];

	if(!AssemblePath(Prefix, Path, PathBuffer, ARRAY_COUNT(PathBuffer)))
		return false;

	WIN32_FILE_ATTRIBUTE_DATA Attributes;

	if(!GetFileAttributesExW(PathBuffer, GetFileExInfoStandard, &Attributes))
		return false;

	Out->Prefix = Prefix;
	Out->Path = Path;
	Out->Flags = (Attributes.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) ? FileInfo_Directory : 0;
	Out->Size = ((u64)Attributes.nFileSizeHigh << 32) | Attributes.nFileSizeLow;
	Out->LastModified = ((u64)Attributes.ftLastWriteTime.dwHighDateTime << 32) | Attributes.ftLastWriteTime.dwLowDateTime;

	return true;
}

static OS_FIND_MATCHING_FILES(Win32FindMatchingFiles)
{
	wchar_t TempPath[MAX_PATH];

	if(!AssemblePath(Prefix, Path, TempPath, ARRAY_COUNT(TempPath)))
		return;

	DWORD DirPathLen = WideStringLength(TempPath);

	if(TempPath[DirPathLen] != '\\')
	{
		if(DirPathLen + 2 >= ARRAY_COUNT(TempPath))
			return;

		TempPath[DirPathLen++] = '\\';
		TempPath[DirPathLen] = '\0';
	}

	if(!ConvertToWindowsPath(Pattern, TempPath + DirPathLen, ARRAY_COUNT(TempPath) - DirPathLen))
		return;

	WIN32_FIND_DATAW FindData;
	HANDLE FindHandle = FindFirstFileW(TempPath, &FindData);

	if(FindHandle != INVALID_HANDLE_VALUE)
	{
		u8 FilePathBufferData[MAX_PATH];
		struct string_buffer FilePathBuffer = STR_BUFFER(FilePathBufferData);
		struct string BasePath = PathConcat(Path, STR(""), &FilePathBuffer);

		do
		{
			if((FindData.cFileName[0] == '.' && FindData.cFileName[1] == '\0') || (FindData.cFileName[0] == '.' && FindData.cFileName[1] == '.' && FindData.cFileName[2] == '\0'))
				continue;

			if(!WideCharToMultiByte(CP_UTF8, 0, FindData.cFileName, -1, (char*)FilePathBufferData + BasePath.Length, (int)(ARRAY_COUNT(FilePathBufferData) - BasePath.Length), NULL, NULL))
				continue;

			struct os_file_info FileInfo;
			FileInfo.Prefix = Prefix;
			FileInfo.Path = MakeString(BasePath.Data, BasePath.Length + CStringLength((const char*)BasePath.Data + BasePath.Length));
			FileInfo.Flags = (FindData.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) ? FileInfo_Directory : 0;
			FileInfo.Size = ((u64)FindData.nFileSizeHigh << 32) | FindData.nFileSizeLow;
			FileInfo.LastModified = ((u64)FindData.ftLastWriteTime.dwHighDateTime << 32) | FindData.ftLastWriteTime.dwLowDateTime;

			if(!Callback(&FileInfo, UserData))
				break;
		}
		while(FindNextFileW(FindHandle, &FindData));

		FindClose(FindHandle);
	}
}

static OS_REAL_PATH(Win32RealPath)
{
	wchar_t TempPath[MAX_PATH];
	struct string Result = {0};

	if(Prefix == OsPathPrefix_None || OsIsSafeRelativePath(Path))
	{
		if(AssemblePath(Prefix, Path, TempPath, ARRAY_COUNT(TempPath)))
		{
			wchar_t RealPath[MAX_PATH];

			if(GetFullPathNameW(TempPath, ARRAY_COUNT(RealPath), RealPath, NULL))
			{
				u8* Data = Buffer->Data + Buffer->Used;
				int Len = WideCharToMultiByte(CP_UTF8, 0, RealPath, (int)WideStringLength(RealPath), (char*)Data, (int)MIN(Buffer->Size - Buffer->Used, I32_MAX), NULL, NULL);

				if(Len > 0)
					Result = MakeString(Data, Len);
			}
		}
	}

	return Result;
}

static OS_OPEN_FILE(Win32OpenFile)
{
	wchar_t PathBuffer[MAX_PATH];
	struct os_file_handle File = {0};

	if(AssemblePath(Prefix, Path, PathBuffer, ARRAY_COUNT(PathBuffer)))
	{
		DWORD Access;
		DWORD Create;

		if(Mode == OsFile_Read)
		{
			Access = GENERIC_READ;
			Create = OPEN_EXISTING;
		}
		else
		{
			Access = GENERIC_WRITE;
			Create = CREATE_ALWAYS;
		}

		HANDLE FileHandle = CreateFileW(PathBuffer, Access, FILE_SHARE_READ, NULL, Create, FILE_ATTRIBUTE_NORMAL, NULL);

		if(FileHandle != INVALID_HANDLE_VALUE)
		{
			if(Mode == OsFile_WriteAppend)
				SetFilePointerEx(FileHandle, (LARGE_INTEGER){0}, NULL, FILE_END);

			File.OsHandle = FileHandle;
			File.IsValid = true;
		}
	}

	return File;
}

static OS_CLOSE_FILE(Win32CloseFile)
{
	if(File->IsValid)
	{
		CloseHandle((HANDLE)File->OsHandle);
		File->IsValid = false;
	}
}

static OS_READ_FILE(Win32ReadFile)
{
	if(!File->IsValid)
		return false;

	DWORD NumRead;

	do
	{
		DWORD ReadSize = Size > U32_MAX ? U32_MAX : (DWORD)Size;

		Size -= ReadSize;

		if(!ReadFile((HANDLE)File->OsHandle, Buffer, ReadSize, &NumRead, NULL))
			return false;

		Buffer = (u8*)Buffer + ReadSize;
	}
	while(Size > 0);

	return true;
}

static OS_WRITE_FILE(Win32WriteFile)
{
	if(!File->IsValid)
		return false;

	DWORD NumWritten;

	do
	{
		DWORD WriteSize = Size > U32_MAX ? U32_MAX : (DWORD)Size;

		Size -= WriteSize;

		if(!WriteFile((HANDLE)File->OsHandle, Data, WriteSize, &NumWritten, NULL))
			return false;

		Data = (u8*)Data + WriteSize;
	}
	while(Size > 0);

	return true;
}

static OS_FILE_POS(Win32FilePos)
{
	if(!File->IsValid)
		return false;

	LARGE_INTEGER Pos;

	SetFilePointerEx((HANDLE)File->OsHandle, (LARGE_INTEGER){0}, &Pos, FILE_CURRENT);

	return (usize)Pos.QuadPart;
}

static OS_SET_FILE_POS(Win32SetFilePos)
{
	if(!File->IsValid)
		return false;

	LARGE_INTEGER NewPos = {0};

	NewPos.QuadPart = (LONGLONG)Pos;

	return SetFilePointerEx((HANDLE)File->OsHandle, NewPos, NULL, FILE_BEGIN) != 0;
}

static OS_COPY_FILE(Win32CopyFile)
{
	wchar_t SrcPathBuffer[MAX_PATH];
	wchar_t DstPathBuffer[MAX_PATH];

	if(!AssemblePath(SrcPrefix, SrcPath, SrcPathBuffer, ARRAY_COUNT(SrcPathBuffer)))
		return false;

	if(!AssemblePath(DstPrefix, DstPath, DstPathBuffer, ARRAY_COUNT(DstPathBuffer)))
		return false;

	return CopyFileW(SrcPathBuffer, DstPathBuffer, false) != false;
}

static OS_DELETE_FILE(Win32DeleteFile)
{
	wchar_t PathBuffer[MAX_PATH];

	if(!AssemblePath(Prefix, Path, PathBuffer, ARRAY_COUNT(PathBuffer)))
		return false;

	WIN32_FILE_ATTRIBUTE_DATA Attributes;

	if(GetFileAttributesExW(PathBuffer, GetFileExInfoStandard, &Attributes))
	{
		if((Attributes.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) != 0)
			return RemoveDirectoryW(PathBuffer) != false;

		return DeleteFileW(PathBuffer) != false;
	}

	return false;
}

/*
 * Initialization
 */

static b32 SetupAppSpecificPaths(struct string AppName)
{
	ASSERT(AppName.Length > 0);

	wchar_t AppNameBuffer[64];
	usize   AppNameLength = (usize)MultiByteToWideChar(CP_UTF8, 0, (const char*)AppName.Data, (int)AppName.Length, AppNameBuffer, ARRAY_COUNT(AppNameBuffer) - 1);
	AppNameBuffer[AppNameLength] = '\0';

	HMODULE Shell32 = LoadLibraryW(L"Shell32.dll");

	if(!Shell32)
	{
		DebugLog(OsDebugMessage_Error, STR("Failed to load Shell32.dll"));
		return false;
	}

	typedef HRESULT(WINAPI*sh_get_known_folder_path)(const GUID*, DWORD, HANDLE, wchar_t**);
	sh_get_known_folder_path SHGetKnownFolderPath = (sh_get_known_folder_path)GetProcAddress(Shell32, "SHGetKnownFolderPath");
	typedef void(WINAPI*co_task_mem_free)(void*);
	co_task_mem_free CoTaskMemFree = NULL;
	HMODULE Ole32 = NULL;
	typedef HRESULT(WINAPI*sh_get_folder_pathw)(HWND, int, HANDLE, DWORD, wchar_t*);
	sh_get_folder_pathw SHGetFolderPathW = NULL;

	if(SHGetKnownFolderPath)
	{
		Ole32 = LoadLibraryW(L"Ole32.dll");

		if(!Ole32)
		{
			DebugLog(OsDebugMessage_Error, STR("Failed to load Ole32.dll"));
			return false;
		}

		CoTaskMemFree = (co_task_mem_free)GetProcAddress(Ole32, "CoTaskMemFree");

		if(!CoTaskMemFree)
		{
			DebugLog(OsDebugMessage_Error, STR("CoTaskMemFree not found"));
			return false;
		}
	}
	else
	{
		SHGetFolderPathW = (sh_get_folder_pathw)GetProcAddress(Shell32, "SHGetFolderPathW");

		if(!SHGetFolderPathW)
		{
			DebugLog(OsDebugMessage_Error, STR("SHGetFolderPathW not found"));
			return false;
		}
	}

	// User path
	{
		wchar_t  PathBuffer[MAX_PATH];
		wchar_t* Path;
		usize    PathLength;

		if(SHGetKnownFolderPath)
		{
			const GUID FOLDERID_LocalAppData = {0xF1B32785, 0x6FBA, 0x4FCF, {0x9D, 0x55, 0x7B, 0x8E, 0x7F, 0x15, 0x70, 0x91}};

			if(SHGetKnownFolderPath(&FOLDERID_LocalAppData, 0, NULL, &Path) != 0)
			{
				DebugLog(OsDebugMessage_Error, STR("SHGetKnownFolderPath failed"));
				return false;
			}
		}
		else // Windows XP
		{
			if(SHGetFolderPathW(NULL, 0x1C, NULL, 0, PathBuffer) != 0)
			{
				DebugLog(OsDebugMessage_Error, STR("SHGetFolderPathW failed"));
				return false;
			}

			Path = PathBuffer;
		}

		PathLength = WideStringLength(Path);

		if(PathLength + AppNameLength >= ARRAY_COUNT(g_UserPath) - 2)
		{
			DebugLog(OsDebugMessage_Error, STR("User path too long"));
			return false;
		}

		MemoryCopy(g_UserPath, Path, PathLength * sizeof(wchar_t));

		if(Path[PathLength - 1] != '\\')
			g_UserPath[PathLength++] = '\\';

		MemoryCopy(&g_UserPath[PathLength], AppNameBuffer, AppNameLength * sizeof(wchar_t));
		g_UserPath[PathLength + AppNameLength]     = '\\';
		g_UserPath[PathLength + AppNameLength + 1] = '\0';

		if(Path != PathBuffer)
		{
			ASSERT(CoTaskMemFree);
			CoTaskMemFree(Path);
		}
	}

	// Save path
	{
		wchar_t  PathBuffer[MAX_PATH];
		wchar_t* Path;
		usize    PathLength;

		if(SHGetKnownFolderPath)
		{
			const GUID FOLDERID_SavedGames = {0x4c5c32ff, 0xbb9d, 0x43b0, {0xb5, 0xb4, 0x2d, 0x72, 0xe5, 0x4e, 0xaa, 0xa4}};
			SHGetKnownFolderPath(&FOLDERID_SavedGames, 0, NULL, &Path);
		}
		else // Windows XP
		{
			if(SHGetFolderPathW(NULL, 0x5, NULL, 0, PathBuffer) != 0)
			{
				DebugLog(OsDebugMessage_Error, STR("SHGetFolderPathW failed"));
				return false;
			}

			Path = PathBuffer;
		}

		PathLength = WideStringLength(Path);

		if(PathLength + AppNameLength >= ARRAY_COUNT(g_SavePath) - 2)
		{
			DebugLog(OsDebugMessage_Error, STR("Save path too long"));
			return false;
		}

		MemoryCopy(g_SavePath, Path, PathLength * sizeof(wchar_t));

		if(Path[PathLength - 1] != '\\')
			g_SavePath[PathLength++] = '\\';

		MemoryCopy(&g_SavePath[PathLength], AppNameBuffer, AppNameLength * sizeof(wchar_t));
		g_SavePath[PathLength + AppNameLength]     = '\\';
		g_SavePath[PathLength + AppNameLength + 1] = '\0';

		if(Path != PathBuffer)
		{
			ASSERT(CoTaskMemFree);
			CoTaskMemFree(Path);
		}

		FreeLibrary(Shell32);

		if(Ole32)
			FreeLibrary(Ole32);
	}

	// Temp path
	{
		DWORD PathLength = GetTempPathW(ARRAY_COUNT(g_TempPath), g_TempPath);

		if(PathLength + AppNameLength >= ARRAY_COUNT(g_TempPath) - 2)
		{
			DebugLog(OsDebugMessage_Error, STR("Temp path too long"));
			return false;
		}

		if(g_TempPath[PathLength] != '\\')
			g_TempPath[PathLength] = '\\';

		MemoryCopy(&g_TempPath[PathLength], AppNameBuffer, AppNameLength * sizeof(wchar_t));
		g_TempPath[PathLength + AppNameLength]     = '\\';
		g_TempPath[PathLength + AppNameLength + 1] = '\0';
	}

	return true;
}

static b32 InitializeWin32OsLayer(void)
{
	// Initialize timer

	LARGE_INTEGER Freq;

	QueryPerformanceFrequency(&Freq);
	g_TimerFrequency = (u64)Freq.QuadPart;

	SYSTEM_INFO SystemInfo;
	MEMORYSTATUSEX MemoryStatus;

	MemoryStatus.dwLength = sizeof(MEMORYSTATUSEX);

	GetSystemInfo(&SystemInfo);
	GlobalMemoryStatusEx(&MemoryStatus);

	g_AllocationGranularity = SystemInfo.dwAllocationGranularity;

	// Initialize functions

	g_Win32.ProcessorCount    = SystemInfo.dwNumberOfProcessors;
	g_Win32.PhysicalMemory    = MemoryStatus.ullAvailPhys;
	g_Win32.PageSize          = SystemInfo.dwPageSize;
	g_Win32.CommitMemory      = Win32CommitMemory;
	g_Win32.DecommitMemory    = Win32DecommitMemory;
	g_Win32.Nanoseconds       = Win32Nanoseconds;
	g_Win32.LocalTime         = Win32LocalTime;
	g_Win32.Sleep             = Win32Sleep;
	g_Win32.ConsoleMessage    = Win32ConsoleMessage;
	g_Win32.UserMessage       = Win32UserMessage;
	g_Win32.DebugMessage      = Win32DebugMessage;
	g_Win32.MakeDirectory     = Win32MakeDirectory;
	g_Win32.FindFile          = Win32FindFile;
	g_Win32.FindMatchingFiles = Win32FindMatchingFiles;
	g_Win32.RealPath          = Win32RealPath;
	g_Win32.OpenFile          = Win32OpenFile;
	g_Win32.CloseFile         = Win32CloseFile;
	g_Win32.ReadFile          = Win32ReadFile;
	g_Win32.WriteFile         = Win32WriteFile;
	g_Win32.FilePos           = Win32FilePos;
	g_Win32.SetFilePos        = Win32SetFilePos;
	g_Win32.CopyFile          = Win32CopyFile;
	g_Win32.DeleteFile        = Win32DeleteFile;

	// Initialize base and current working directory

	DWORD ModuleNameLength = GetModuleFileNameW(NULL, g_BasePath, ARRAY_COUNT(g_BasePath));

	if(ModuleNameLength == 0)
		return false;

	for(DWORD i = ModuleNameLength - 1; i > 0; --i)
	{
		if(g_BasePath[i] == '\\')
		{
			g_BasePath[i + 1] = '\0';
			break;
		}
	}

	DWORD CwdLen = GetCurrentDirectoryW(ARRAY_COUNT(g_CurrPath), g_CurrPath);

	if(CwdLen == 0 || CwdLen >= ARRAY_COUNT(g_CurrPath) - 1)
		return false;

	if(g_CurrPath[CwdLen] != '\\')
		g_CurrPath[CwdLen] = '\\';

	SetupAppSpecificPaths(STR("DefaultApp"));

	return true;
}

static void LoadUser32Functions(void)
{
	HMODULE User32 = LoadLibraryW(L"user32.dll");

	if(!User32)
		Win32UserMessage(OsMessage_FatalError, STR("Failed to load user32.dll"));

#define WIN32_FUNC(name, ret, args) \
	name = (ret(WINAPI*)args)GetProcAddress(User32, STRINGIFY(name)); \
	if(!name) \
		Win32UserMessage(OsMessage_FatalError, STR("Required function not found in user32.dll"));
	USER32_FUNCS
#undef WIN32_FUNC

	// Get us keyboard layout to translate all keys to

	HKL UserKeyboardLayout = GetKeyboardLayout(0);

	g_USKeyboardLayout = LoadKeyboardLayoutW(L"00000409", KLF_NOTELLSHELL);

	ActivateKeyboardLayout(UserKeyboardLayout, 0);

	// Init key code mapping

#define MAP_KEY(key, KeyCode) \
		g_KeysByKeyCode[KeyCode] = Key_ ## key;

	MAP_KEY(Escape, VK_ESCAPE)
	MAP_KEY(Backspace, VK_BACK)
	MAP_KEY(Tab, VK_TAB)
	MAP_KEY(Grave, VK_OEM_3)
	MAP_KEY(Minus, VK_OEM_MINUS)
	MAP_KEY(Plus, VK_OEM_PLUS)
	MAP_KEY(LeftBracket, VK_OEM_4)
	MAP_KEY(RightBracket, VK_OEM_6)
	MAP_KEY(Backslash, VK_OEM_5)
	MAP_KEY(Semicolon, VK_OEM_1)
	MAP_KEY(Apostrophe, VK_OEM_7)
	MAP_KEY(Period, VK_OEM_PERIOD)
	MAP_KEY(Comma, VK_OEM_COMMA)
	MAP_KEY(Slash, VK_OEM_2)
	MAP_KEY(NonUsBackslash, VK_OEM_102)
	MAP_KEY(Enter, VK_RETURN)
	MAP_KEY(Space, VK_SPACE)
	MAP_KEY(A, 'A')
	MAP_KEY(B, 'B')
	MAP_KEY(C, 'C')
	MAP_KEY(D, 'D')
	MAP_KEY(E, 'E')
	MAP_KEY(F, 'F')
	MAP_KEY(G, 'G')
	MAP_KEY(H, 'H')
	MAP_KEY(I, 'I')
	MAP_KEY(J, 'J')
	MAP_KEY(K, 'K')
	MAP_KEY(L, 'L')
	MAP_KEY(M, 'M')
	MAP_KEY(N, 'N')
	MAP_KEY(O, 'O')
	MAP_KEY(P, 'P')
	MAP_KEY(Q, 'Q')
	MAP_KEY(R, 'R')
	MAP_KEY(S, 'S')
	MAP_KEY(T, 'T')
	MAP_KEY(U, 'U')
	MAP_KEY(V, 'V')
	MAP_KEY(W, 'W')
	MAP_KEY(X, 'X')
	MAP_KEY(Y, 'Y')
	MAP_KEY(Z, 'Z')
	MAP_KEY(1, '1')
	MAP_KEY(2, '2')
	MAP_KEY(3, '3')
	MAP_KEY(4, '4')
	MAP_KEY(5, '5')
	MAP_KEY(6, '6')
	MAP_KEY(7, '7')
	MAP_KEY(8, '8')
	MAP_KEY(9, '9')
	MAP_KEY(0, '0')
	MAP_KEY(Left, VK_LEFT)
	MAP_KEY(Right, VK_RIGHT)
	MAP_KEY(Up, VK_UP)
	MAP_KEY(Down, VK_DOWN)
	MAP_KEY(CapsLock, VK_CAPITAL)
	MAP_KEY(LeftShift, VK_LSHIFT)
	MAP_KEY(RightShift, VK_RSHIFT)
	MAP_KEY(LeftControl, VK_LCONTROL)
	MAP_KEY(RightControl, VK_RCONTROL)
	MAP_KEY(LeftCommand, VK_LWIN)
	MAP_KEY(RightCommand, VK_RWIN)
	MAP_KEY(LeftAlt, VK_LMENU)
	MAP_KEY(RightAlt, VK_RMENU)
	MAP_KEY(Menu, VK_APPS)
	MAP_KEY(F1, VK_F1)
	MAP_KEY(F2, VK_F2)
	MAP_KEY(F3, VK_F3)
	MAP_KEY(F4, VK_F4)
	MAP_KEY(F5, VK_F5)
	MAP_KEY(F6, VK_F6)
	MAP_KEY(F7, VK_F7)
	MAP_KEY(F8, VK_F8)
	MAP_KEY(F9, VK_F9)
	MAP_KEY(F10, VK_F10)
	MAP_KEY(F11, VK_F11)
	MAP_KEY(F12, VK_F12)
	MAP_KEY(F13, VK_F13)
	MAP_KEY(F14, VK_F14)
	MAP_KEY(F15, VK_F15)
	MAP_KEY(F16, VK_F16)
	MAP_KEY(F17, VK_F17)
	MAP_KEY(F18, VK_F18)
	MAP_KEY(F19, VK_F19)
	MAP_KEY(F20, VK_F20)
	MAP_KEY(F21, VK_F21)
	MAP_KEY(F22, VK_F22)
	MAP_KEY(F23, VK_F23)
	MAP_KEY(F24, VK_F24)
	MAP_KEY(PrintScreen, VK_SNAPSHOT)
	MAP_KEY(ScrollLock, VK_SCROLL)
	MAP_KEY(Pause, VK_PAUSE)
	MAP_KEY(Insert, VK_INSERT)
	MAP_KEY(Delete, VK_DELETE)
	MAP_KEY(Home, VK_HOME)
	MAP_KEY(End, VK_END)
	MAP_KEY(PageUp, VK_PRIOR)
	MAP_KEY(PageDown, VK_NEXT)
	MAP_KEY(NumLock, VK_NUMLOCK)
	//MAP_KEY(NumEquals)
	MAP_KEY(NumDivide, VK_DIVIDE)
	MAP_KEY(NumMultiply, VK_MULTIPLY)
	MAP_KEY(NumSubtract, VK_SUBTRACT)
	MAP_KEY(NumAdd, VK_ADD)
	MAP_KEY(NumEnter, VK_SEPARATOR) // Probably not correct but VK_SEPARATOR is not used and is in a similar physical location
	MAP_KEY(NumDecimal, VK_DECIMAL)
	MAP_KEY(Num0, VK_NUMPAD0)
	MAP_KEY(Num1, VK_NUMPAD1)
	MAP_KEY(Num2, VK_NUMPAD2)
	MAP_KEY(Num3, VK_NUMPAD3)
	MAP_KEY(Num4, VK_NUMPAD4)
	MAP_KEY(Num5, VK_NUMPAD5)
	MAP_KEY(Num6, VK_NUMPAD6)
	MAP_KEY(Num7, VK_NUMPAD7)
	MAP_KEY(Num8, VK_NUMPAD8)
	MAP_KEY(Num9, VK_NUMPAD9)
#undef MAP_KEY
}

struct module_info{
	struct string Name;
	u64           LastModified;
	HMODULE       Handle;
};

static b32 ReloadModule(struct module_info* Module, struct string ModuleNamePrefix)
{
	struct os_file_info FileInfo;

	if(Win32FindFile(OsPathPrefix_Base, STR("tmp.lock"), &FileInfo))
		return false;

	u8 ModulePathBufferData[MAX_PATH * 2];
	struct string_buffer ModulePathBuffer = STR_BUFFER(ModulePathBufferData);
	struct string ModuleFileName = StringConcat(StringConcat(ModuleNamePrefix, Module->Name, &ModulePathBuffer), STR(".dll"), &ModulePathBuffer);
	b32 Loaded = false;

	if(Win32FindFile(OsPathPrefix_Base, ModuleFileName, &FileInfo) && (Module->LastModified != FileInfo.LastModified || !Module->Handle))
	{
		u8 TempFileNameBufferData[32];
		struct string_buffer TempFileNameBuffer = STR_BUFFER(TempFileNameBufferData);
		struct string TempFileName = StringConcat(U64ToString(Win32Nanoseconds(), 10, &TempFileNameBuffer), STR(".dll"), &TempFileNameBuffer);

		struct string ModulePath = PathConcat(STR("Lel/TmpModules/"), TempFileName, &ModulePathBuffer);
		enum_os_path_prefix ModuleDir = OsPathPrefix_Temp;

		Win32MakeDirectory(ModuleDir, PathWithoutFileName(ModulePath));
		if(Win32CopyFile(FileInfo.Prefix, FileInfo.Path, ModuleDir, ModulePath))
		{
			wchar_t DllPathBuffer[MAX_PATH];

			if(AssemblePath(ModuleDir, ModulePath, DllPathBuffer, ARRAY_COUNT(DllPathBuffer)))
			{
				if(Module->Handle)
				{
					DebugLogf(OsDebugMessage_Info, STR("FreeLibrary %1"), ModulePath);
					FreeLibrary(Module->Handle);
				}

				DebugLogfW(OsDebugMessage_Info, STR("LoadLibrary %1"), DllPathBuffer);
				Module->Handle = LoadLibraryW(DllPathBuffer);
				Module->LastModified = FileInfo.LastModified;
				Loaded = Module->Handle != NULL;
			}
		}
		else
		{
			DebugLog(OsDebugMessage_Error, STR("Failed to copy module to temporary location"));
		}
	}

	return Loaded;
}

static b32 ReloadAppModule(struct module_info* AppModule, struct application_interface* Interface)
{
	b32 Reloaded = false;

	if(ReloadModule(AppModule, STR("app_")))
	{
		initialize_application_interface* InitInterface = (initialize_application_interface*)GetProcAddress(AppModule->Handle, "InitializeApplicationInterface");

		if(!InitInterface)
			Win32UserMessage(OsMessage_FatalError, STR("InitializeApplicationInterface entry point not found in app module"));

		InitInterface(Interface);
		Reloaded = true;
	}

	if(!AppModule->Handle)
		Win32UserMessage(OsMessage_FatalError, STR("Failed to load app module"));

	return Reloaded;
}

static b32 ReloadRenderModule(struct module_info* RenderModule, struct render_interface* Renderer)
{
	b32 Reloaded = false;

	if(ReloadModule(RenderModule, STR("render_")))
	{
		initialize_render_interface* InitInterface = (initialize_render_interface*)GetProcAddress(RenderModule->Handle, "InitializeRenderInterface");

		if(!InitInterface)
			Win32UserMessage(OsMessage_FatalError, STR("InitializeRenderInterface entry point not found in render module"));

		InitInterface(Renderer);
		Reloaded = true;
	}

	if(!RenderModule->Handle)
		Win32UserMessage(OsMessage_FatalError, STR("Failed to load render module"));

	return Reloaded;
}

static BOOL WINAPI SignalHandler(DWORD Signal)
{
	UNUSED(Signal);
	g_Interrupted = true;

	return true;
}

static OS_FILE_INFO_CALLBACK(CleanDllsCallback)
{
	UNUSED(UserData);

	if(!Win32DeleteFile(FileInfo->Prefix, FileInfo->Path))
	{
		wchar_t Path[MAX_PATH];

		if(AssemblePath(FileInfo->Prefix, FileInfo->Path, Path, ARRAY_COUNT(Path)))
		{
			HMODULE Handle = GetModuleHandleW(Path);

			if(Handle)
			{
				FreeLibrary(Handle);
				Win32DeleteFile(FileInfo->Prefix, FileInfo->Path);
			}
		}
	}

	return true;
}

// Entry point

static void UpdateAndRenderApplication(struct application_interface* App, struct input_state* Input, struct render_interface* Renderer, b32 ExitForced)
{
	if(ExitForced)
	{
		App->State = AppState_ExitForced;
	}
	else if(g_Interrupted)
	{
		DebugLog(OsDebugMessage_Info, STR("Interrupted"));
		App->State = AppState_ExitRequested;
		g_Interrupted = false;
	}

	RECT WindowRect;
	GetClientRect(g_MainWindow, &WindowRect);

	struct app_display_info Display;
	Display.Width = WindowRect.right - WindowRect.left;
	Display.Height = WindowRect.bottom - WindowRect.top;
	Display.ScaleFactor = 1.0f;

	const b32 SkipRendering = !Renderer->BeginFrame(Renderer, Display.Width, Display.Height, Display.ScaleFactor);

	App->UpdateAndRender(App, Input, &Display, SkipRendering ? NULL : Renderer);

	if(!SkipRendering)
		Renderer->EndFrame(Renderer);

	// UpdateAndRender might change the state back to running but if ExitForced we always want to quit no matter what
	if(ExitForced)
		App->State = AppState_Running;

	InputStateNewFrame(Input);
}

#ifdef NO_CRT
#define NO_DLLMAIN
#include "lel/crt.c"

static void MakeArgv(int* argc, char*** argv)
{
	HMODULE Shell32 = LoadLibraryW(L"Shell32.dll");
	ASSERT(Shell32);

	typedef wchar_t**(WINAPI*command_line_to_argvw)(const wchar_t*, int*);
	command_line_to_argvw CommandLineToArgvW = (command_line_to_argvw)GetProcAddress(Shell32, "CommandLineToArgvW");

	if(CommandLineToArgvW)
	{
		wchar_t** ArgvW = CommandLineToArgvW(GetCommandLineW(), argc);
		SIZE_T Offset = *argc * sizeof(char*);
		SIZE_T AllocSize = Offset + LocalSize(ArgvW);
		void* Buffer = HeapAlloc(GetProcessHeap(), 0, AllocSize);

		*argv = Buffer; // This is never freed so it stays valid until the process exits

		for(int i = 0; i < *argc; ++i)
		{
			(*argv)[i] = (char*)Buffer + Offset;
			Offset += WideCharToMultiByte(CP_UTF8, 0, ArgvW[i], -1, (*argv)[i], (int)AllocSize - (int)Offset, NULL, NULL);
		}

		LocalFree(ArgvW);
	}

	FreeLibrary(Shell32);
}

#if COMPILER_MSVC
int STDCALL mainCRTStartup(void)
{
#elif COMPILER_GCC
int __main(void)
{
#endif
	int argc = 0;
	char** argv = NULL;
	MakeArgv(&argc, &argv);
#else
int main(int argc, char** argv)
{
#endif
	SetConsoleCtrlHandler(SignalHandler, true);

	if(!InitializeWin32OsLayer())
	{
		Win32UserMessage(OsMessage_FatalError, STR("Failed to initialize win32 os layer"));
		return 1;
	}

	struct os_file_info InitCfgFile = {0};
	InitCfgFile.Prefix = OsPathPrefix_Base;
	InitCfgFile.Path   = STR("init.cfg");
	OsReadInitConfig(&g_Win32, &argc, &argv, &InitCfgFile, &g_Config);

	struct application_interface App       = {0};
	struct module_info           AppModule = {.Name = g_Config.App};

	if(!ReloadAppModule(&AppModule, &App))
	{
		Win32UserMessage(OsMessage_FatalError, STR("Failed to load app"));
		return 1;
	}

	if(!SetupAppSpecificPaths(App.AppName))
	{
		Win32UserMessage(OsMessage_FatalError, STR("Failed to set up the application specific paths"));
		return 1;
	}

	DebugLogfW(OsDebugMessage_Info, STR("Base path: %1"), g_BasePath);
	DebugLogfW(OsDebugMessage_Info, STR("User path: %1"), g_UserPath);
	DebugLogfW(OsDebugMessage_Info, STR("Save path: %1"), g_SavePath);
	DebugLogfW(OsDebugMessage_Info, STR("Temp path: %1"), g_TempPath);
	DebugLogfW(OsDebugMessage_Info, STR("Curr path: %1"), g_CurrPath);

	// Read config again from the user directory now that the path is initialized
	InitCfgFile.Prefix = OsPathPrefix_User;
	OsReadInitConfig(&g_Win32, NULL, NULL, &InitCfgFile, &g_Config);

	ASSERT(g_Win32.PhysicalMemory > 0);
#if POINTER_SIZE == 4
	usize MemorySize =
		(usize)MIN((u64)U32_MAX,
		           g_Config.Memory > 0 ? g_Config.Memory : g_Win32.MemoryPhysical);
#else
	usize MemorySize = g_Config.Memory > 0 ? g_Config.Memory : g_Win32.PhysicalMemory;
#endif
	void* Memory = NULL;

	do
	{
		Memory = VirtualAlloc(NULL, MemorySize, MEM_RESERVE, PAGE_READWRITE);

		if(Memory)
			break;

		MemorySize = ALIGN_UP(MemorySize - MemorySize / 4, g_AllocationGranularity);
	}
	while(MemorySize > g_AllocationGranularity);

	if(!Memory)
	{
		Win32UserMessage(OsMessage_FatalError, STR("Failed to reserve memory"));
		return 1;
	}

	struct string           StartupError = {0};
	struct app_startup_info StartupInfo  = {.WindowWidth = 800, .WindowHeight = 600};
	struct app_os_info      OsInfo       = {&g_Win32, argv, (u32)argc, Memory, MemorySize};

	if(!App.Startup(&App, &OsInfo, &StartupInfo, &StartupError))
	{
		Win32UserMessage(OsMessage_FatalError, StartupError.Length > 0 ? StartupError : STR("Failed to initialize app"));
		return 1;
	}

	const usize AppMemorySize = ALIGN_UP(StartupInfo.MemoryBudget, g_Win32.PageSize);

	if(AppMemorySize > MemorySize)
	{
		Win32UserMessage(OsMessage_FatalError, STR("Application requested more than the available memory"));
		return 1;
	}

	if(StartupInfo.AppType == App_GUI)
	{
#if !DEBUG
		FreeConsole();
#endif
		LoadUser32Functions();

		struct input_state      Input        = {0};
		struct render_interface Renderer     = {0};
		struct module_info      RenderModule = {.Name = g_Config.Renderer};
		struct window_user_data WindowData   = {.App = &App, .Input = &Input, .Renderer = &Renderer};

		g_MainWindow = CreateWindow(
			StartupInfo.WindowTitle.Length > 0 ? StartupInfo.WindowTitle : App.AppName,
			StartupInfo.WindowWidth,
			StartupInfo.WindowHeight,
			&WindowData);

		ReloadRenderModule(&RenderModule, &Renderer);

		const usize RendererMemorySize = MemorySize - AppMemorySize;
		void*       MemoryRenderer     = (u8*)Memory + AppMemorySize;

		StartupError = (struct string){0};

		if(!Renderer.Initialize(&Renderer, g_MainWindow, MemoryRenderer, RendererMemorySize, &g_Win32, &StartupError))
		{
			Win32UserMessage(OsMessage_FatalError, StartupError.Length > 0 ? StartupError : STR("Failed to initialize renderer"));
			return 1;
		}

		DebugLog(OsDebugMessage_Info, STR("Entering main loop"));

		while(App.State == AppState_Running)
		{
			App.WasReloaded      = ReloadAppModule(&AppModule, &App);
			Renderer.WasReloaded = ReloadRenderModule(&RenderModule, &Renderer);

			MSG Msg;
			b32 ExitForced = false;

			while(PeekMessageW(&Msg, NULL, 0, 0, PM_REMOVE))
			{
				TranslateMessage(&Msg);
				DispatchMessageW(&Msg);

				if(Msg.message == WM_QUIT){ // Cannot recover from WM_QUIT
					ExitForced = true;
					App.State = AppState_ExitForced;
				}
			}

			UpdateAndRenderApplication(&App, &Input, &Renderer, ExitForced);

			if(ExitForced)
				break;
		}

		DebugLog(OsDebugMessage_Info, STR("Exiting main loop"));
		Renderer.Shutdown(&Renderer);
		DestroyWindow(g_MainWindow);
	}

	DebugLog(OsDebugMessage_Info, STR("Shutting down"));
	App.Shutdown(&App);

	// Clean temporary dlls
	Win32FindMatchingFiles(OsPathPrefix_Temp, STR("Lel/TmpModules/"), STR("*.dll"), CleanDllsCallback, NULL);
	ExitProcess((UINT)App.ExitCode);
}

#ifdef STATIC_BUILD
#include "lel/build.c"
#else
#include "lel/os.c"
#include "lel/input.c"
#include "lel/string.c"
#endif

// Force use of dedicated gpu
EXPORT DWORD NvOptimusEnablement = 1;
EXPORT DWORD AmdPowerXpressRequestHighPerformance = 1;
