#include "lel/input.h"
#include "lel/win32.h"
#include "lel/mem.h"
#include "lel/gfx.h"
#include "lel/str.h"
#include "lel/app.h"
#include "lel/os.h"

// Globals

static OsInterface       g_win32;
static OsCfg             g_config;

static usize             g_AllocationGranularity;

static wchar_t           g_basePath[MAX_PATH];
static wchar_t           g_userPath[MAX_PATH];
static wchar_t           g_savePath[MAX_PATH];
static wchar_t           g_tempPath[MAX_PATH];
static wchar_t           g_currPath[MAX_PATH];

static HKL               g_usKeyboardLayout;
static KeyboardKey       g_keysByKeyCode[256]; // Mapping between windows key codes and KeyboardKey

static u64               g_timerFrequency;

static HWND              g_mainWindow;

static b32               g_interrupted;

#define WIN32_FUNC(name, ret, args) static ret(WINAPI*name)args;
USER32_FUNCS
#undef WIN32_FUNC

// Helpers

static void debug_log(OsDbgMsgType type, Str message)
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

			mem_copy(buffer, message.data, len);
			buffer[len] = '\0';
			OutputDebugStringA(buffer);
		}
	}

	OutputDebugStringA("\n");
}

static void debug_logf(OsDbgMsgType type, Str fmt, Str arg)
{
	u8           bufferData[2048] = {0};
	StrBuf       buffer = STR_BUF(bufferData);
	debug_log(type, str_fmt1(&buffer, fmt, arg));
}

static void debug_logf_w(OsDbgMsgType type, Str fmt, const wchar_t* arg)
{
	u8        buffer[2048] = {0};
	const int len = WideCharToMultiByte(CP_UTF8, 0, arg, -1, (char*)buffer, (int)ARRAY_COUNT(buffer), NULL, NULL);

	if(len > 0)
		debug_logf(type, fmt, make_str(buffer, (usize)len));
}

typedef struct WindowUserData{
	AppInterface*         app;
	InputState*           input;
	GfxInterface*         gfx;
	b32                   wasMaximized;
	RECT                  rect;
	wchar_t               lowSurrogate;
} WindowUserData;

static b32 path_to_windows(Str path, wchar_t* buffer, DWORD bufferSize)
{
	if(path.len == 0)
	{
		*buffer = '\0';
		return true;
	}
	else if(path.len >= bufferSize)
	{
		debug_log(OsDbgMsg_Error, STR("path_to_windows: Buffer size not large enough"));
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

	debug_log(OsDbgMsg_Error, STR("path_to_windows: MultiByteToWideChar failed"));

	return false;
}

static DWORD wstr_len(const wchar_t* str)
{
	DWORD result = 0;

	while(*(str++))
		++result;

	return result;
}

static b32 assemble_path(OsPath prefix, Str path, wchar_t* buffer, DWORD bufferSize)
{
	if(prefix != OsPath_None && !os_path_is_safe_rel(path))
	{
		ASSERT(!"Unsafe relative path");
		debug_logf(OsDbgMsg_Error, STR("Unsafe relative path: "), path);
		return false;
	}

	const wchar_t* basePath;

	switch(prefix)
	{
	case OsPath_None:
		basePath = L"";
		break;
	case OsPath_Base:
		basePath = g_basePath;
		break;
	case OsPath_User:
		basePath = g_userPath;
		break;
	case OsPath_Save:
		basePath = g_savePath;
		break;
	case OsPath_Temp:
		basePath = g_tempPath;
		break;
	case OsPath_Curr:
		basePath = g_currPath;
		break;
	default:
		ASSERT(!"Invalid path prefix");
		return false;
	}

	DWORD len = (DWORD)wstr_len(basePath);

	if(bufferSize <= len)
	{
		debug_log(OsDbgMsg_Error, STR("assemble_path: Buffer not large enough"));
		return false;
	}

	mem_copy(buffer, basePath, len * sizeof(wchar_t));
	buffer[len] = '\0';

	if(!path_to_windows(path, buffer + len, bufferSize - len))
		return false;

	return true;
}

/*
 * Windowing
 */

static void set_window_user_data(HWND window, WindowUserData* userData)
{
	SetWindowLongPtrW(window, GWLP_USERDATA, (LONG_PTR)userData);
	SetWindowPos(window, NULL, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOOWNERZORDER | SWP_NOREDRAW | SWP_NOSIZE);
}

static WindowUserData* get_window_user_data(HWND window)
{
	return (WindowUserData*)GetWindowLongPtrW(window, GWLP_USERDATA);
}

static void update_and_render_app(AppInterface* app, InputState* input, GfxInterface* gfx, b32 exitForced);

static WINDOW_PROC(window_proc)
{
	WindowUserData* windowData = get_window_user_data(hWnd);

	if(!windowData) // This is NULL at startup
		return DefWindowProcW(hWnd, Msg, wParam, lParam);

	AppInterface*         app   = windowData->app;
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
								UINT k = MapVirtualKeyExW(scanCode, MAPVK_VSC_TO_VK, g_usKeyboardLayout);

								if(k != 0)
									keyCode = k;
							}
						}
					}

					if(keyCode < ARRAY_COUNT(g_keysByKeyCode))
					{
						ButtonState* state = &input->keyboard.keys[g_keysByKeyCode[keyCode]];

						state->isDown = (keyboard->Flags & RI_KEY_BREAK) == 0;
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
							input->mouse.buttons[MouseButton_Left].isDown = true;
							++input->mouse.buttons[MouseButton_Left].transitionCount;
						}
						else if(mouse->usButtonFlags & RI_MOUSE_LEFT_BUTTON_UP)
						{
							input->mouse.buttons[MouseButton_Left].isDown = false;
							++input->mouse.buttons[MouseButton_Left].transitionCount;
						}

						if(mouse->usButtonFlags & RI_MOUSE_RIGHT_BUTTON_DOWN)
						{
							input->mouse.buttons[MouseButton_Right].isDown = true;
							++input->mouse.buttons[MouseButton_Right].transitionCount;
						}
						else if(mouse->usButtonFlags & RI_MOUSE_RIGHT_BUTTON_UP)
						{
							input->mouse.buttons[MouseButton_Right].isDown = false;
							++input->mouse.buttons[MouseButton_Right].transitionCount;
						}

						if(mouse->usButtonFlags & RI_MOUSE_MIDDLE_BUTTON_DOWN)
						{
							input->mouse.buttons[MouseButton_Middle].isDown = true;
							++input->mouse.buttons[MouseButton_Middle].transitionCount;
						}
						else if(mouse->usButtonFlags & RI_MOUSE_MIDDLE_BUTTON_UP)
						{
							input->mouse.buttons[MouseButton_Middle].isDown = false;
							++input->mouse.buttons[MouseButton_Middle].transitionCount;
						}

						if(mouse->usButtonFlags & RI_MOUSE_BUTTON_4_DOWN)
						{
							input->mouse.buttons[MouseButton_Extra1].isDown = true;
							++input->mouse.buttons[MouseButton_Extra1].transitionCount;
						}
						else if(mouse->usButtonFlags & RI_MOUSE_BUTTON_4_UP)
						{
							input->mouse.buttons[MouseButton_Extra1].isDown = false;
							++input->mouse.buttons[MouseButton_Extra1].transitionCount;
						}

						if(mouse->usButtonFlags & RI_MOUSE_BUTTON_5_DOWN)
						{
							input->mouse.buttons[MouseButton_Extra2].isDown = true;
							++input->mouse.buttons[MouseButton_Extra2].transitionCount;
						}
						else if(mouse->usButtonFlags & RI_MOUSE_BUTTON_5_UP)
						{
							input->mouse.buttons[MouseButton_Extra2].isDown = false;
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

				if(input->keyboard.keys[Key_LeftShift].isDown || input->keyboard.keys[Key_RightShift].isDown)
					modifiers |= KeyModifier_Shift;

				if(input->keyboard.keys[Key_LeftControl].isDown || input->keyboard.keys[Key_RightControl].isDown)
					modifiers |= KeyModifier_Control;

				if(input->keyboard.keys[Key_LeftAlt].isDown || input->keyboard.keys[Key_RightAlt].isDown)
					modifiers |= KeyModifier_Alt;

				if(input->keyboard.keys[Key_LeftCommand].isDown || input->keyboard.keys[Key_RightCommand].isDown)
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
		/* update_and_render_app(windowData->app, windowData->input, windowData->gfx, false); */
		break;
	case WM_ACTIVATEAPP:
		if(wParam){ // Gained focus
			app->onEvent(windowData->app, AppEvent_GainedFocus);

			/* AppWindowState mode = RenderGetFullscreenMode(windowData->gfx); */

			/* if(mode != windowData->FullscreenMode){ */
			/* 	if(windowData->wasMaximized){ // Only restore window if it was manually maximized when focus was lost */
			/* 		SetWindowPos(hWnd, NULL, windowData->rect.left, windowData->rect.top, 0, 0, SWP_NOSIZE); // Restore position */
			/* 		ShowWindow(hWnd, SW_RESTORE); */
			/* 	} */

			/* 	RenderSetFullscreenMode(windowData->gfx, windowData->FullscreenMode); */
			/* } */
		}
		else // Lost focus
		{
			app->onEvent(windowData->app, AppEvent_LostFocus);

			/* AppWindowState mode = RenderGetFullscreenMode(windowData->gfx); */

			/* if(mode == Fullscreen_Exclusive) */
			/* 	RenderSetFullscreenMode(windowData->gfx, Fullscreen_None); */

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

static HWND win32_main_window_create(Str title, u32 width, u32 height, WindowUserData* userData)
{
	static b32 windowClassRegistered = false;

	if(!windowClassRegistered)
	{
		// Register main window class
		WNDCLASSEXW windowClass;
		HINSTANCE executableInstance = GetModuleHandleW(NULL);

		windowClass.cbSize        = sizeof(windowClass);
		windowClass.style         = CS_OWNDC | CS_HREDRAW | CS_VREDRAW;
		windowClass.lpfnWndProc   = window_proc;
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
	set_window_user_data(window, userData);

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

static OS_MEM_COMMIT(win32_mem_commit)
{
	void* memoryPageAligned = (void*)ALIGN_DOWN((uptr)memory, g_win32.pageSize);
	usize alignmentOffset   = (uptr)memory - (uptr)memoryPageAligned;
	usize pageAlignedSize   = ALIGN_UP(size + alignmentOffset, g_win32.pageSize);
	return VirtualAlloc(memoryPageAligned, pageAlignedSize, MEM_COMMIT, PAGE_READWRITE) != NULL;
}

static OS_MEM_DECOMMIT(win32_mem_decommit)
{
	void* memoryPageAligned = (void*)ALIGN_DOWN((uptr)memory, g_win32.pageSize);
	usize alignmentOffset   = (uptr)memory - (uptr)memoryPageAligned;
	usize pageAlignedSize   = ALIGN_UP(size + alignmentOffset, g_win32.pageSize);
	VirtualFree(memoryPageAligned, pageAlignedSize, MEM_DECOMMIT);
}

static OS_TIME_NANOSEC(win32_time_nanosec)
{
	LARGE_INTEGER count;
	QueryPerformanceCounter(&count);
	return (u64)count.QuadPart * 1000000000ULL / g_timerFrequency;
}

static OS_TIME_LOCAL(win32_time_local)
{
	SYSTEMTIME systemTime;

	GetLocalTime(&systemTime);

	dateTime->year     = (u16)systemTime.wYear;
	dateTime->millisec = (u16)systemTime.wMilliseconds;
	dateTime->sec      = (u8)systemTime.wSecond;
	dateTime->min      = (u8)systemTime.wMinute;
	dateTime->hour     = (u8)systemTime.wHour;
	dateTime->day      = (u8)systemTime.wDay;
	dateTime->month    = (u8)systemTime.wMonth;
	dateTime->weekday  = (u8)systemTime.wDayOfWeek + 1;
}

static OS_SLEEP(win32_sleep)
{
	Sleep(milliseconds);
}

static OS_MSG_CONSOLE(win32_msg_console)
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
			if((message.data[tempLen - 1] & 0xC0) == 0x80 || utf8_char_size(message.data[tempLen - 1]) > 1)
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

static OS_MSG_USER(win32_msg_user)
{
	{
		OsDbgMsgType debugMessageType;

		switch(type)
		{
		case OsMsg_Warning:
			debugMessageType = OsDbgMsg_Warning;
			break;
		case OsMsg_Error:
		case OsMsg_Fatal:
			debugMessageType = OsDbgMsg_Error;
			break;
		default:
			debugMessageType = OsDbgMsg_Info;
		}

		debug_log(debugMessageType, message);
	}

	wchar_t msgW[1024];
	int msgLen = MultiByteToWideChar(CP_UTF8, 0, (const char*)message.data, (int)message.len, msgW, ARRAY_COUNT(msgW) - 1);

	msgW[msgLen] = '\0';

	if(MessageBoxW)
	{
		UINT messageBoxType = MB_OK;

		switch(type)
		{
		case OsMsg_Warning:
			messageBoxType |= MB_ICONWARNING;
			break;
		case OsMsg_Error:
		case OsMsg_Fatal:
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
		const Str msgTypeStr[] = {
			STR_INIT("Info"),
			STR_INIT("Warning"),
			STR_INIT("Error"),
			STR_INIT("Fatal Error")
		};

		OsConsoleOut out = type >= OsMsg_Warning ? OsConsole_Stderr : OsConsole_Stdout;
		win32_msg_console(out, msgTypeStr[type]);
		win32_msg_console(out, STR(": "));
		win32_msg_console(out, message);
		win32_msg_console(out, STR("\n"));
	}

	if(type == OsMsg_Fatal)
		ExitProcess(1);
}

static OS_MSG_DEBUG(win32_msg_debug)
{
	debug_log(type, message);
}

static OS_MKDIR(win32_mkdir)
{
	wchar_t pathBuffer[MAX_PATH];

	if(assemble_path(prefix, path, pathBuffer, ARRAY_COUNT(pathBuffer)))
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

static OS_FILE_FIND(win32_file_find)
{
	wchar_t pathBuffer[MAX_PATH];

	if(!assemble_path(prefix, path, pathBuffer, ARRAY_COUNT(pathBuffer)))
		return false;

	WIN32_FILE_ATTRIBUTE_DATA attributes;

	if(!GetFileAttributesExW(pathBuffer, GetFileExInfoStandard, &attributes))
		return false;

	out->prefix       = prefix;
	out->path         = path;
	out->flags        = (attributes.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) ? OsFileInfo_Directory : 0;
	out->size         = ((u64)attributes.nFileSizeHigh << 32) | attributes.nFileSizeLow;
	out->lastModified = ((u64)attributes.ftLastWriteTime.dwHighDateTime << 32) | attributes.ftLastWriteTime.dwLowDateTime;

	return true;
}

static OS_FILE_FIND_MATCHING(win32_file_find_matching)
{
	wchar_t tempPath[MAX_PATH];

	if(!assemble_path(prefix, path, tempPath, ARRAY_COUNT(tempPath)))
		return;

	DWORD dirPathLen = wstr_len(tempPath);

	if(tempPath[dirPathLen] != '\\')
	{
		if(dirPathLen + 2 >= ARRAY_COUNT(tempPath))
			return;

		tempPath[dirPathLen++] = '\\';
		tempPath[dirPathLen]   = '\0';
	}

	if(!path_to_windows(pattern, tempPath + dirPathLen, ARRAY_COUNT(tempPath) - dirPathLen))
		return;

	WIN32_FIND_DATAW findData;
	HANDLE findHandle = FindFirstFileW(tempPath, &findData);

	if(findHandle != INVALID_HANDLE_VALUE)
	{
		u8           filePathBufferData[MAX_PATH];
		StrBuf       filePathBuffer = STR_BUF(filePathBufferData);
		Str          basePath       = path_join(path, STR(""), &filePathBuffer);

		do
		{
			if((findData.cFileName[0] == '.' && findData.cFileName[1] == '\0') || (findData.cFileName[0] == '.' && findData.cFileName[1] == '.' && findData.cFileName[2] == '\0'))
				continue;

			if(!WideCharToMultiByte(CP_UTF8, 0, findData.cFileName, -1, (char*)filePathBufferData + basePath.len, (int)(ARRAY_COUNT(filePathBufferData) - basePath.len), NULL, NULL))
				continue;

			OsFileInfo fileInfo;
			fileInfo.prefix       = prefix;
			fileInfo.path         = make_str(basePath.data, basePath.len + cstr_len((const char*)basePath.data + basePath.len));
			fileInfo.flags        = (findData.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) ? OsFileInfo_Directory : 0;
			fileInfo.size         = ((u64)findData.nFileSizeHigh << 32) | findData.nFileSizeLow;
			fileInfo.lastModified = ((u64)findData.ftLastWriteTime.dwHighDateTime << 32) | findData.ftLastWriteTime.dwLowDateTime;

			if(!callback(&fileInfo, userData))
				break;
		}
		while(FindNextFileW(findHandle, &findData));

		FindClose(findHandle);
	}
}

static OS_PATH_RESOLVE(win32_path_resolve)
{
	wchar_t tempPath[MAX_PATH];
	Str     result = {0};

	if(prefix == OsPath_None || os_path_is_safe_rel(path))
	{
		if(assemble_path(prefix, path, tempPath, ARRAY_COUNT(tempPath)))
		{
			wchar_t realPath[MAX_PATH];

			if(GetFullPathNameW(tempPath, ARRAY_COUNT(realPath), realPath, NULL))
			{
				u8*  data = buffer->data + buffer->used;
				int  len  = WideCharToMultiByte(CP_UTF8, 0, realPath, (int)wstr_len(realPath), (char*)data, (int)MIN(buffer->size - buffer->used, I32_MAX), NULL, NULL);

				if(len > 0)
					result = make_str(data, len);
			}
		}
	}

	return result;
}

static OS_FILE_OPEN(win32_file_open)
{
	wchar_t      pathBuffer[MAX_PATH];
	OsFileHandle file = {0};

	if(assemble_path(prefix, path, pathBuffer, ARRAY_COUNT(pathBuffer)))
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

static OS_FILE_CLOSE(win32_file_close)
{
	if(file->isValid)
	{
		CloseHandle((HANDLE)file->osHandle);
		file->isValid = false;
	}
}

static OS_FILE_READ(win32_file_read)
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

static OS_FILE_WRITE(win32_file_write)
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

static OS_FILE_POS(win32_file_pos)
{
	if(!file->isValid)
		return false;

	LARGE_INTEGER pos;

	SetFilePointerEx((HANDLE)file->osHandle, (LARGE_INTEGER){0}, &pos, FILE_CURRENT);

	return (usize)pos.QuadPart;
}

static OS_FILE_SEEK(win32_file_seek)
{
	if(!file->isValid)
		return false;

	LARGE_INTEGER newPos = {0};

	newPos.QuadPart = (LONGLONG)pos;

	return SetFilePointerEx((HANDLE)file->osHandle, newPos, NULL, FILE_BEGIN) != 0;
}

static OS_FILE_COPY(win32_file_copy)
{
	wchar_t srcPathBuffer[MAX_PATH];
	wchar_t dstPathBuffer[MAX_PATH];

	if(!assemble_path(srcPrefix, srcPath, srcPathBuffer, ARRAY_COUNT(srcPathBuffer)))
		return false;

	if(!assemble_path(dstPrefix, dstPath, dstPathBuffer, ARRAY_COUNT(dstPathBuffer)))
		return false;

	return CopyFileW(srcPathBuffer, dstPathBuffer, false) != false;
}

static OS_FILE_DELETE(win32_file_delete)
{
	wchar_t pathBuffer[MAX_PATH];

	if(!assemble_path(prefix, path, pathBuffer, ARRAY_COUNT(pathBuffer)))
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

static OS_DLL_LOAD(win32_dll_load)
{
	wchar_t pathBuf[MAX_PATH];

	if(!assemble_path(OsPath_None, dllName, pathBuf, ARRAY_COUNT(pathBuf)))
		return NULL;

	if(path_ext(dllName).len == 0)
	{
		const wchar_t* dllExt    = L".dll";
		const DWORD    dllExtLen = wstr_len(dllExt);
		const DWORD    len       = wstr_len(pathBuf);

		if(dllExtLen + len >= ARRAY_COUNT(pathBuf))
			return NULL;

		mem_copy(pathBuf + len, dllExt, dllExtLen * sizeof(wchar_t));
		pathBuf[len + dllExtLen] = '\0';
	}

	return LoadLibraryW(pathBuf);
}

static OS_DLL_UNLOAD(win32_dll_unload)
{
	if(dll)
		FreeLibrary(dll);
}

static OS_DLL_SYMBOL(win32_dll_symbol)
{
	if(dll)
	{
		u8     bufferData[128];
		StrBuf buffer = make_strbuf(bufferData, ARRAY_COUNT(bufferData));
		ASSERT(sym.len < buffer.size);
		str_push(&buffer, sym);
		buffer.data[sym.len] = '\0';
		return (void*)GetProcAddress(dll, (const char*)buffer.data);
	}

	return NULL;
}

static OS_QUERY_INTERFACE(win32_query_interface)
{
	if(id == OS_INTERFACE_ID_LOAD_DLL)
	{
		static OsInterfaceLoadDll loadDllInterface = {
			win32_dll_load,
			win32_dll_unload,
			win32_dll_symbol,
		};

		return &loadDllInterface;
	}

	return NULL;
}

/*
 * Initialization
 */

static b32 app_paths_setup(Str appName)
{
	ASSERT(appName.len > 0);

	wchar_t appNameBuffer[64];
	usize   appNameLength = (usize)MultiByteToWideChar(CP_UTF8, 0, (const char*)appName.data, (int)appName.len, appNameBuffer, ARRAY_COUNT(appNameBuffer) - 1);
	appNameBuffer[appNameLength] = '\0';

	HMODULE shell32 = LoadLibraryW(L"Shell32.dll");

	if(!shell32)
	{
		debug_log(OsDbgMsg_Error, STR("Failed to load Shell32.dll"));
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
			debug_log(OsDbgMsg_Error, STR("Failed to load Ole32.dll"));
			return false;
		}

		CoTaskMemFree = (co_task_mem_free)GetProcAddress(ole32, "CoTaskMemFree");

		if(!CoTaskMemFree)
		{
			debug_log(OsDbgMsg_Error, STR("CoTaskMemFree not found"));
			return false;
		}
	}
	else
	{
		SHGetFolderPathW = (sh_get_folder_pathw)GetProcAddress(shell32, "SHGetFolderPathW");

		if(!SHGetFolderPathW)
		{
			debug_log(OsDbgMsg_Error, STR("SHGetFolderPathW not found"));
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
				debug_log(OsDbgMsg_Error, STR("SHGetKnownFolderPath failed"));
				return false;
			}
		}
		else // Windows XP
		{
			if(SHGetFolderPathW(NULL, 0x1C, NULL, 0, pathBuffer) != 0)
			{
				debug_log(OsDbgMsg_Error, STR("SHGetFolderPathW failed"));
				return false;
			}

			path = pathBuffer;
		}

		pathLength = wstr_len(path);

		if(pathLength + appNameLength >= ARRAY_COUNT(g_userPath) - 2)
		{
			debug_log(OsDbgMsg_Error, STR("User path too long"));
			return false;
		}

		mem_copy(g_userPath, path, pathLength * sizeof(wchar_t));

		if(path[pathLength - 1] != '\\')
			g_userPath[pathLength++] = '\\';

		mem_copy(&g_userPath[pathLength], appNameBuffer, appNameLength * sizeof(wchar_t));
		g_userPath[pathLength + appNameLength]     = '\\';
		g_userPath[pathLength + appNameLength + 1] = '\0';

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
				debug_log(OsDbgMsg_Error, STR("SHGetFolderPathW failed"));
				return false;
			}

			path = pathBuffer;
		}

		pathLength = wstr_len(path);

		if(pathLength + appNameLength >= ARRAY_COUNT(g_savePath) - 2)
		{
			debug_log(OsDbgMsg_Error, STR("Save path too long"));
			return false;
		}

		mem_copy(g_savePath, path, pathLength * sizeof(wchar_t));

		if(path[pathLength - 1] != '\\')
			g_savePath[pathLength++] = '\\';

		mem_copy(&g_savePath[pathLength], appNameBuffer, appNameLength * sizeof(wchar_t));
		g_savePath[pathLength + appNameLength]     = '\\';
		g_savePath[pathLength + appNameLength + 1] = '\0';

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
		DWORD pathLength = GetTempPathW(ARRAY_COUNT(g_tempPath), g_tempPath);

		if(pathLength + appNameLength >= ARRAY_COUNT(g_tempPath) - 2)
		{
			debug_log(OsDbgMsg_Error, STR("Temp path too long"));
			return false;
		}

		if(g_tempPath[pathLength] != '\\')
			g_tempPath[pathLength] = '\\';

		mem_copy(&g_tempPath[pathLength], appNameBuffer, appNameLength * sizeof(wchar_t));
		g_tempPath[pathLength + appNameLength]     = '\\';
		g_tempPath[pathLength + appNameLength + 1] = '\0';
	}

	return true;
}

static b32 win32_interface_init(void)
{
	// Initialize timer

	LARGE_INTEGER freq;

	QueryPerformanceFrequency(&freq);
	g_timerFrequency = (u64)freq.QuadPart;

	SYSTEM_INFO systemInfo;
	MEMORYSTATUSEX memoryStatus;

	memoryStatus.dwLength = sizeof(MEMORYSTATUSEX);

	GetSystemInfo(&systemInfo);
	GlobalMemoryStatusEx(&memoryStatus);

	g_AllocationGranularity = systemInfo.dwAllocationGranularity;

	// Initialize functions

	g_win32.cpuCount          = systemInfo.dwNumberOfProcessors;
	g_win32.physMem           = memoryStatus.ullAvailPhys;
	g_win32.pageSize          = systemInfo.dwPageSize;
	g_win32.memCommit         = win32_mem_commit;
	g_win32.memDecommit       = win32_mem_decommit;
	g_win32.timeNanosec       = win32_time_nanosec;
	g_win32.timeLocal         = win32_time_local;
	g_win32.sleep             = win32_sleep;
	g_win32.msgConsole        = win32_msg_console;
	g_win32.msgUser           = win32_msg_user;
	g_win32.msgDebug          = win32_msg_debug;
	g_win32.mkdir             = win32_mkdir;
	g_win32.fileFind          = win32_file_find;
	g_win32.fileFindMatching  = win32_file_find_matching;
	g_win32.pathResolve       = win32_path_resolve;
	g_win32.fileOpen          = win32_file_open;
	g_win32.fileClose         = win32_file_close;
	g_win32.fileRead          = win32_file_read;
	g_win32.fileWrite         = win32_file_write;
	g_win32.filePos           = win32_file_pos;
	g_win32.fileSeek          = win32_file_seek;
	g_win32.fileCopy          = win32_file_copy;
	g_win32.fileDelete        = win32_file_delete;
	g_win32.queryInterface    = win32_query_interface;

	// Initialize base and current working directory

	DWORD moduleNameLength = GetModuleFileNameW(NULL, g_basePath, ARRAY_COUNT(g_basePath));

	if(moduleNameLength == 0)
		return false;

	for(DWORD i = moduleNameLength - 1; i > 0; --i)
	{
		if(g_basePath[i] == '\\')
		{
			g_basePath[i + 1] = '\0';
			break;
		}
	}

	DWORD cwdLen = GetCurrentDirectoryW(ARRAY_COUNT(g_currPath), g_currPath);

	if(cwdLen == 0 || cwdLen >= ARRAY_COUNT(g_currPath) - 1)
		return false;

	if(g_currPath[cwdLen] != '\\')
		g_currPath[cwdLen] = '\\';

	app_paths_setup(STR("DefaultApp"));

	return true;
}

static void load_user32_functions(void)
{
	HMODULE user32 = LoadLibraryW(L"user32.dll");

	if(!user32)
		win32_msg_user(OsMsg_Fatal, STR("Failed to load user32.dll"));

#define WIN32_FUNC(name, ret, args) \
	name = (ret(WINAPI*)args)GetProcAddress(user32, STRINGIFY(name)); \
	if(!name) \
		win32_msg_user(OsMsg_Fatal, STR("Required function not found in user32.dll"));
	USER32_FUNCS
#undef WIN32_FUNC

	// Get us keyboard layout to translate all keys to

	HKL userKeyboardLayout = GetKeyboardLayout(0);

	g_usKeyboardLayout = LoadKeyboardLayoutW(L"00000409", KLF_NOTELLSHELL);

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
	Str     name;
	u64     lastModified;
	HMODULE handle;
} ModuleInfo;

static b32 module_reload(ModuleInfo* module, Str moduleNamePrefix)
{
	OsFileInfo fileInfo;

	if(win32_file_find(OsPath_Base, STR("tmp.lock"), &fileInfo))
		return false;

	u8           modulePathBufferData[MAX_PATH * 2];
	StrBuf       modulePathBuffer = STR_BUF(modulePathBufferData);
	Str          moduleFileName   = str_cat(str_cat(moduleNamePrefix, module->name, &modulePathBuffer), STR(".dll"), &modulePathBuffer);
	b32          loaded           = false;

	if(win32_file_find(OsPath_Base, moduleFileName, &fileInfo) && (module->lastModified != fileInfo.lastModified || !module->handle))
	{
		u8     tempFileNameBufferData[32];
		StrBuf tempFileNameBuffer = STR_BUF(tempFileNameBufferData);
		Str    tempFileName       = str_cat(str_from_u64(win32_time_nanosec(), 10, &tempFileNameBuffer), STR(".dll"), &tempFileNameBuffer);

		Str    modulePath = path_join(STR("Lel/TmpModules/"), tempFileName, &modulePathBuffer);
		OsPath moduleDir = OsPath_Temp;

		win32_mkdir(moduleDir, path_dir(modulePath));
		if(win32_file_copy(fileInfo.prefix, fileInfo.path, moduleDir, modulePath))
		{
			wchar_t dllPathBuffer[MAX_PATH];

			if(assemble_path(moduleDir, modulePath, dllPathBuffer, ARRAY_COUNT(dllPathBuffer)))
			{
				if(module->handle)
				{
					debug_logf(OsDbgMsg_Info, STR("FreeLibrary %1"), modulePath);
					FreeLibrary(module->handle);
				}

				debug_logf_w(OsDbgMsg_Info, STR("LoadLibrary %1"), dllPathBuffer);
				module->handle       = LoadLibraryW(dllPathBuffer);
				module->lastModified = fileInfo.lastModified;
				loaded               = module->handle != NULL;
			}
		}
		else
		{
			debug_log(OsDbgMsg_Error, STR("Failed to copy module to temporary location"));
		}
	}

	return loaded;
}

static b32 app_module_reload(ModuleInfo* appModule, AppInterface* interface)
{
	b32 reloaded = false;

	if(module_reload(appModule, STR("app_")))
	{
		AppInterfaceInit* initInterface = (AppInterfaceInit*)GetProcAddress(appModule->handle, "app_interface_init");

		if(!initInterface)
			win32_msg_user(OsMsg_Fatal, STR("app_interface_init entry point not found in app module"));

		initInterface(interface);
		reloaded = true;
	}

	if(!appModule->handle)
		win32_msg_user(OsMsg_Fatal, STR("Failed to load app module"));

	return reloaded;
}

static b32 render_module_reload(ModuleInfo* renderModule, GfxInterface* gfx)
{
	b32 reloaded = false;

	if(module_reload(renderModule, STR("render_")))
	{
		GfxInterfaceInit* initInterface = (GfxInterfaceInit*)GetProcAddress(renderModule->handle, "gfx_interface_init");

		if(!initInterface)
			win32_msg_user(OsMsg_Fatal, STR("gfx_interface_init entry point not found in render module"));

		initInterface(gfx);
		reloaded = true;
	}

	if(!renderModule->handle)
		win32_msg_user(OsMsg_Fatal, STR("Failed to load render module"));

	return reloaded;
}

static BOOL WINAPI signal_handler(DWORD signal)
{
	UNUSED(signal);
	g_interrupted = true;

	return true;
}

static OS_FILE_INFO_CALLBACK(clean_dlls_callback)
{
	UNUSED(userData);

	if(!win32_file_delete(fileInfo->prefix, fileInfo->path))
	{
		wchar_t path[MAX_PATH];

		if(assemble_path(fileInfo->prefix, fileInfo->path, path, ARRAY_COUNT(path)))
		{
			HMODULE handle = GetModuleHandleW(path);

			if(handle)
			{
				FreeLibrary(handle);
				win32_file_delete(fileInfo->prefix, fileInfo->path);
			}
		}
	}

	return true;
}

// Entry point

static void update_and_render_app(AppInterface* app, InputState* input, GfxInterface* gfx, b32 exitForced)
{
	if(exitForced)
	{
		app->state = AppState_ExitForced;
	}
	else if(g_interrupted)
	{
		debug_log(OsDbgMsg_Info, STR("Interrupted"));
		app->state    = AppState_ExitRequested;
		g_interrupted = false;
	}

	RECT windowRect;
	GetClientRect(g_mainWindow, &windowRect);

	AppDisplayInfo display;
	display.width       = windowRect.right - windowRect.left;
	display.height      = windowRect.bottom - windowRect.top;
	display.scaleFactor = 1.0f;

	const b32 skipRendering = !gfx_begin_frame(gfx, display.width, display.height, display.scaleFactor);

	app->updateAndRender(app, input, &display, skipRendering ? NULL : gfx);

	if(!skipRendering)
		gfx_end_frame(gfx);

	// updateAndRender might change the state back to running but if exitForced we always want to quit no matter what
	if(exitForced)
		app->state = AppState_Running;

	input_new_frame(input);
}

#ifdef NO_CRT
#define NO_DLLMAIN
#include "lel/crt.c"

static void argv_make(int* argc, char*** argv)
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

#ifdef COMPILER_MSVC
int STDCALL mainCRTStartup(void)
{
#elif defined(COMPILER_GCC)
int __main(void)
{
#endif
	int argc = 0;
	char** argv = NULL;
	argv_make(&argc, &argv);
#else
int main(int argc, char** argv)
{
#endif
	SetConsoleCtrlHandler(signal_handler, true);

	if(!win32_interface_init())
	{
		win32_msg_user(OsMsg_Fatal, STR("Failed to initialize win32 os layer"));
		return 1;
	}

	OsFileInfo initCfgFile = {0};
	initCfgFile.prefix = OsPath_Base;
	initCfgFile.path   = STR("init.cfg");
	os_cfg_read(&g_win32, &argc, &argv, &initCfgFile, &g_config);

	AppInterface         app       = {0};
	ModuleInfo           appModule = {.name = g_config.app};

	if(!app_module_reload(&appModule, &app))
	{
		win32_msg_user(OsMsg_Fatal, STR("Failed to load app"));
		return 1;
	}

	if(!app_paths_setup(app.name))
	{
		win32_msg_user(OsMsg_Fatal, STR("Failed to set up the application specific paths"));
		return 1;
	}

	debug_logf_w(OsDbgMsg_Info, STR("Base path: %1"), g_basePath);
	debug_logf_w(OsDbgMsg_Info, STR("User path: %1"), g_userPath);
	debug_logf_w(OsDbgMsg_Info, STR("Save path: %1"), g_savePath);
	debug_logf_w(OsDbgMsg_Info, STR("Temp path: %1"), g_tempPath);
	debug_logf_w(OsDbgMsg_Info, STR("Curr path: %1"), g_currPath);

	// Read config again from the user directory now that the path is initialized
	initCfgFile.prefix = OsPath_User;
	os_cfg_read(&g_win32, NULL, NULL, &initCfgFile, &g_config);

	ASSERT(g_win32.physMem > 0);
#if POINTER_SIZE == 4
	usize memorySize =
		(usize)MIN((u64)U32_MAX,
		           g_Config.memory > 0 ? g_Config.memory : g_Win32.physicalMemory);
#else
	usize memorySize = g_config.memory > 0 ? g_config.memory : g_win32.physMem;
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
		win32_msg_user(OsMsg_Fatal, STR("Failed to reserve memory"));
		return 1;
	}

	Str       startupError = {0};
	AppStartupInfo startupInfo  = {.windowWidth = 800, .windowHeight = 600};
	AppOsInfo    osInfo        = {&g_win32, argv, (u32)argc, memory, memorySize};

	if(!app.startup(&app, &osInfo, &startupInfo, &startupError))
	{
		win32_msg_user(OsMsg_Fatal, startupError.len > 0 ? startupError : STR("Failed to initialize app"));
		return 1;
	}

	const usize appMemorySize = ALIGN_UP(startupInfo.memoryBudget, g_win32.pageSize);

	if(appMemorySize > memorySize)
	{
		win32_msg_user(OsMsg_Fatal, STR("Application requested more than the available memory"));
		return 1;
	}

	if(startupInfo.appType == App_GUI)
	{
#if !DEBUG
		FreeConsole();
#endif
		load_user32_functions();

		InputState     input        = {0};
		GfxInterface   gfx          = {0};
		ModuleInfo     renderModule = {.name = g_config.renderer};
		WindowUserData windowData   = {.app = &app, .input = &input, .gfx = &gfx};

		g_mainWindow = win32_main_window_create(
			startupInfo.windowTitle.len > 0 ? startupInfo.windowTitle : app.name,
			startupInfo.windowWidth,
			startupInfo.windowHeight,
			&windowData);

		render_module_reload(&renderModule, &gfx);

		const usize rendererMemorySize = memorySize - appMemorySize;
		void*       memoryRenderer     = (u8*)memory + appMemorySize;

		startupError = (Str){0};

		if(!gfx_init(&gfx, g_mainWindow, memoryRenderer, rendererMemorySize, &g_win32, &startupError))
		{
			win32_msg_user(OsMsg_Fatal, startupError.len > 0 ? startupError : STR("Failed to initialize renderer"));
			return 1;
		}

		debug_log(OsDbgMsg_Info, STR("Entering main loop"));

		while(app.state == AppState_Running)
		{
			app.wasReloaded = app_module_reload(&appModule, &app);
			gfx.wasReloaded = render_module_reload(&renderModule, &gfx);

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

			update_and_render_app(&app, &input, &gfx, exitForced);

			if(exitForced)
				break;
		}

		debug_log(OsDbgMsg_Info, STR("Exiting main loop"));
		gfx_shutdown(&gfx);
		DestroyWindow(g_mainWindow);
	}

	debug_log(OsDbgMsg_Info, STR("Shutting down"));
	app.shutdown(&app);

	// Clean temporary dlls
	win32_file_find_matching(OsPath_Temp, STR("Lel/TmpModules/"), STR("*.dll"), clean_dlls_callback, NULL);
	ExitProcess((UINT)app.exitCode);
}

#ifdef STATIC_BUILD
#include "lel/build.c"
#else
#include "lel/os.c"
#include "lel/input.c"
#include "lel/str.c"
#endif

// Force use of dedicated gpu
EXPORT DWORD NvOptimusEnablement = 1;
EXPORT DWORD AmdPowerXpressRequestHighPerformance = 1;
