#include "lel/input.h"
#include "lel/win32.h"
#include "lel/memory.h"
#include "lel/render.h"
#include "lel/string.h"
#include "lel/application.h"
#include "lel/os.h"

// Globals

static OsInterface       g_Win32;
static OsInitConfig      g_Config;

static usize             g_AllocationGranularity;

static wchar_t           g_BasePath[MAX_PATH];
static wchar_t           g_UserPath[MAX_PATH];
static wchar_t           g_SavePath[MAX_PATH];
static wchar_t           g_TempPath[MAX_PATH];
static wchar_t           g_CurrPath[MAX_PATH];

static HKL               g_USKeyboardLayout;
static KeyboardKey       g_KeysByKeyCode[256]; // Mapping between windows key codes and KeyboardKey

static u64               g_TimerFrequency;

static HWND              g_MainWindow;

static b32               g_Interrupted;

#define WIN32_FUNC(name, ret, args) static ret(WINAPI*name)args;
USER32_FUNCS
#undef WIN32_FUNC

// Helpers

static void DebugLog(OsDebugMessageType type, String message)
{
	UNUSED(type);

	if(message.len > 0)
	{
		if(message.data[message.len] == '\0')
		{
			OutputDebugStringA((const char*)message.data);
		}
		else
		{
			char buffer[2048];
			const usize len = MIN(sizeof(buffer), message.len) - 1;

			MemoryCopy(buffer, message.data, len);
			buffer[len] = '\0';
			OutputDebugStringA(buffer);
		}
	}

	OutputDebugStringA("\n");
}

static void DebugLogf(OsDebugMessageType type, String fmt, String arg)
{
	u8           bufferData[2048] = {0};
	StringBuffer buffer = STR_BUFFER(bufferData);
	DebugLog(type, StringFormat1(&buffer, fmt, arg));
}

static void DebugLogfW(OsDebugMessageType type, String fmt, const wchar_t* arg)
{
	u8        buffer[2048] = {0};
	const int len = WideCharToMultiByte(CP_UTF8, 0, arg, -1, (char*)buffer, (int)ARRAY_COUNT(buffer), NULL, NULL);

	if(len > 0)
		DebugLogf(type, fmt, MakeString(buffer, (usize)len));
}

typedef struct WindowUserData{
	ApplicationInterface* app;
	InputState*           input;
	RenderInterface*      renderer;
	b32                   wasMaximized;
	RECT                  rect;
	wchar_t               lowSurrogate;
} WindowUserData;

static b32 ConvertToWindowsPath(String path, wchar_t* buffer, DWORD bufferSize)
{
	if(path.len == 0)
	{
		*buffer = '\0';
		return true;
	}
	else if(path.len >= bufferSize)
	{
		DebugLog(OsDebugMessage_Error, STR("ConvertToWindowsPath: Buffer size not large enough"));
		return false;
	}

	const int pathLen = MultiByteToWideChar(CP_UTF8, 0, (const char*)path.data, (int)path.len, buffer, bufferSize);

	if(pathLen)
	{
		buffer[pathLen] = '\0';

		for(wchar_t* c = buffer; *c; ++c)
		{
			if(*c == '/')
				*c = '\\';
		}

		return true;
	}

	DebugLog(OsDebugMessage_Error, STR("ConvertToWindowsPath: MultiByteToWideChar failed"));

	return false;
}

static DWORD WideStringLength(const wchar_t* str)
{
	DWORD result = 0;

	while(*(str++))
		++result;

	return result;
}

static b32 AssemblePath(OsPathPrefix prefix, String path, wchar_t* buffer, DWORD bufferSize)
{
	if(prefix != OsPathPrefix_None && !OsIsSafeRelativePath(path))
	{
		ASSERT(!"Unsafe relative path");
		DebugLogf(OsDebugMessage_Error, STR("Unsafe relative path: "), path);
		return false;
	}

	const wchar_t* basePath;

	switch(prefix)
	{
	case OsPathPrefix_None:
		basePath = L"";
		break;
	case OsPathPrefix_Base:
		basePath = g_BasePath;
		break;
	case OsPathPrefix_User:
		basePath = g_UserPath;
		break;
	case OsPathPrefix_Save:
		basePath = g_SavePath;
		break;
	case OsPathPrefix_Temp:
		basePath = g_TempPath;
		break;
	case OsPathPrefix_Curr:
		basePath = g_CurrPath;
		break;
	default:
		ASSERT(!"Invalid path prefix");
		return false;
	}

	DWORD len = (DWORD)WideStringLength(basePath);

	if(bufferSize <= len)
	{
		DebugLog(OsDebugMessage_Error, STR("AssemblePath: Buffer not large enough"));
		return false;
	}

	MemoryCopy(buffer, basePath, len * sizeof(wchar_t));
	buffer[len] = '\0';

	if(!ConvertToWindowsPath(path, buffer + len, bufferSize - len))
		return false;

	return true;
}

/*
 * Windowing
 */

static void SetWindowUserData(HWND window, WindowUserData* userData)
{
	SetWindowLongPtrW(window, GWLP_USERDATA, (LONG_PTR)userData);
	SetWindowPos(window, NULL, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOOWNERZORDER | SWP_NOREDRAW | SWP_NOSIZE);
}

static WindowUserData* GetWindowUserData(HWND window)
{
	return (WindowUserData*)GetWindowLongPtrW(window, GWLP_USERDATA);
}

static void UpdateAndRenderApplication(ApplicationInterface* app, InputState* input, RenderInterface* renderer, b32 exitForced);

static WINDOW_PROC(WindowProc)
{
	WindowUserData* windowData = GetWindowUserData(hWnd);

	if(!windowData) // This is NULL at startup
		return DefWindowProcW(hWnd, Msg, wParam, lParam);

	ApplicationInterface* app   = windowData->app;
	InputState*           input = windowData->input;

	switch(Msg)
	{
	case WM_INPUT:
		if(app && input)
		{
			RAWINPUT rawInput;
			UINT rawInputSize = sizeof(rawInput);

			if(GET_RAWINPUT_CODE_WPARAM(wParam) != RIM_INPUT)
				return 0;

			if(GetRawInputData((HRAWINPUT)(lParam), RID_INPUT, &rawInput, &rawInputSize, sizeof(RAWINPUTHEADER)) != (UINT)-1)
			{
				if(rawInput.header.dwType == RIM_TYPEKEYBOARD)
				{
					const RAWKEYBOARD* keyboard = &rawInput.data.keyboard;
					UINT scanCode = keyboard->MakeCode;
					UINT keyCode  = keyboard->VKey;
					BOOL isExtendedKey = (keyboard->Flags & RI_KEY_E0) != 0;

					if(keyCode == 0xFF)
					{
						DefWindowProcW(hWnd, Msg, wParam, lParam);
						return 0;
					}

					if((keyboard->Flags & RI_KEY_E1) != 0)
					{
						if(keyCode == VK_PAUSE)
							scanCode = 0x45;
						else
							scanCode = MapVirtualKeyW(keyCode, MAPVK_VK_TO_VSC);
					}

					if(keyCode == VK_SHIFT){ // Differentiate between left and right shift
						keyCode = MapVirtualKeyW(scanCode, MAPVK_VSC_TO_VK_EX);
					}
					else if(isExtendedKey){ // Extended key: take the other version of the key on the right side of the keyboard
						switch(keyCode)
						{
						case VK_CONTROL: keyCode = VK_RCONTROL;  break;
						case VK_MENU:    keyCode = VK_RMENU;     break;
						case VK_RETURN:  keyCode = VK_SEPARATOR; break;
						default:
							break;
						}
					}
					else // Non-extended key: translate to vk on standard us layout using the scan code
					{
						switch(keyCode)
						{
						case VK_CONTROL: keyCode = VK_LCONTROL; break;
						case VK_MENU:    keyCode = VK_LMENU;    break;
						case VK_LEFT:    keyCode = VK_NUMPAD4;  break;
						case VK_RIGHT:   keyCode = VK_NUMPAD6;  break;
						case VK_UP:      keyCode = VK_NUMPAD8;  break;
						case VK_DOWN:    keyCode = VK_NUMPAD2;  break;
						case VK_CLEAR:   keyCode = VK_NUMPAD5;  break;
						case VK_INSERT:  keyCode = VK_NUMPAD0;  break;
						case VK_DELETE:  keyCode = VK_DECIMAL;  break;
						case VK_HOME:    keyCode = VK_NUMPAD7;  break;
						case VK_END:     keyCode = VK_NUMPAD1;  break;
						case VK_PRIOR:   keyCode = VK_NUMPAD9;  break;
						case VK_NEXT:    keyCode = VK_NUMPAD3;  break;
						default:
							// Map key code to US layout
							if((keyCode >= 'A' && keyCode <= 'Z') ||
							   (keyCode >= '0' && keyCode <= '9') ||
							   (keyCode >= VK_OEM_1 && keyCode <= VK_OEM_3) ||
							   (keyCode >= VK_OEM_4 && keyCode <= VK_OEM_8))
							   {
								UINT k = MapVirtualKeyExW(scanCode, MAPVK_VSC_TO_VK, g_USKeyboardLayout);

								if(k != 0)
									keyCode = k;
							}
						}
					}

					if(keyCode < ARRAY_COUNT(g_KeysByKeyCode))
					{
						ButtonState* state = &input->keyboard.keys[g_KeysByKeyCode[keyCode]];

						state->isPressed = (keyboard->Flags & RI_KEY_BREAK) == 0;
						++state->transitionCount;
					}
				}
				else if(rawInput.header.dwType == RIM_TYPEMOUSE)
				{
					const RAWMOUSE* mouse = &rawInput.data.mouse;

					// Buttons

					if(mouse->usButtonFlags)
					{
						if(mouse->usButtonFlags & RI_MOUSE_LEFT_BUTTON_DOWN)
						{
							input->mouse.buttons[MouseButton_Left].isPressed = true;
							++input->mouse.buttons[MouseButton_Left].transitionCount;
						}
						else if(mouse->usButtonFlags & RI_MOUSE_LEFT_BUTTON_UP)
						{
							input->mouse.buttons[MouseButton_Left].isPressed = false;
							++input->mouse.buttons[MouseButton_Left].transitionCount;
						}

						if(mouse->usButtonFlags & RI_MOUSE_RIGHT_BUTTON_DOWN)
						{
							input->mouse.buttons[MouseButton_Right].isPressed = true;
							++input->mouse.buttons[MouseButton_Right].transitionCount;
						}
						else if(mouse->usButtonFlags & RI_MOUSE_RIGHT_BUTTON_UP)
						{
							input->mouse.buttons[MouseButton_Right].isPressed = false;
							++input->mouse.buttons[MouseButton_Right].transitionCount;
						}

						if(mouse->usButtonFlags & RI_MOUSE_MIDDLE_BUTTON_DOWN)
						{
							input->mouse.buttons[MouseButton_Middle].isPressed = true;
							++input->mouse.buttons[MouseButton_Middle].transitionCount;
						}
						else if(mouse->usButtonFlags & RI_MOUSE_MIDDLE_BUTTON_UP)
						{
							input->mouse.buttons[MouseButton_Middle].isPressed = false;
							++input->mouse.buttons[MouseButton_Middle].transitionCount;
						}

						if(mouse->usButtonFlags & RI_MOUSE_BUTTON_4_DOWN)
						{
							input->mouse.buttons[MouseButton_Extra1].isPressed = true;
							++input->mouse.buttons[MouseButton_Extra1].transitionCount;
						}
						else if(mouse->usButtonFlags & RI_MOUSE_BUTTON_4_UP)
						{
							input->mouse.buttons[MouseButton_Extra1].isPressed = false;
							++input->mouse.buttons[MouseButton_Extra1].transitionCount;
						}

						if(mouse->usButtonFlags & RI_MOUSE_BUTTON_5_DOWN)
						{
							input->mouse.buttons[MouseButton_Extra2].isPressed = true;
							++input->mouse.buttons[MouseButton_Extra2].transitionCount;
						}
						else if(mouse->usButtonFlags & RI_MOUSE_BUTTON_5_UP)
						{
							input->mouse.buttons[MouseButton_Extra2].isPressed = false;
							++input->mouse.buttons[MouseButton_Extra2].transitionCount;
						}

						// Wheel

						if(mouse->usButtonFlags & RI_MOUSE_WHEEL)
							input->mouse.verticalScroll += (f32)(SHORT)mouse->usButtonData / (f32)WHEEL_DELTA;
					}

					// Movement

					if((mouse->usFlags & MOUSE_MOVE_ABSOLUTE) == MOUSE_MOVE_ABSOLUTE)
					{
						b32 isVirtualDesktop = (mouse->usFlags & MOUSE_VIRTUAL_DESKTOP) == MOUSE_VIRTUAL_DESKTOP;
						int width  = GetSystemMetrics(isVirtualDesktop ? SM_CXVIRTUALSCREEN : SM_CXSCREEN);
						int height = GetSystemMetrics(isVirtualDesktop ? SM_CYVIRTUALSCREEN : SM_CYSCREEN);
						f32 x = ((f32)mouse->lLastX / 65535.0f) * (f32)width;
						f32 y = ((f32)mouse->lLastY / 65535.0f) * (f32)height;

						static f32 prevX = -1.0f;
						static f32 prevY = -1.0f;

						if(prevX >= 0.0f){ // Prevent initial high relative movement
							input->mouse.relXPos += x - prevX;
							input->mouse.relYPos += y - prevY;
						}

						prevX = x;
						prevY = y;
					}
					else if(mouse->lLastX != 0 || mouse->lLastY != 0)
					{
						input->mouse.relXPos += (f32)mouse->lLastX;
						input->mouse.relYPos += (f32)mouse->lLastY;
					}
				}
			}

			DefWindowProcW(hWnd, Msg, wParam, lParam);
		}

		return 0;
	case WM_MOUSEMOVE:
		if(app && input)
		{
			input->mouse.xPos = MAX(GET_X_LPARAM(lParam), 0);
			input->mouse.yPos = MAX(GET_Y_LPARAM(lParam), 0);
		}

		return 0;
	case WM_CHAR:
	case WM_SYSCHAR:
		{
			u32     codepoint;
			wchar_t inputChar = LOWORD(wParam);

			if(IS_LOW_SURROGATE(inputChar))
			{
				windowData->lowSurrogate = inputChar;
				codepoint = 0;
			}
			else if(IS_HIGH_SURROGATE(inputChar))
			{
				windowData->lowSurrogate = 0;
				codepoint = ((windowData->lowSurrogate & 0x3FF) | (inputChar & 0x3FF)) + 0x10000;
			}
			else
			{
				windowData->lowSurrogate = 0;
				codepoint = inputChar;
			}

			if(codepoint != 0 && input->keyboard.charCount < MAX_INPUT_CHARS)
			{
				u32 modifiers = 0;

				if(input->keyboard.keys[Key_LeftShift].isPressed || input->keyboard.keys[Key_RightShift].isPressed)
					modifiers |= KeyModifier_Shift;

				if(input->keyboard.keys[Key_LeftControl].isPressed || input->keyboard.keys[Key_RightControl].isPressed)
					modifiers |= KeyModifier_Control;

				if(input->keyboard.keys[Key_LeftAlt].isPressed || input->keyboard.keys[Key_RightAlt].isPressed)
					modifiers |= KeyModifier_Alt;

				if(input->keyboard.keys[Key_LeftCommand].isPressed || input->keyboard.keys[Key_RightCommand].isPressed)
					modifiers |= KeyModifier_Command;

				// ctrl + alpha key will not produce a character but a control code from 1 to 26.
				// Catch that and convert them back to the actual characters that are expected.
				// TODO: This might not work on non-English keyboards (but does it even matter?)
				if(codepoint < 26 && (modifiers & KeyModifier_Control))
				{
					if(modifiers & KeyModifier_Shift)
						codepoint += 'A' - 1;
					else
						codepoint += 'a' - 1;
				}

				input->keyboard.chars[input->keyboard.charCount].codepoint = codepoint;
				input->keyboard.chars[input->keyboard.charCount].modifiers  = modifiers;
				++input->keyboard.charCount;
			}
		}

		return 0;
	case WM_PAINT:
		/* UpdateAndRenderApplication(windowData->app, windowData->input, windowData->renderer, false); */
		break;
	case WM_ACTIVATEAPP:
		if(wParam){ // Gained focus
			app->onEvent(windowData->app, AppEvent_GainedFocus);

			/* ApplicationWindowState mode = RendererGetFullscreenMode(windowData->renderer); */

			/* if(mode != windowData->FullscreenMode){ */
			/* 	if(windowData->wasMaximized){ // Only restore window if it was manually maximized when focus was lost */
			/* 		SetWindowPos(hWnd, NULL, windowData->rect.left, windowData->rect.top, 0, 0, SWP_NOSIZE); // Restore position */
			/* 		ShowWindow(hWnd, SW_RESTORE); */
			/* 	} */

			/* 	RendererSetFullscreenMode(windowData->renderer, windowData->FullscreenMode); */
			/* } */
		}
		else // Lost focus
		{
			app->onEvent(windowData->app, AppEvent_LostFocus);

			/* ApplicationWindowState mode = RendererGetFullscreenMode(windowData->renderer); */

			/* if(mode == Fullscreen_Exclusive) */
			/* 	RendererSetFullscreenMode(windowData->renderer, Fullscreen_None); */

			/* // Lost focus while in exclusive fullscreen so maximize the window */
			/* if(!IsZoomed(hWnd) && mode == Fullscreen_Exclusive){ */
			/* 	GetWindowRect(hWnd, &windowData->rect); */
			/* 	SetWindowPos(hWnd, NULL, 0, 0, 0, 0, SWP_NOSIZE); // Move window to screen corner to reduce visual flicker */
			/* 	ShowWindow(hWnd, SW_SHOWMAXIMIZED); */
			/* 	windowData->wasMaximized = true; */
			/* }else{ */
			/* 	windowData->wasMaximized = false; */
			/* } */
		}

		return 0;
	case WM_GETMINMAXINFO:
		{
			MINMAXINFO* minMaxInfo = (MINMAXINFO*)lParam;
			minMaxInfo->ptMinTrackSize.x = 256;
			minMaxInfo->ptMinTrackSize.y = 256;
		}

		return 0;
	case WM_CLOSE:
		app->state = AppState_ExitRequested;
		return 0;
	case WM_DESTROY:
		return 0;
	}

	return DefWindowProcW(hWnd, Msg, wParam, lParam);
}

#define MAIN_WINDOWCLASS_NAME L"LelMainWindow"

static HWND CreateMainWindow(String title, u32 width, u32 height, WindowUserData* userData)
{
	static b32 windowClassRegistered = false;

	if(!windowClassRegistered)
	{
		// Register main window class
		WNDCLASSEXW windowClass;
		HINSTANCE executableInstance = GetModuleHandleW(NULL);

		windowClass.cbSize        = sizeof(windowClass);
		windowClass.style         = CS_OWNDC | CS_HREDRAW | CS_VREDRAW;
		windowClass.lpfnWndProc   = WindowProc;
		windowClass.cbClsExtra    = 0;
		windowClass.cbWndExtra    = 0;
		windowClass.hInstance     = executableInstance;
		windowClass.hIcon         = (HICON)(LoadImageW(executableInstance, L"Lel", IMAGE_ICON, 0, 0, LR_SHARED));
		windowClass.hCursor       = NULL;
		windowClass.hbrBackground = NULL;
		windowClass.lpszMenuName  = NULL;
		windowClass.lpszClassName = MAIN_WINDOWCLASS_NAME;
		windowClass.hIconSm       = NULL;

		if(!RegisterClassExW(&windowClass))
			return NULL;

		windowClassRegistered = true;
	}

	wchar_t titleW[256];
	int titleLen = MultiByteToWideChar(CP_UTF8, 0, (const char*)title.data, (int)MIN(title.len, ARRAY_COUNT(titleW) - 1), titleW, ARRAY_COUNT(titleW));

	titleW[titleLen] = '\0';

	HWND window = CreateWindowExW(0, // DEBUG ? WS_EX_TOPMOST : 0,
	                              MAIN_WINDOWCLASS_NAME,
	                              titleW,
	                              WS_OVERLAPPEDWINDOW,
	                              CW_USEDEFAULT,
	                              CW_USEDEFAULT,
	                              (int)width,
	                              (int)height,
	                              NULL,
	                              NULL,
	                              GetModuleHandleW(NULL),
	                              NULL);

	if(!window)
		return NULL;

	ShowWindow(window, SW_SHOWNORMAL); // NOTE: Initial call to ShowWindow ignores the second parameter
	SetWindowUserData(window, userData);

	// Register raw input

	RAWINPUTDEVICE rawInput[2];

	rawInput[0].usUsagePage = HID_USAGE_PAGE_GENERIC;
	rawInput[0].usUsage     = HID_USAGE_GENERIC_KEYBOARD;
	rawInput[0].dwFlags     = 0;
	rawInput[0].hwndTarget  = window;

	rawInput[1].usUsagePage = HID_USAGE_PAGE_GENERIC;
	rawInput[1].usUsage     = HID_USAGE_GENERIC_MOUSE;
	rawInput[1].dwFlags     = 0;
	rawInput[1].hwndTarget  = window;

	RegisterRawInputDevices(rawInput, ARRAY_COUNT(rawInput), sizeof(RAWINPUTDEVICE));

	return window;
}

/*
 * Win32 os interface
 */

static OS_COMMIT_MEMORY(Win32CommitMemory)
{
	void* memoryPageAligned = (void*)ALIGN_DOWN((uptr)memory, g_Win32.pageSize);
	usize alignmentOffset   = (uptr)memory - (uptr)memoryPageAligned;
	usize pageAlignedSize   = ALIGN_UP(size + alignmentOffset, g_Win32.pageSize);
	return VirtualAlloc(memoryPageAligned, pageAlignedSize, MEM_COMMIT, PAGE_READWRITE) != NULL;
}

static OS_DECOMMIT_MEMORY(Win32DecommitMemory)
{
	void* memoryPageAligned = (void*)ALIGN_DOWN((uptr)memory, g_Win32.pageSize);
	usize alignmentOffset   = (uptr)memory - (uptr)memoryPageAligned;
	usize pageAlignedSize   = ALIGN_UP(size + alignmentOffset, g_Win32.pageSize);
	VirtualFree(memoryPageAligned, pageAlignedSize, MEM_DECOMMIT);
}

static OS_NANOSECONDS(Win32Nanoseconds)
{
	LARGE_INTEGER count;
	QueryPerformanceCounter(&count);
	return (u64)count.QuadPart * 1000000000ULL / g_TimerFrequency;
}

static OS_TIME(Win32LocalTime)
{
	SYSTEMTIME systemTime;

	GetLocalTime(&systemTime);

	dateTime->year        = (u16)systemTime.wYear;
	dateTime->millisecond = (u16)systemTime.wMilliseconds;
	dateTime->second      = (u8)systemTime.wSecond;
	dateTime->minute      = (u8)systemTime.wMinute;
	dateTime->hour        = (u8)systemTime.wHour;
	dateTime->day         = (u8)systemTime.wDay;
	dateTime->month       = (u8)systemTime.wMonth;
	dateTime->dayOfWeek   = (u8)systemTime.wDayOfWeek + 1;
}

static OS_SLEEP(Win32Sleep)
{
	Sleep(milliseconds);
}

static OS_CONSOLE_MESSAGE(Win32ConsoleMessage)
{
	const HANDLE outHandle = GetStdHandle(type == OsConsole_Stdout ? STD_OUTPUT_HANDLE : STD_ERROR_HANDLE);
	DWORD mode;
	const BOOL redirectedToFile = !GetConsoleMode(outHandle, &mode);

	if(redirectedToFile)
	{
		WriteFile(outHandle, message.data, (DWORD)message.len, NULL, NULL);
	}
	else
	{
		wchar_t msgW[4096];
		const usize bufferSize = ARRAY_COUNT(msgW);

		while(message.len > 0)
		{
			usize tempLen = MIN(message.len, bufferSize);

			// Make sure the buffer does not end with a partial utf8 character
			if((message.data[tempLen - 1] & 0xC0) == 0x80 || Utf8CharSize(message.data[tempLen - 1]) > 1)
			{
				while(tempLen > 0 && (message.data[tempLen] & 0xC0) == 0x80)
					--tempLen;
			}

			const int msgLen = MultiByteToWideChar(CP_UTF8, 0, (const char*)message.data, (int)message.len, msgW, ARRAY_COUNT(msgW));

			if(msgLen > 0)
				WriteConsoleW(outHandle, msgW, msgLen, NULL, NULL);

			message.len  -= tempLen;
			message.data += tempLen;
		}
	}
}

static OS_USER_MESSAGE(Win32UserMessage)
{
	{
		OsDebugMessageType debugMessageType;

		switch(type)
		{
		case OsMessage_Warning:
			debugMessageType = OsDebugMessage_Warning;
			break;
		case OsMessage_Error:
		case OsMessage_FatalError:
			debugMessageType = OsDebugMessage_Error;
			break;
		default:
			debugMessageType = OsDebugMessage_Info;
		}

		DebugLog(debugMessageType, message);
	}

	wchar_t msgW[1024];
	int msgLen = MultiByteToWideChar(CP_UTF8, 0, (const char*)message.data, (int)message.len, msgW, ARRAY_COUNT(msgW) - 1);

	msgW[msgLen] = '\0';

	if(MessageBoxW)
	{
		UINT messageBoxType = MB_OK;

		switch(type)
		{
		case OsMessage_Warning:
			messageBoxType |= MB_ICONWARNING;
			break;
		case OsMessage_Error:
		case OsMessage_FatalError:
			messageBoxType |= MB_ICONERROR;
			break;
		default:
			messageBoxType |= MB_ICONINFORMATION;
		}

		const wchar_t* msgTypeStr[] = {
			L"Info",
			L"Warning",
			L"Error",
			L"Fatal Error"
		};

		MessageBoxW(NULL, msgW, msgTypeStr[type], messageBoxType);
	}
	else
	{
		const String msgTypeStr[] = {
			CSTR("Info"),
			CSTR("Warning"),
			CSTR("Error"),
			CSTR("Fatal Error")
		};

		OsConsoleOut out = type >= OsMessage_Warning ? OsConsole_Stderr : OsConsole_Stdout;
		Win32ConsoleMessage(out, msgTypeStr[type]);
		Win32ConsoleMessage(out, STR(": "));
		Win32ConsoleMessage(out, message);
		Win32ConsoleMessage(out, STR("\n"));
	}

	if(type == OsMessage_FatalError)
		ExitProcess(1);
}

static OS_DEBUG_MESSAGE(Win32DebugMessage)
{
	DebugLog(type, message);
}

static OS_MAKE_DIRECTORY(Win32MakeDirectory)
{
	wchar_t pathBuffer[MAX_PATH];

	if(AssemblePath(prefix, path, pathBuffer, ARRAY_COUNT(pathBuffer)))
	{
		for(wchar_t* p = pathBuffer; *p; ++p)
		{
			while(*p && *p != '/' && *p != '\\')
				++p;

			wchar_t curr = *p;

			*p = '\0';

			DWORD attributes = GetFileAttributesW(pathBuffer);

			if(attributes == INVALID_FILE_ATTRIBUTES || (attributes & FILE_ATTRIBUTE_DIRECTORY) == 0)
			{
				if(!CreateDirectoryW(pathBuffer, NULL))
					return false;
			}

			*p = curr;
		}
	}

	return true;
}

static OS_FIND_FILE(Win32FindFile)
{
	wchar_t pathBuffer[MAX_PATH];

	if(!AssemblePath(prefix, path, pathBuffer, ARRAY_COUNT(pathBuffer)))
		return false;

	WIN32_FILE_ATTRIBUTE_DATA attributes;

	if(!GetFileAttributesExW(pathBuffer, GetFileExInfoStandard, &attributes))
		return false;

	out->prefix       = prefix;
	out->path         = path;
	out->flags        = (attributes.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) ? FileInfo_Directory : 0;
	out->size         = ((u64)attributes.nFileSizeHigh << 32) | attributes.nFileSizeLow;
	out->lastModified = ((u64)attributes.ftLastWriteTime.dwHighDateTime << 32) | attributes.ftLastWriteTime.dwLowDateTime;

	return true;
}

static OS_FIND_MATCHING_FILES(Win32FindMatchingFiles)
{
	wchar_t tempPath[MAX_PATH];

	if(!AssemblePath(prefix, path, tempPath, ARRAY_COUNT(tempPath)))
		return;

	DWORD dirPathLen = WideStringLength(tempPath);

	if(tempPath[dirPathLen] != '\\')
	{
		if(dirPathLen + 2 >= ARRAY_COUNT(tempPath))
			return;

		tempPath[dirPathLen++] = '\\';
		tempPath[dirPathLen]   = '\0';
	}

	if(!ConvertToWindowsPath(pattern, tempPath + dirPathLen, ARRAY_COUNT(tempPath) - dirPathLen))
		return;

	WIN32_FIND_DATAW findData;
	HANDLE findHandle = FindFirstFileW(tempPath, &findData);

	if(findHandle != INVALID_HANDLE_VALUE)
	{
		u8           filePathBufferData[MAX_PATH];
		StringBuffer filePathBuffer = STR_BUFFER(filePathBufferData);
		String       basePath       = PathConcat(path, STR(""), &filePathBuffer);

		do
		{
			if((findData.cFileName[0] == '.' && findData.cFileName[1] == '\0') || (findData.cFileName[0] == '.' && findData.cFileName[1] == '.' && findData.cFileName[2] == '\0'))
				continue;

			if(!WideCharToMultiByte(CP_UTF8, 0, findData.cFileName, -1, (char*)filePathBufferData + basePath.len, (int)(ARRAY_COUNT(filePathBufferData) - basePath.len), NULL, NULL))
				continue;

			OsFileInfo fileInfo;
			fileInfo.prefix       = prefix;
			fileInfo.path         = MakeString(basePath.data, basePath.len + CStringLength((const char*)basePath.data + basePath.len));
			fileInfo.flags        = (findData.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) ? FileInfo_Directory : 0;
			fileInfo.size         = ((u64)findData.nFileSizeHigh << 32) | findData.nFileSizeLow;
			fileInfo.lastModified = ((u64)findData.ftLastWriteTime.dwHighDateTime << 32) | findData.ftLastWriteTime.dwLowDateTime;

			if(!callback(&fileInfo, userData))
				break;
		}
		while(FindNextFileW(findHandle, &findData));

		FindClose(findHandle);
	}
}

static OS_REAL_PATH(Win32RealPath)
{
	wchar_t tempPath[MAX_PATH];
	String  result = {0};

	if(prefix == OsPathPrefix_None || OsIsSafeRelativePath(path))
	{
		if(AssemblePath(prefix, path, tempPath, ARRAY_COUNT(tempPath)))
		{
			wchar_t realPath[MAX_PATH];

			if(GetFullPathNameW(tempPath, ARRAY_COUNT(realPath), realPath, NULL))
			{
				u8*  data = buffer->data + buffer->used;
				int  len  = WideCharToMultiByte(CP_UTF8, 0, realPath, (int)WideStringLength(realPath), (char*)data, (int)MIN(buffer->size - buffer->used, I32_MAX), NULL, NULL);

				if(len > 0)
					result = MakeString(data, len);
			}
		}
	}

	return result;
}

static OS_OPEN_FILE(Win32OpenFile)
{
	wchar_t      pathBuffer[MAX_PATH];
	OsFileHandle file = {0};

	if(AssemblePath(prefix, path, pathBuffer, ARRAY_COUNT(pathBuffer)))
	{
		DWORD access;
		DWORD create;

		if(mode == OsFile_Read)
		{
			access = GENERIC_READ;
			create = OPEN_EXISTING;
		}
		else
		{
			access = GENERIC_WRITE;
			create = CREATE_ALWAYS;
		}

		HANDLE fileHandle = CreateFileW(pathBuffer, access, FILE_SHARE_READ, NULL, create, FILE_ATTRIBUTE_NORMAL, NULL);

		if(fileHandle != INVALID_HANDLE_VALUE)
		{
			if(mode == OsFile_WriteAppend)
				SetFilePointerEx(fileHandle, (LARGE_INTEGER){0}, NULL, FILE_END);

			file.osHandle = fileHandle;
			file.isValid  = true;
		}
	}

	return file;
}

static OS_CLOSE_FILE(Win32CloseFile)
{
	if(file->isValid)
	{
		CloseHandle((HANDLE)file->osHandle);
		file->isValid = false;
	}
}

static OS_READ_FILE(Win32ReadFile)
{
	if(!file->isValid)
		return false;

	DWORD numRead;

	do
	{
		DWORD readSize = size > U32_MAX ? U32_MAX : (DWORD)size;

		size -= readSize;

		if(!ReadFile((HANDLE)file->osHandle, buffer, readSize, &numRead, NULL))
			return false;

		buffer = (u8*)buffer + readSize;
	}
	while(size > 0);

	return true;
}

static OS_WRITE_FILE(Win32WriteFile)
{
	if(!file->isValid)
		return false;

	DWORD numWritten;

	do
	{
		DWORD writeSize = size > U32_MAX ? U32_MAX : (DWORD)size;

		size -= writeSize;

		if(!WriteFile((HANDLE)file->osHandle, data, writeSize, &numWritten, NULL))
			return false;

		data = (u8*)data + writeSize;
	}
	while(size > 0);

	return true;
}

static OS_FILE_POS(Win32FilePos)
{
	if(!file->isValid)
		return false;

	LARGE_INTEGER pos;

	SetFilePointerEx((HANDLE)file->osHandle, (LARGE_INTEGER){0}, &pos, FILE_CURRENT);

	return (usize)pos.QuadPart;
}

static OS_SET_FILE_POS(Win32SetFilePos)
{
	if(!file->isValid)
		return false;

	LARGE_INTEGER newPos = {0};

	newPos.QuadPart = (LONGLONG)pos;

	return SetFilePointerEx((HANDLE)file->osHandle, newPos, NULL, FILE_BEGIN) != 0;
}

static OS_COPY_FILE(Win32CopyFile)
{
	wchar_t srcPathBuffer[MAX_PATH];
	wchar_t dstPathBuffer[MAX_PATH];

	if(!AssemblePath(srcPrefix, srcPath, srcPathBuffer, ARRAY_COUNT(srcPathBuffer)))
		return false;

	if(!AssemblePath(dstPrefix, dstPath, dstPathBuffer, ARRAY_COUNT(dstPathBuffer)))
		return false;

	return CopyFileW(srcPathBuffer, dstPathBuffer, false) != false;
}

static OS_DELETE_FILE(Win32DeleteFile)
{
	wchar_t pathBuffer[MAX_PATH];

	if(!AssemblePath(prefix, path, pathBuffer, ARRAY_COUNT(pathBuffer)))
		return false;

	WIN32_FILE_ATTRIBUTE_DATA attributes;

	if(GetFileAttributesExW(pathBuffer, GetFileExInfoStandard, &attributes))
	{
		if((attributes.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) != 0)
			return RemoveDirectoryW(pathBuffer) != false;

		return DeleteFileW(pathBuffer) != false;
	}

	return false;
}

/*
 * Initialization
 */

static b32 SetupAppSpecificPaths(String appName)
{
	ASSERT(appName.len > 0);

	wchar_t appNameBuffer[64];
	usize   appNameLength = (usize)MultiByteToWideChar(CP_UTF8, 0, (const char*)appName.data, (int)appName.len, appNameBuffer, ARRAY_COUNT(appNameBuffer) - 1);
	appNameBuffer[appNameLength] = '\0';

	HMODULE shell32 = LoadLibraryW(L"Shell32.dll");

	if(!shell32)
	{
		DebugLog(OsDebugMessage_Error, STR("Failed to load Shell32.dll"));
		return false;
	}

	typedef HRESULT(WINAPI*sh_get_known_folder_path)(const GUID*, DWORD, HANDLE, wchar_t**);
	sh_get_known_folder_path SHGetKnownFolderPath = (sh_get_known_folder_path)GetProcAddress(shell32, "SHGetKnownFolderPath");
	typedef void(WINAPI*co_task_mem_free)(void*);
	co_task_mem_free CoTaskMemFree = NULL;
	HMODULE ole32 = NULL;
	typedef HRESULT(WINAPI*sh_get_folder_pathw)(HWND, int, HANDLE, DWORD, wchar_t*);
	sh_get_folder_pathw SHGetFolderPathW = NULL;

	if(SHGetKnownFolderPath)
	{
		ole32 = LoadLibraryW(L"Ole32.dll");

		if(!ole32)
		{
			DebugLog(OsDebugMessage_Error, STR("Failed to load Ole32.dll"));
			return false;
		}

		CoTaskMemFree = (co_task_mem_free)GetProcAddress(ole32, "CoTaskMemFree");

		if(!CoTaskMemFree)
		{
			DebugLog(OsDebugMessage_Error, STR("CoTaskMemFree not found"));
			return false;
		}
	}
	else
	{
		SHGetFolderPathW = (sh_get_folder_pathw)GetProcAddress(shell32, "SHGetFolderPathW");

		if(!SHGetFolderPathW)
		{
			DebugLog(OsDebugMessage_Error, STR("SHGetFolderPathW not found"));
			return false;
		}
	}

	// User path
	{
		wchar_t  pathBuffer[MAX_PATH];
		wchar_t* path;
		usize    pathLength;

		if(SHGetKnownFolderPath)
		{
			const GUID FOLDERID_LocalAppData = {0xF1B32785, 0x6FBA, 0x4FCF, {0x9D, 0x55, 0x7B, 0x8E, 0x7F, 0x15, 0x70, 0x91}};

			if(SHGetKnownFolderPath(&FOLDERID_LocalAppData, 0, NULL, &path) != 0)
			{
				DebugLog(OsDebugMessage_Error, STR("SHGetKnownFolderPath failed"));
				return false;
			}
		}
		else // Windows XP
		{
			if(SHGetFolderPathW(NULL, 0x1C, NULL, 0, pathBuffer) != 0)
			{
				DebugLog(OsDebugMessage_Error, STR("SHGetFolderPathW failed"));
				return false;
			}

			path = pathBuffer;
		}

		pathLength = WideStringLength(path);

		if(pathLength + appNameLength >= ARRAY_COUNT(g_UserPath) - 2)
		{
			DebugLog(OsDebugMessage_Error, STR("User path too long"));
			return false;
		}

		MemoryCopy(g_UserPath, path, pathLength * sizeof(wchar_t));

		if(path[pathLength - 1] != '\\')
			g_UserPath[pathLength++] = '\\';

		MemoryCopy(&g_UserPath[pathLength], appNameBuffer, appNameLength * sizeof(wchar_t));
		g_UserPath[pathLength + appNameLength]     = '\\';
		g_UserPath[pathLength + appNameLength + 1] = '\0';

		if(path != pathBuffer)
		{
			ASSERT(CoTaskMemFree);
			CoTaskMemFree(path);
		}
	}

	// Save path
	{
		wchar_t  pathBuffer[MAX_PATH];
		wchar_t* path;
		usize    pathLength;

		if(SHGetKnownFolderPath)
		{
			const GUID FOLDERID_SavedGames = {0x4c5c32ff, 0xbb9d, 0x43b0, {0xb5, 0xb4, 0x2d, 0x72, 0xe5, 0x4e, 0xaa, 0xa4}};
			SHGetKnownFolderPath(&FOLDERID_SavedGames, 0, NULL, &path);
		}
		else // Windows XP
		{
			if(SHGetFolderPathW(NULL, 0x5, NULL, 0, pathBuffer) != 0)
			{
				DebugLog(OsDebugMessage_Error, STR("SHGetFolderPathW failed"));
				return false;
			}

			path = pathBuffer;
		}

		pathLength = WideStringLength(path);

		if(pathLength + appNameLength >= ARRAY_COUNT(g_SavePath) - 2)
		{
			DebugLog(OsDebugMessage_Error, STR("Save path too long"));
			return false;
		}

		MemoryCopy(g_SavePath, path, pathLength * sizeof(wchar_t));

		if(path[pathLength - 1] != '\\')
			g_SavePath[pathLength++] = '\\';

		MemoryCopy(&g_SavePath[pathLength], appNameBuffer, appNameLength * sizeof(wchar_t));
		g_SavePath[pathLength + appNameLength]     = '\\';
		g_SavePath[pathLength + appNameLength + 1] = '\0';

		if(path != pathBuffer)
		{
			ASSERT(CoTaskMemFree);
			CoTaskMemFree(path);
		}

		FreeLibrary(shell32);

		if(ole32)
			FreeLibrary(ole32);
	}

	// Temp path
	{
		DWORD pathLength = GetTempPathW(ARRAY_COUNT(g_TempPath), g_TempPath);

		if(pathLength + appNameLength >= ARRAY_COUNT(g_TempPath) - 2)
		{
			DebugLog(OsDebugMessage_Error, STR("Temp path too long"));
			return false;
		}

		if(g_TempPath[pathLength] != '\\')
			g_TempPath[pathLength] = '\\';

		MemoryCopy(&g_TempPath[pathLength], appNameBuffer, appNameLength * sizeof(wchar_t));
		g_TempPath[pathLength + appNameLength]     = '\\';
		g_TempPath[pathLength + appNameLength + 1] = '\0';
	}

	return true;
}

static b32 InitializeWin32OsLayer(void)
{
	// Initialize timer

	LARGE_INTEGER freq;

	QueryPerformanceFrequency(&freq);
	g_TimerFrequency = (u64)freq.QuadPart;

	SYSTEM_INFO systemInfo;
	MEMORYSTATUSEX memoryStatus;

	memoryStatus.dwLength = sizeof(MEMORYSTATUSEX);

	GetSystemInfo(&systemInfo);
	GlobalMemoryStatusEx(&memoryStatus);

	g_AllocationGranularity = systemInfo.dwAllocationGranularity;

	// Initialize functions

	g_Win32.processorCount    = systemInfo.dwNumberOfProcessors;
	g_Win32.physicalMemory    = memoryStatus.ullAvailPhys;
	g_Win32.pageSize          = systemInfo.dwPageSize;
	g_Win32.commitMemory      = Win32CommitMemory;
	g_Win32.decommitMemory    = Win32DecommitMemory;
	g_Win32.nanoseconds       = Win32Nanoseconds;
	g_Win32.localTime         = Win32LocalTime;
	g_Win32.sleep             = Win32Sleep;
	g_Win32.consoleMessage    = Win32ConsoleMessage;
	g_Win32.userMessage       = Win32UserMessage;
	g_Win32.debugMessage      = Win32DebugMessage;
	g_Win32.makeDirectory     = Win32MakeDirectory;
	g_Win32.findFile          = Win32FindFile;
	g_Win32.findMatchingFiles = Win32FindMatchingFiles;
	g_Win32.realPath          = Win32RealPath;
	g_Win32.openFile          = Win32OpenFile;
	g_Win32.closeFile         = Win32CloseFile;
	g_Win32.readFile          = Win32ReadFile;
	g_Win32.writeFile         = Win32WriteFile;
	g_Win32.filePos           = Win32FilePos;
	g_Win32.setFilePos        = Win32SetFilePos;
	g_Win32.copyFile          = Win32CopyFile;
	g_Win32.deleteFile        = Win32DeleteFile;

	// Initialize base and current working directory

	DWORD moduleNameLength = GetModuleFileNameW(NULL, g_BasePath, ARRAY_COUNT(g_BasePath));

	if(moduleNameLength == 0)
		return false;

	for(DWORD i = moduleNameLength - 1; i > 0; --i)
	{
		if(g_BasePath[i] == '\\')
		{
			g_BasePath[i + 1] = '\0';
			break;
		}
	}

	DWORD cwdLen = GetCurrentDirectoryW(ARRAY_COUNT(g_CurrPath), g_CurrPath);

	if(cwdLen == 0 || cwdLen >= ARRAY_COUNT(g_CurrPath) - 1)
		return false;

	if(g_CurrPath[cwdLen] != '\\')
		g_CurrPath[cwdLen] = '\\';

	SetupAppSpecificPaths(STR("DefaultApp"));

	return true;
}

static void LoadUser32Functions(void)
{
	HMODULE user32 = LoadLibraryW(L"user32.dll");

	if(!user32)
		Win32UserMessage(OsMessage_FatalError, STR("Failed to load user32.dll"));

#define WIN32_FUNC(name, ret, args) \
	name = (ret(WINAPI*)args)GetProcAddress(user32, STRINGIFY(name)); \
	if(!name) \
		Win32UserMessage(OsMessage_FatalError, STR("Required function not found in user32.dll"));
	USER32_FUNCS
#undef WIN32_FUNC

	// Get us keyboard layout to translate all keys to

	HKL userKeyboardLayout = GetKeyboardLayout(0);

	g_USKeyboardLayout = LoadKeyboardLayoutW(L"00000409", KLF_NOTELLSHELL);

	ActivateKeyboardLayout(userKeyboardLayout, 0);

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

typedef struct ModuleInfo{
	String  name;
	u64     lastModified;
	HMODULE handle;
} ModuleInfo;

static b32 ReloadModule(ModuleInfo* module, String moduleNamePrefix)
{
	OsFileInfo fileInfo;

	if(Win32FindFile(OsPathPrefix_Base, STR("tmp.lock"), &fileInfo))
		return false;

	u8           modulePathBufferData[MAX_PATH * 2];
	StringBuffer modulePathBuffer = STR_BUFFER(modulePathBufferData);
	String       moduleFileName   = StringConcat(StringConcat(moduleNamePrefix, module->name, &modulePathBuffer), STR(".dll"), &modulePathBuffer);
	b32          loaded           = false;

	if(Win32FindFile(OsPathPrefix_Base, moduleFileName, &fileInfo) && (module->lastModified != fileInfo.lastModified || !module->handle))
	{
		u8           tempFileNameBufferData[32];
		StringBuffer tempFileNameBuffer = STR_BUFFER(tempFileNameBufferData);
		String       tempFileName       = StringConcat(U64ToString(Win32Nanoseconds(), 10, &tempFileNameBuffer), STR(".dll"), &tempFileNameBuffer);

		String      modulePath = PathConcat(STR("Lel/TmpModules/"), tempFileName, &modulePathBuffer);
		OsPathPrefix moduleDir = OsPathPrefix_Temp;

		Win32MakeDirectory(moduleDir, PathWithoutFileName(modulePath));
		if(Win32CopyFile(fileInfo.prefix, fileInfo.path, moduleDir, modulePath))
		{
			wchar_t dllPathBuffer[MAX_PATH];

			if(AssemblePath(moduleDir, modulePath, dllPathBuffer, ARRAY_COUNT(dllPathBuffer)))
			{
				if(module->handle)
				{
					DebugLogf(OsDebugMessage_Info, STR("FreeLibrary %1"), modulePath);
					FreeLibrary(module->handle);
				}

				DebugLogfW(OsDebugMessage_Info, STR("LoadLibrary %1"), dllPathBuffer);
				module->handle       = LoadLibraryW(dllPathBuffer);
				module->lastModified = fileInfo.lastModified;
				loaded               = module->handle != NULL;
			}
		}
		else
		{
			DebugLog(OsDebugMessage_Error, STR("Failed to copy module to temporary location"));
		}
	}

	return loaded;
}

static b32 ReloadAppModule(ModuleInfo* appModule, ApplicationInterface* interface)
{
	b32 reloaded = false;

	if(ReloadModule(appModule, STR("app_")))
	{
		InitializeApplicationInterfaceFn* initInterface = (InitializeApplicationInterfaceFn*)GetProcAddress(appModule->handle, "InitializeApplicationInterface");

		if(!initInterface)
			Win32UserMessage(OsMessage_FatalError, STR("InitializeApplicationInterface entry point not found in app module"));

		initInterface(interface);
		reloaded = true;
	}

	if(!appModule->handle)
		Win32UserMessage(OsMessage_FatalError, STR("Failed to load app module"));

	return reloaded;
}

static b32 ReloadRenderModule(ModuleInfo* renderModule, RenderInterface* renderer)
{
	b32 reloaded = false;

	if(ReloadModule(renderModule, STR("render_")))
	{
		InitializeRenderInterfaceFn* initInterface = (InitializeRenderInterfaceFn*)GetProcAddress(renderModule->handle, "InitializeRenderInterface");

		if(!initInterface)
			Win32UserMessage(OsMessage_FatalError, STR("InitializeRenderInterface entry point not found in render module"));

		initInterface(renderer);
		reloaded = true;
	}

	if(!renderModule->handle)
		Win32UserMessage(OsMessage_FatalError, STR("Failed to load render module"));

	return reloaded;
}

static BOOL WINAPI SignalHandler(DWORD signal)
{
	UNUSED(signal);
	g_Interrupted = true;

	return true;
}

static OS_FILE_INFO_CALLBACK(CleanDllsCallback)
{
	UNUSED(userData);

	if(!Win32DeleteFile(fileInfo->prefix, fileInfo->path))
	{
		wchar_t path[MAX_PATH];

		if(AssemblePath(fileInfo->prefix, fileInfo->path, path, ARRAY_COUNT(path)))
		{
			HMODULE handle = GetModuleHandleW(path);

			if(handle)
			{
				FreeLibrary(handle);
				Win32DeleteFile(fileInfo->prefix, fileInfo->path);
			}
		}
	}

	return true;
}

// Entry point

static void UpdateAndRenderApplication(ApplicationInterface* app, InputState* input, RenderInterface* renderer, b32 exitForced)
{
	if(exitForced)
	{
		app->state = AppState_ExitForced;
	}
	else if(g_Interrupted)
	{
		DebugLog(OsDebugMessage_Info, STR("Interrupted"));
		app->state    = AppState_ExitRequested;
		g_Interrupted = false;
	}

	RECT windowRect;
	GetClientRect(g_MainWindow, &windowRect);

	AppDisplayInfo display;
	display.width       = windowRect.right - windowRect.left;
	display.height      = windowRect.bottom - windowRect.top;
	display.scaleFactor = 1.0f;

	const b32 skipRendering = !renderer->beginFrame(renderer, display.width, display.height, display.scaleFactor);

	app->updateAndRender(app, input, &display, skipRendering ? NULL : renderer);

	if(!skipRendering)
		renderer->endFrame(renderer);

	// updateAndRender might change the state back to running but if exitForced we always want to quit no matter what
	if(exitForced)
		app->state = AppState_Running;

	InputStateNewFrame(input);
}

#ifdef NO_CRT
#define NO_DLLMAIN
#include "lel/crt.c"

static void MakeArgv(int* argc, char*** argv)
{
	HMODULE shell32 = LoadLibraryW(L"Shell32.dll");
	ASSERT(shell32);

	typedef wchar_t**(WINAPI*command_line_to_argvw)(const wchar_t*, int*);
	command_line_to_argvw CommandLineToArgvW = (command_line_to_argvw)GetProcAddress(shell32, "CommandLineToArgvW");

	if(CommandLineToArgvW)
	{
		wchar_t** argvW = CommandLineToArgvW(GetCommandLineW(), argc);
		SIZE_T offset   = *argc * sizeof(char*);
		SIZE_T allocSize = offset + LocalSize(argvW);
		void* buffer = HeapAlloc(GetProcessHeap(), 0, allocSize);

		*argv = buffer; // This is never freed so it stays valid until the process exits

		for(int i = 0; i < *argc; ++i)
		{
			(*argv)[i] = (char*)buffer + offset;
			offset += WideCharToMultiByte(CP_UTF8, 0, argvW[i], -1, (*argv)[i], (int)allocSize - (int)offset, NULL, NULL);
		}

		LocalFree(argvW);
	}

	FreeLibrary(shell32);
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

	OsFileInfo initCfgFile = {0};
	initCfgFile.prefix = OsPathPrefix_Base;
	initCfgFile.path   = STR("init.cfg");
	OsReadInitConfig(&g_Win32, &argc, &argv, &initCfgFile, &g_Config);

	ApplicationInterface app       = {0};
	ModuleInfo           appModule = {.name = g_Config.app};

	if(!ReloadAppModule(&appModule, &app))
	{
		Win32UserMessage(OsMessage_FatalError, STR("Failed to load app"));
		return 1;
	}

	if(!SetupAppSpecificPaths(app.appName))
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
	initCfgFile.prefix = OsPathPrefix_User;
	OsReadInitConfig(&g_Win32, NULL, NULL, &initCfgFile, &g_Config);

	ASSERT(g_Win32.physicalMemory > 0);
#if POINTER_SIZE == 4
	usize memorySize =
		(usize)MIN((u64)U32_MAX,
		           g_Config.memory > 0 ? g_Config.memory : g_Win32.physicalMemory);
#else
	usize memorySize = g_Config.memory > 0 ? g_Config.memory : g_Win32.physicalMemory;
#endif
	void* memory = NULL;

	do
	{
		memory = VirtualAlloc(NULL, memorySize, MEM_RESERVE, PAGE_READWRITE);

		if(memory)
			break;

		memorySize = ALIGN_UP(memorySize - memorySize / 4, g_AllocationGranularity);
	}
	while(memorySize > g_AllocationGranularity);

	if(!memory)
	{
		Win32UserMessage(OsMessage_FatalError, STR("Failed to reserve memory"));
		return 1;
	}

	String       startupError = {0};
	AppStartupInfo startupInfo  = {.windowWidth = 800, .windowHeight = 600};
	AppOsInfo    osInfo        = {&g_Win32, argv, (u32)argc, memory, memorySize};

	if(!app.startup(&app, &osInfo, &startupInfo, &startupError))
	{
		Win32UserMessage(OsMessage_FatalError, startupError.len > 0 ? startupError : STR("Failed to initialize app"));
		return 1;
	}

	const usize appMemorySize = ALIGN_UP(startupInfo.memoryBudget, g_Win32.pageSize);

	if(appMemorySize > memorySize)
	{
		Win32UserMessage(OsMessage_FatalError, STR("Application requested more than the available memory"));
		return 1;
	}

	if(startupInfo.appType == App_GUI)
	{
#if !DEBUG
		FreeConsole();
#endif
		LoadUser32Functions();

		InputState     input        = {0};
		RenderInterface renderer    = {0};
		ModuleInfo     renderModule = {.name = g_Config.renderer};
		WindowUserData windowData   = {.app = &app, .input = &input, .renderer = &renderer};

		g_MainWindow = CreateMainWindow(
			startupInfo.windowTitle.len > 0 ? startupInfo.windowTitle : app.appName,
			startupInfo.windowWidth,
			startupInfo.windowHeight,
			&windowData);

		ReloadRenderModule(&renderModule, &renderer);

		const usize rendererMemorySize = memorySize - appMemorySize;
		void*       memoryRenderer     = (u8*)memory + appMemorySize;

		startupError = (String){0};

		if(!renderer.initialize(&renderer, g_MainWindow, memoryRenderer, rendererMemorySize, &g_Win32, &startupError))
		{
			Win32UserMessage(OsMessage_FatalError, startupError.len > 0 ? startupError : STR("Failed to initialize renderer"));
			return 1;
		}

		DebugLog(OsDebugMessage_Info, STR("Entering main loop"));

		while(app.state == AppState_Running)
		{
			app.wasReloaded      = ReloadAppModule(&appModule, &app);
			renderer.wasReloaded = ReloadRenderModule(&renderModule, &renderer);

			MSG  msg;
			b32  exitForced = false;

			while(PeekMessageW(&msg, NULL, 0, 0, PM_REMOVE))
			{
				TranslateMessage(&msg);
				DispatchMessageW(&msg);

				if(msg.message == WM_QUIT){ // Cannot recover from WM_QUIT
					exitForced = true;
					app.state  = AppState_ExitForced;
				}
			}

			UpdateAndRenderApplication(&app, &input, &renderer, exitForced);

			if(exitForced)
				break;
		}

		DebugLog(OsDebugMessage_Info, STR("Exiting main loop"));
		renderer.shutdown(&renderer);
		DestroyWindow(g_MainWindow);
	}

	DebugLog(OsDebugMessage_Info, STR("Shutting down"));
	app.shutdown(&app);

	// Clean temporary dlls
	Win32FindMatchingFiles(OsPathPrefix_Temp, STR("Lel/TmpModules/"), STR("*.dll"), CleanDllsCallback, NULL);
	ExitProcess((UINT)app.exitCode);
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
