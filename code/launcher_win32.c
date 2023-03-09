#include "lel/input.h"
#include "lel/win32.h"
#include "lel/render.h"
#include "lel/memory.h"
#include "lel/string.h"
#include "lel/platform.h"
#include "lel/application.h"

// Globals

static struct platform_interface g_Win32Platform;

static wchar_t                   g_BaseDirectory[MAX_PATH];
static wchar_t                   g_UserDirectory[MAX_PATH];
static wchar_t                   g_SaveDirectory[MAX_PATH];
static wchar_t                   g_TempDirectory[MAX_PATH];
static wchar_t                   g_CurrDirectory[MAX_PATH];

static HKL                       g_USKeyboardLayout;
static enum_keyboard_key         g_KeysByKeyCode[256]; // Mapping between windows key codes and enum_keyboard_key

static u64                       g_TimerFrequency;

static b32                       g_InterruptedR;

#define WIN32_FUNC(name, ret, args) static ret(WINAPI*name)args;
USER32_FUNCS
#undef WIN32_FUNC

// Helpers

#define WM_WINDOW_CLOSED (WM_USER + 1)

#if DEBUG || defined(DEBUG_OUTPUT)
	#define DEBUG_PRINTW(msg) OutputDebugStringW(msg)
	#define DEBUG_PRINTA(msg) OutputDebugStringA(msg)
#else
	#define DEBUG_PRINTW(msg)
	#define DEBUG_PRINTA(msg)
#endif

struct window_user_data{
	struct application_interface* App;
	struct input_state*           Input;
	struct render_interface*      Renderer;
	enum_fullscreen_mode          FullscreenMode;
	b32                           WasMaximized;
	RECT                          Rect;
	wchar_t                       LowSurrogate;
};

static b32 ConvertToWindowsPath(struct string Path, wchar_t* Buffer, DWORD BufferSize){
	if(Path.Length == 0){
		*Buffer = L'\0';

		return true;
	}else if(Path.Length >= BufferSize){
		DEBUG_PRINTW(L"ConvertToWindowsPath: Buffer size not large enough\n");
		return false;
	}

	int PathLen = MultiByteToWideChar(CP_UTF8, 0, (const char*)Path.Data, (int)Path.Length, Buffer, BufferSize);

	if(PathLen){
		Buffer[PathLen] = L'\0';

		for(wchar_t* c = Buffer; *c; ++c){
			if(*c == L'/')
				*c = L'\\';
		}

		return true;
	}

	DEBUG_PRINTW(L"ConvertToWindowsPath: MultiByteToWideChar failed\n");

	return false;
}

static usize WideStringLength(const wchar_t* Str){
	usize Result = 0;

	while(*(Str++))
		++Result;

	return Result;
}

static b32 AssemblePath(enum_platform_dir_prefix Prefix, struct string Path, wchar_t* Buffer, DWORD BufferSize){
	if(Prefix != PlatformDirPrefix_None && !PlatformIsSafeRelativePath(Path)){
		ASSERT(!"Unsafe relative path");
		DEBUG_PRINTW(L"AssemblePath: Unsafe relative path -");
		return false;
	}

	const wchar_t* BasePath = NULL;

	switch(Prefix){
	case PlatformDirPrefix_None:
		BasePath = L"";
		break;
	case PlatformDirPrefix_Base:
		BasePath = g_BaseDirectory;
		break;
	case PlatformDirPrefix_User:
		BasePath = g_UserDirectory;
		break;
	case PlatformDirPrefix_Save:
		BasePath = g_SaveDirectory;
		break;
	case PlatformDirPrefix_Temp:
		BasePath = g_TempDirectory;
		break;
	case PlatformDirPrefix_Curr:
		BasePath = g_CurrDirectory;
	}

	DWORD Len = (DWORD)WideStringLength(BasePath);

	if(BufferSize <= Len){
		DEBUG_PRINTW(L"AssemblePath: Buffer not large enough\n");
		return false;
	}

	CopyMemory(Buffer, BasePath, Len * sizeof(wchar_t));
	Buffer[Len] = '\0';

	if(!ConvertToWindowsPath(Path, Buffer + Len, BufferSize - Len))
		return false;

	return true;
}

/*
 * Windowing
 */

static void SetWindowUserData(HWND Window, struct window_user_data* UserData){
	SetWindowLongPtrW(Window, GWLP_USERDATA, (LONG_PTR)UserData);
	SetWindowPos(Window, NULL, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOOWNERZORDER | SWP_NOREDRAW | SWP_NOSIZE);
}

static struct window_user_data* GetWindowUserData(HWND Window){
	return (struct window_user_data*)GetWindowLongPtrW(Window, GWLP_USERDATA);
}

static void UpdateAndRenderApplication(struct application_interface* App, struct input_state* Input, struct render_interface* Renderer, b32 ExitForced, b32 AppWasReloaded);

static WINDOW_PROC(WindowProc){
	struct window_user_data* WindowData = GetWindowUserData(hWnd);
	struct application_interface* App = WindowData ? WindowData->App : NULL;
	struct input_state* Input = WindowData ? WindowData->Input : NULL;

	switch(Msg){
	case WM_INPUT:
		if(App && Input){
			RAWINPUT RawInput;
			UINT RawInputSize = sizeof(RawInput);

			if(GET_RAWINPUT_CODE_WPARAM(wParam) != RIM_INPUT)
				return 0;

			if(GetRawInputData((HRAWINPUT)(lParam), RID_INPUT, &RawInput, &RawInputSize, sizeof(RAWINPUTHEADER)) != (UINT)-1){
				if(RawInput.header.dwType == RIM_TYPEKEYBOARD){
					const RAWKEYBOARD* Keyboard = &RawInput.data.keyboard;
					UINT ScanCode = Keyboard->MakeCode;
					UINT KeyCode = Keyboard->VKey;
					BOOL IsExtendedKey = (Keyboard->Flags & RI_KEY_E0) != 0;

					if(KeyCode == 0xFF){
						DefWindowProcW(hWnd, Msg, wParam, lParam);

						return 0;
					}

					if((Keyboard->Flags & RI_KEY_E1) != 0){
						if(KeyCode == VK_PAUSE)
							ScanCode = 0x45;
						else
							ScanCode = MapVirtualKeyW(KeyCode, MAPVK_VK_TO_VSC);
					}

					if(KeyCode == VK_SHIFT){ // Differentiate between left and right shift
						KeyCode = MapVirtualKeyW(ScanCode, MAPVK_VSC_TO_VK_EX);
					}else if(IsExtendedKey){ // Extended key: take the other version of the key on the right side of the keyboard
						switch(KeyCode){
						case VK_CONTROL: KeyCode = VK_RCONTROL;  break;
						case VK_MENU:    KeyCode = VK_RMENU;     break;
						case VK_RETURN:  KeyCode = VK_SEPARATOR; break;
						default:
							break;
						}
					}else{ // Non-extended key: translate to vk on standard us layout using the scan code
						switch(KeyCode){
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
							   (KeyCode >= VK_OEM_4 && KeyCode <= VK_OEM_8)){
								UINT k = MapVirtualKeyExW(ScanCode, MAPVK_VSC_TO_VK, g_USKeyboardLayout);

								if(k != 0)
									KeyCode = k;
							}
						}
					}

					if(KeyCode < ARRAY_COUNT(g_KeysByKeyCode))
						Input->Keys[g_KeysByKeyCode[KeyCode]] = (Keyboard->Flags & RI_KEY_BREAK) == 0;
				}else if(RawInput.header.dwType == RIM_TYPEMOUSE){
					const RAWMOUSE* Mouse = &RawInput.data.mouse;

					// Buttons

					if(Mouse->usButtonFlags & RI_MOUSE_LEFT_BUTTON_DOWN)
						Input->Buttons[MouseButton_Left] = true;
					else if(Mouse->usButtonFlags & RI_MOUSE_LEFT_BUTTON_UP)
						Input->Buttons[MouseButton_Left] = false;

					if(Mouse->usButtonFlags & RI_MOUSE_RIGHT_BUTTON_DOWN)
						Input->Buttons[MouseButton_Right] = true;
					else if(Mouse->usButtonFlags & RI_MOUSE_RIGHT_BUTTON_UP)
						Input->Buttons[MouseButton_Right] = false;

					if(Mouse->usButtonFlags & RI_MOUSE_MIDDLE_BUTTON_DOWN)
						Input->Buttons[MouseButton_Middle] = true;
					else if(Mouse->usButtonFlags & RI_MOUSE_MIDDLE_BUTTON_UP)
						Input->Buttons[MouseButton_Middle] = false;

					if(Mouse->usButtonFlags & RI_MOUSE_BUTTON_4_DOWN)
						Input->Buttons[MouseButton_Extra1] = true;
					else if(Mouse->usButtonFlags & RI_MOUSE_BUTTON_4_UP)
						Input->Buttons[MouseButton_Extra1] = false;

					if(Mouse->usButtonFlags & RI_MOUSE_BUTTON_5_DOWN)
						Input->Buttons[MouseButton_Extra2] = true;
					else if(Mouse->usButtonFlags & RI_MOUSE_BUTTON_5_UP)
						Input->Buttons[MouseButton_Extra2] = false;

					// Wheel

					if(Mouse->usButtonFlags & RI_MOUSE_WHEEL)
						Input->VerticalScroll = (f32)(SHORT)Mouse->usButtonData / (f32)WHEEL_DELTA;

					// Movement

					if((Mouse->usFlags & MOUSE_MOVE_ABSOLUTE) == MOUSE_MOVE_ABSOLUTE){
						b32 IsVirtualDesktop = (Mouse->usFlags & MOUSE_VIRTUAL_DESKTOP) == MOUSE_VIRTUAL_DESKTOP;
						int Width = GetSystemMetrics(IsVirtualDesktop ? SM_CXVIRTUALSCREEN : SM_CXSCREEN);
						int Height = GetSystemMetrics(IsVirtualDesktop ? SM_CYVIRTUALSCREEN : SM_CYSCREEN);
						f32 X = ((f32)Mouse->lLastX / 65535.0f) * (f32)Width;
						f32 Y = ((f32)Mouse->lLastY / 65535.0f) * (f32)Height;

						static f32 PrevX = -1.0f;
						static f32 PrevY = -1.0f;

						if(PrevX >= 0.0f){ // Prevent initial high relative movement
							Input->RelMouseX = X - PrevX;
							Input->RelMouseY = Y - PrevY;
						}

						PrevX = X;
						PrevY = Y;
					}else if(Mouse->lLastX != 0 || Mouse->lLastY != 0){
						Input->RelMouseX = (f32)Mouse->lLastX;
						Input->RelMouseY = (f32)Mouse->lLastY;
					}
				}
			}

			DefWindowProcW(hWnd, Msg, wParam, lParam);
		}

		return 0;
	case WM_MOUSEMOVE:
		if(App && Input){
			Input->MouseX = MAX(GET_X_LPARAM(lParam), 0);
			Input->MouseY = MAX(GET_Y_LPARAM(lParam), 0);
		}

		return 0;
	case WM_CHAR:
		{
			wchar_t WideChar[2];
			int     WideCharCount = 0;

			if(WindowData){
				wchar_t InputChar = LOWORD(wParam);

				if(IS_LOW_SURROGATE(InputChar)){
					WindowData->LowSurrogate = InputChar;
					InputChar = 0;
				}else if(IS_HIGH_SURROGATE(InputChar)){
					if(IS_SURROGATE_PAIR(WindowData->LowSurrogate, InputChar)){
						WideChar[0] = WindowData->LowSurrogate;
						WideChar[1] = InputChar;
						WideCharCount = 2;
					}
				}else{
					WideChar[0] = InputChar;
					WideCharCount = 1;
					WindowData->LowSurrogate = 0;
				}
			}

			if(App && Input && WideCharCount > 0){
				int BufferSize = (int)sizeof(Input->Chars) - (int)Input->CharCount;

				if(BufferSize > 0){
					Input->CharCount += WideCharToMultiByte(CP_UTF8,
					                                        0,
					                                        WideChar,
					                                        WideCharCount,
					                                        (char*)&Input->Chars[Input->CharCount],
					                                        BufferSize,
					                                        NULL,
					                                        NULL);
				}
			}
		}

		return 0;
	case WM_PAINT:
		if(WindowData)
			UpdateAndRenderApplication(WindowData->App, WindowData->Input, WindowData->Renderer, false, false);

		break;
	case WM_ACTIVATEAPP:
		if(WindowData){
			if(wParam){ // Gained focus
				App->OnEvent(WindowData->App, AppEvent_GainedFocus);

				enum_fullscreen_mode Mode = RendererGetFullscreenMode(WindowData->Renderer);

				if(Mode != WindowData->FullscreenMode){
					if(WindowData->WasMaximized){ // Only restore window if it was manually maximized when focus was lost
						SetWindowPos(hWnd, NULL, WindowData->Rect.left, WindowData->Rect.top, 0, 0, SWP_NOSIZE); // Restore position
						ShowWindow(hWnd, SW_RESTORE);
					}

					RendererSetFullscreenMode(WindowData->Renderer, WindowData->FullscreenMode);
				}
			}else{ // Lost focus
				App->OnEvent(WindowData->App, AppEvent_LostFocus);

				WindowData->FullscreenMode = RendererGetFullscreenMode(WindowData->Renderer);

				if(WindowData->FullscreenMode == Fullscreen_Exclusive)
					RendererSetFullscreenMode(WindowData->Renderer, Fullscreen_None);

				// Lost focus while in exclusive fullscreen so maximize the window
				if(!IsZoomed(hWnd) && WindowData->FullscreenMode == Fullscreen_Exclusive){
					GetWindowRect(hWnd, &WindowData->Rect);
					SetWindowPos(hWnd, NULL, 0, 0, 0, 0, SWP_NOSIZE); // Move window to screen corner to reduce visual flicker
					ShowWindow(hWnd, SW_SHOWMAXIMIZED);
					WindowData->WasMaximized = true;
				}else{
					WindowData->WasMaximized = false;
				}
			}
		}

		return 0;
	case WM_CLOSE:
		PostMessageW(hWnd, WM_WINDOW_CLOSED, 0, 0);
		return 0;
	case WM_DESTROY:
		return 0;
	}

	return DefWindowProcW(hWnd, Msg, wParam, lParam);
}

#define MAIN_WINDOWCLASS_NAME L"LelMainWindow"

static HWND CreateWindow(struct string Title, u32 Width, u32 Height, b32 Maximize, struct window_user_data* UserData){
	static b32 WindowClassRegistered = false;

	if(!WindowClassRegistered){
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

	TitleW[TitleLen] = L'\0';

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

	ShowWindow(Window, Maximize ? SW_MAXIMIZE : SW_SHOWNORMAL); // NOTE: Initial call to ShowWindow ignores the second parameter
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
 * Win32 platform interface
 */

static PLATFORM_RESERVE_MEMORY(Win32ReserveMemory){
	return VirtualAlloc(NULL, Size, MEM_RESERVE, PAGE_NOACCESS);
}

static PLATFORM_COMMIT_MEMORY(Win32CommitMemory){
	VirtualAlloc(Ptr, Size, MEM_COMMIT, PAGE_READWRITE);
}

static PLATFORM_DECOMMIT_MEMORY(Win32DecommitMemory){
	VirtualFree(Ptr, Size, MEM_DECOMMIT);
}

static PLATFORM_FREE_MEMORY(Win32FreeMemory){
	UNUSED(Size);
	VirtualFree(Ptr, 0, MEM_RELEASE);
}

static PLATFORM_CREATE_DIRECTORY(Win32CreateDirectory){
	wchar_t PathBuffer[MAX_PATH_LENGTH];

	if(AssemblePath(Prefix, Path, PathBuffer, ARRAY_COUNT(PathBuffer))){
		for(wchar_t* p = PathBuffer; *p; ++p){
			while(*p && *p != L'/' && *p != L'\\')
				++p;

			wchar_t curr = *p;

			*p = L'\0';

			DWORD attributes = GetFileAttributesW(PathBuffer);

			if(attributes == INVALID_FILE_ATTRIBUTES || (attributes & FILE_ATTRIBUTE_DIRECTORY) == 0){
				if(!CreateDirectoryW(PathBuffer, NULL))
					return false;
			}

			*p = curr;
		}
	}

	return true;
}

static PLATFORM_FIND_FILE(Win32FindFile){
	wchar_t PathBuffer[MAX_PATH_LENGTH];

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

static PLATFORM_FIND_MATCHING_FILES(Win32FindMatchingFiles){
	wchar_t TempPath[MAX_PATH_LENGTH];

	if(!AssemblePath(Prefix, Path, TempPath, ARRAY_COUNT(TempPath)))
		return;

	usize DirPathLen = WideStringLength(TempPath);

	if(TempPath[DirPathLen] != '\\'){
		if(DirPathLen + 2 >= ARRAY_COUNT(TempPath))
			return;

		TempPath[DirPathLen++] = '\\';
		TempPath[DirPathLen] = '\0';
	}

	if(!ConvertToWindowsPath(Pattern, TempPath + DirPathLen, ARRAY_COUNT(TempPath) - DirPathLen))
		return;

	WIN32_FIND_DATAW FindData;
	HANDLE FindHandle = FindFirstFileW(TempPath, &FindData);

	if(FindHandle != INVALID_HANDLE_VALUE){
		u8 FilePathBufferData[MAX_PATH_LENGTH];
		struct string_buffer FilePathBuffer = STR_BUFFER(FilePathBufferData);
		struct string BasePath = ConcatenatePaths(Path, STR(""), &FilePathBuffer);

		do{
			if((FindData.cFileName[0] == '.' && FindData.cFileName[1] == '\0') || (FindData.cFileName[0] == '.' && FindData.cFileName[1] == '.' && FindData.cFileName[2] == '\0'))
				continue;

			if(!WideCharToMultiByte(CP_UTF8, 0, FindData.cFileName, -1, (char*)FilePathBufferData + BasePath.Length, ARRAY_COUNT(FilePathBufferData) - BasePath.Length, NULL, NULL))
				continue;

			struct platform_file_info FileInfo;
			FileInfo.Prefix = Prefix;
			FileInfo.Path = MakeString(BasePath.Data, BasePath.Length + CStringLength((const char*)BasePath.Data + BasePath.Length));
			FileInfo.Flags = (FindData.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) ? FileInfo_Directory : 0;
			FileInfo.Size = ((u64)FindData.nFileSizeHigh << 32) | FindData.nFileSizeLow;
			FileInfo.LastModified = ((u64)FindData.ftLastWriteTime.dwHighDateTime << 32) | FindData.ftLastWriteTime.dwLowDateTime;

			if(!Callback(&FileInfo, UserData))
				break;
		}while(FindNextFileW(FindHandle, &FindData));

		FindClose(FindHandle);
	}
}

static PLATFORM_REAL_PATH(Win32RealPath){
	wchar_t TempPath[MAX_PATH_LENGTH];
	struct string Result = {0};

	if(AssemblePath(Prefix, Path, TempPath, ARRAY_COUNT(TempPath))){
		wchar_t RealPath[MAX_PATH_LENGTH];

		if(GetFullPathNameW(TempPath, ARRAY_COUNT(RealPath), RealPath, NULL)){
			u8* Data = Buffer->Data + Buffer->Used;
			int Len = WideCharToMultiByte(CP_UTF8, 0, RealPath, (int)WideStringLength(RealPath), (char*)Data, (int)MIN(Buffer->Size - Buffer->Used, I32_MAX), NULL, NULL);

			if(Len > 0)
				Result = MakeString(Data, Len);
		}
	}

	return Result;
}

static PLATFORM_OPEN_FILE(Win32OpenFile){
	wchar_t PathBuffer[MAX_PATH_LENGTH];
	struct platform_file_handle File = {0};

	if(AssemblePath(Prefix, Path, PathBuffer, ARRAY_COUNT(PathBuffer))){
		DWORD Access;
		DWORD Create;

		if(Mode == PlatformFile_Read){
			Access = GENERIC_READ;
			Create = OPEN_EXISTING;
		}else{
			Access = GENERIC_WRITE;
			Create = CREATE_ALWAYS;
		}

		HANDLE FileHandle = CreateFileW(PathBuffer, Access, FILE_SHARE_READ, NULL, Create, FILE_ATTRIBUTE_NORMAL, NULL);

		if(FileHandle != INVALID_HANDLE_VALUE){
			if(Mode == PlatformFile_WriteAppend)
				SetFilePointerEx(FileHandle, (LARGE_INTEGER){0}, NULL, FILE_END);

			File.PlatformHandle = FileHandle;
			File.IsValid = true;
		}
	}

	return File;
}

static PLATFORM_CLOSE_FILE(Win32CloseFile){
	if(File->IsValid){
		CloseHandle((HANDLE)File->PlatformHandle);
		File->IsValid = false;
	}
}

static PLATFORM_READ_FILE(Win32ReadFile){
	if(!File->IsValid)
		return false;

	DWORD NumRead;

	do{
		DWORD ReadSize = Size > U32_MAX ? U32_MAX : (DWORD)Size;

		Size -= ReadSize;

		if(!ReadFile((HANDLE)File->PlatformHandle, Buffer, ReadSize, &NumRead, NULL))
			return false;

		Buffer = (u8*)Buffer + ReadSize;
	}while(Size > 0);

	return true;
}

static PLATFORM_WRITE_FILE(Win32WriteFile){
	if(!File->IsValid)
		return false;

	DWORD NumWritten;

	do{
		DWORD WriteSize = Size > U32_MAX ? U32_MAX : (DWORD)Size;

		Size -= WriteSize;

		if(!WriteFile((HANDLE)File->PlatformHandle, Data, WriteSize, &NumWritten, NULL))
			return false;

		Data = (u8*)Data + WriteSize;
	}while(Size > 0);

	return true;
}

static PLATFORM_FILE_POS(Win32FilePos){
	if(!File->IsValid)
		return false;

	LARGE_INTEGER Pos;

	SetFilePointerEx((HANDLE)File->PlatformHandle, (LARGE_INTEGER){0}, &Pos, FILE_CURRENT);

	return (usize)Pos.QuadPart;
}

static PLATFORM_SET_FILE_POS(Win32SetFilePos){
	if(!File->IsValid)
		return false;

	LARGE_INTEGER NewPos = {0};

	NewPos.QuadPart = (LONGLONG)Pos;

	return SetFilePointerEx((HANDLE)File->PlatformHandle, NewPos, NULL, FILE_BEGIN) != 0;
}

static PLATFORM_COPY_FILE(Win32CopyFile){
	wchar_t SrcPathBuffer[MAX_PATH_LENGTH];
	wchar_t DstPathBuffer[MAX_PATH_LENGTH];

	if(!AssemblePath(SrcPrefix, SrcPath, SrcPathBuffer, ARRAY_COUNT(SrcPathBuffer)))
		return false;

	if(!AssemblePath(DstPrefix, DstPath, DstPathBuffer, ARRAY_COUNT(DstPathBuffer)))
		return false;

	return CopyFileW(SrcPathBuffer, DstPathBuffer, false) != false;
}

static PLATFORM_DELETE_FILE(Win32DeleteFile){
	wchar_t PathBuffer[MAX_PATH_LENGTH];

	if(!AssemblePath(Prefix, Path, PathBuffer, ARRAY_COUNT(PathBuffer)))
		return false;

	WIN32_FILE_ATTRIBUTE_DATA Attributes;

	if(GetFileAttributesExW(PathBuffer, GetFileExInfoStandard, &Attributes)){
		if((Attributes.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) != 0)
			return RemoveDirectoryW(PathBuffer) != false;

		return DeleteFileW(PathBuffer) != false;
	}

	return false;
}

static PLATFORM_NANOSECONDS(Win32Nanoseconds){
	LARGE_INTEGER Count;

	QueryPerformanceCounter(&Count);

	return (u64)Count.QuadPart * 1000000000ULL / g_TimerFrequency;
}

static PLATFORM_CONSOLE_MESSAGE(Win32ConsoleMessage){
	HANDLE OutHandle = GetStdHandle(Type == PlatformConsole_Stdout ? STD_OUTPUT_HANDLE : STD_ERROR_HANDLE);
	DWORD Mode;
	BOOL RedirectedToFile = !GetConsoleMode(OutHandle, &Mode);

	if(RedirectedToFile){
		WriteFile(OutHandle, Message.Data, (DWORD)Message.Length, NULL, NULL);
	}else{
		wchar_t MsgW[4096];
		usize BufferSize = ARRAY_COUNT(MsgW);

		while(Message.Length > 0){
			usize TempLen = MIN(Message.Length, BufferSize);

			// Make sure the buffer does not end with a partial utf8 character
			if((Message.Data[TempLen - 1] & 0xC0) == 0x80 || Utf8CharSize(Message.Data[TempLen - 1]) > 1){
				while(TempLen > 0 && (Message.Data[TempLen] & 0xC0) == 0x80)
					--TempLen;
			}

			int MsgLen = MultiByteToWideChar(CP_UTF8, 0, (const char*)Message.Data, (int)Message.Length, MsgW, ARRAY_COUNT(MsgW));

			if(MsgLen > 0)
				WriteConsoleW(OutHandle, MsgW, MsgLen, NULL, NULL);

			Message.Length -= TempLen;
			Message.Data += TempLen;
		}
	}
}

static PLATFORM_USER_MESSAGE(Win32UserMessage){
	wchar_t MsgW[1024];
	int MsgLen = MultiByteToWideChar(CP_UTF8, 0, (const char*)Message.Data, (int)Message.Length, MsgW, ARRAY_COUNT(MsgW) - 1);

	MsgW[MsgLen] = L'\0';

	DEBUG_PRINTW(MsgW);
	DEBUG_PRINTW(L"\n");

	if(MessageBoxW){
		UINT MessageBoxType = MB_OK;

		switch(Type){
		case PlatformMessage_Warning:
			MessageBoxType |= MB_ICONWARNING;
			break;
		case PlatformMessage_Error:
		case PlatformMessage_FatalError:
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

	if(Type == PlatformMessage_FatalError)
		ExitProcess(1);
}

static PLATFORM_SLEEP(Win32Sleep){
	Sleep(Milliseconds);
}

static PLATFORM_GET_TIME(Win32GetLocalTime){
	SYSTEMTIME SystemTime;

	GetLocalTime(&SystemTime);

	DateTime->DayOfWeek   = SystemTime.wDayOfWeek;
	DateTime->Year        = SystemTime.wYear;
	DateTime->Month       = SystemTime.wMonth;
	DateTime->Day         = SystemTime.wDay;
	DateTime->Hour        = SystemTime.wHour;
	DateTime->Minute      = SystemTime.wMinute;
	DateTime->Second      = SystemTime.wSecond;
	DateTime->Millisecond = SystemTime.wMilliseconds;
}

static PLATFORM_CREATE_MUTEX(Win32CreateMutex){
	HANDLE Mutex = CreateMutexW(NULL, false, NULL);

	*Handle = (platform_mutex_handle)Mutex;

	return Mutex != NULL;
}

static PLATFORM_DESTROY_MUTEX(Win32DestroyMutex){
	CloseHandle((HANDLE)Mutex);
}

static PLATFORM_LOCK_MUTEX(Win32LockMutex){
	WaitForSingleObject((HANDLE)Mutex, INFINITE);
}

static PLATFORM_UNLOCK_MUTEX(Win32UnlockMutex){
	ReleaseMutex((HANDLE)Mutex);
}

static PLATFORM_SWITCH_RENDERER(Win32SwitchRenderer){
	UNUSED(Renderer);
	UNUSED(NewRendererName);

	return false;
}

/*
 * Initialization
 */

static b32 InitializeWin32PlatformLayer(void){
	// Initialize timer

	LARGE_INTEGER Freq;

	QueryPerformanceFrequency(&Freq);
	g_TimerFrequency = (u64)Freq.QuadPart;

	SYSTEM_INFO SystemInfo;
	MEMORYSTATUSEX MemoryStatus;

	MemoryStatus.dwLength = sizeof(MEMORYSTATUSEX);

	GetSystemInfo(&SystemInfo);
	GlobalMemoryStatusEx(&MemoryStatus);

	// Initialize functions

	g_Win32Platform.PageSize          = SystemInfo.dwPageSize;
	g_Win32Platform.PhysicalMemory    = MemoryStatus.ullTotalPhys;
	g_Win32Platform.ProcessorCount    = SystemInfo.dwNumberOfProcessors;
	g_Win32Platform.ReserveMemory     = Win32ReserveMemory;
	g_Win32Platform.CommitMemory      = Win32CommitMemory;
	g_Win32Platform.DecommitMemory    = Win32DecommitMemory;
	g_Win32Platform.FreeMemory        = Win32FreeMemory;
	g_Win32Platform.CreateDirectory   = Win32CreateDirectory;
	g_Win32Platform.FindFile          = Win32FindFile;
	g_Win32Platform.FindMatchingFiles = Win32FindMatchingFiles;
	g_Win32Platform.RealPath          = Win32RealPath;
	g_Win32Platform.OpenFile          = Win32OpenFile;
	g_Win32Platform.CloseFile         = Win32CloseFile;
	g_Win32Platform.ReadFile          = Win32ReadFile;
	g_Win32Platform.WriteFile         = Win32WriteFile;
	g_Win32Platform.FilePos           = Win32FilePos;
	g_Win32Platform.SetFilePos        = Win32SetFilePos;
	g_Win32Platform.CopyFile          = Win32CopyFile;
	g_Win32Platform.DeleteFile        = Win32DeleteFile;
	g_Win32Platform.Nanoseconds       = Win32Nanoseconds;
	g_Win32Platform.ConsoleMessage    = Win32ConsoleMessage;
	g_Win32Platform.UserMessage       = Win32UserMessage;
	g_Win32Platform.Sleep             = Win32Sleep;
	g_Win32Platform.GetLocalTime      = Win32GetLocalTime;
	g_Win32Platform.CreateMutex       = Win32CreateMutex;
	g_Win32Platform.DestroyMutex      = Win32DestroyMutex;
	g_Win32Platform.LockMutex         = Win32LockMutex;
	g_Win32Platform.UnlockMutex       = Win32UnlockMutex;
	g_Win32Platform.SwitchRenderer    = Win32SwitchRenderer;

	// Initialize data and current working directory

	DWORD ModuleNameLength = GetModuleFileNameW(NULL, g_BaseDirectory, ARRAY_COUNT(g_BaseDirectory));

	if(ModuleNameLength == 0)
		return false;

	for(DWORD i = ModuleNameLength - 1; i > 0; --i){
		if(g_BaseDirectory[i] == L'\\'){
			g_BaseDirectory[i + 1] = L'\0';
			break;
		}
	}

	HMODULE Shell32 = LoadLibraryW(L"Shell32.dll");

	ASSERT(Shell32);

	typedef HRESULT(WINAPI*sh_get_known_folder_path)(const GUID*, DWORD, HANDLE, wchar_t**);
	sh_get_known_folder_path SHGetKnownFolderPath = (sh_get_known_folder_path)GetProcAddress(Shell32, "SHGetKnownFolderPath");
	typedef void(WINAPI*co_task_mem_free)(void*);
	co_task_mem_free CoTaskMemFree = NULL;
	HMODULE Ole32 = NULL;
	typedef HRESULT(WINAPI*sh_get_folder_pathw)(HWND, int, HANDLE, DWORD, wchar_t*);
	sh_get_folder_pathw SHGetFolderPathW = NULL;

	if(SHGetKnownFolderPath){
		Ole32 = LoadLibraryW(L"Ole32.dll");

		if(!Ole32)
			return false;

		CoTaskMemFree = (co_task_mem_free)GetProcAddress(Ole32, "CoTaskMemFree");

		if(!CoTaskMemFree)
			return false;
	}else{
		SHGetFolderPathW = (sh_get_folder_pathw)GetProcAddress(Shell32, "SHGetFolderPathW");

		if(!SHGetFolderPathW)
			return false;
	}

	wchar_t PathBuffer[MAX_PATH];
	wchar_t* TempPath;
	usize PathLength;

	if(SHGetKnownFolderPath){
		const GUID FOLDERID_LocalAppData = {0xF1B32785, 0x6FBA, 0x4FCF, {0x9D, 0x55, 0x7B, 0x8E, 0x7F, 0x15, 0x70, 0x91}};

		if(SHGetKnownFolderPath(&FOLDERID_LocalAppData, 0, NULL, &TempPath) != 0)
			return false;
	}else{
		if(SHGetFolderPathW(NULL, 0x1C, NULL, 0, PathBuffer) != 0)
			return false;

		TempPath = PathBuffer;
	}

	PathLength = WideStringLength(TempPath);

	if(PathLength >= ARRAY_COUNT(g_UserDirectory) - 2)
		return false;

	CopyMemory(g_UserDirectory, TempPath, PathLength * sizeof(wchar_t));

	if(g_UserDirectory[PathLength] != L'\\')
		g_UserDirectory[PathLength++] = L'\\';

	if(TempPath != PathBuffer){
		ASSERT(CoTaskMemFree);
		CoTaskMemFree(TempPath);
	}

	if(SHGetKnownFolderPath){
		const GUID FOLDERID_SavedGames = {0x4c5c32ff, 0xbb9d, 0x43b0, {0xb5, 0xb4, 0x2d, 0x72, 0xe5, 0x4e, 0xaa, 0xa4}};

		SHGetKnownFolderPath(&FOLDERID_SavedGames, 0, NULL, &TempPath);
	}else{
		if(SHGetFolderPathW(NULL, 0x5, NULL,50, PathBuffer) != 0)
			return false;

		TempPath = PathBuffer;
	}

	PathLength = WideStringLength(TempPath);

	if(PathLength >= ARRAY_COUNT(g_SaveDirectory) - 2)
		return false;

	CopyMemory(g_SaveDirectory, TempPath, PathLength * sizeof(wchar_t));

	if(g_SaveDirectory[PathLength] != L'\\')
		g_SaveDirectory[PathLength++] = L'\\';

	if(TempPath != PathBuffer){
		ASSERT(CoTaskMemFree);
		CoTaskMemFree(TempPath);
	}

	FreeLibrary(Shell32);

	if(Ole32)
		FreeLibrary(Ole32);

	DWORD TempLen = GetTempPathW(ARRAY_COUNT(g_TempDirectory), g_TempDirectory);

	if(TempLen >= ARRAY_COUNT(g_TempDirectory) - 2)
		return false;

	if(g_TempDirectory[TempLen] != L'\\')
		g_TempDirectory[TempLen] = L'\\';

	DWORD CwdLen = GetCurrentDirectoryW(ARRAY_COUNT(g_CurrDirectory), g_CurrDirectory);

	if(CwdLen == 0 || CwdLen >= ARRAY_COUNT(g_CurrDirectory) - 1)
		return false;

	if(g_CurrDirectory[CwdLen] != L'\\')
		g_CurrDirectory[CwdLen] = L'\\';

	DEBUG_PRINTW(L"Data directory: ");
	DEBUG_PRINTW(BaseDirectory);
	DEBUG_PRINTW(L"\nUser directory: ");
	DEBUG_PRINTW(UserDirectory);
	DEBUG_PRINTW(L"\nSave directory: ");
	DEBUG_PRINTW(SaveDirectory);
	DEBUG_PRINTW(L"\nTemp directory: ");
	DEBUG_PRINTW(TempDirectory);
	DEBUG_PRINTW(L"\nCurr directory: ");
	DEBUG_PRINTW(CurrDirectory);
	DEBUG_PRINTW(L"\n");

	return true;
}

static void LoadUser32Functions(void){
#define WIN32_FUNC(name, ret, args) \
	name = (ret(WINAPI*)args)GetProcAddress(User32, STRINGIFY(name)); \
	if(!name) \
		Win32UserMessage(PlatformMessage_FatalError, STR("Required function not found in user32.dll"));

	HMODULE User32 = LoadLibraryW(L"user32.dll");

	if(!User32)
		Win32UserMessage(PlatformMessage_FatalError, STR("Failed to load user32.dll"));

	USER32_FUNCS
#undef WIN32_FUNC

	// Get us keyboard layout to translate all keys to

	HKL UserKeyboardLayout = GetKeyboardLayout(0);

	g_USKeyboardLayout = LoadKeyboardLayoutW(L"00000409", KLF_NOTELLSHELL);

	ActivateKeyboardLayout(UserKeyboardLayout, 0);

	// Init key code mapping

#define MAP_KEY(key, KeyCode) \
		KeysByKeyCode[KeyCode] = Key_ ## key;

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

static b32 ReloadModule(struct module_info* Module){
	b32 Result = false;
	struct platform_file_info FileInfo;

	if(!Win32FindFile(PlatformDirPrefix_Base, STR("tmp.lock"), &FileInfo)){
		if(Win32FindFile(PlatformDirPrefix_Base, Module->Name, &FileInfo) && (Module->LastModified != FileInfo.LastModified || !Module->Handle)){
			// NOTE: We don't actually call FreeLibrary(Module->Handle) because there might still be active pointers to strings or functions

			u8 TempFileNameBufferData[32];
			struct string_buffer TempFileNameBuffer = STR_BUFFER(TempFileNameBufferData);
			struct string TempFileName = ConcatenateStrings(U64ToString(Win32Nanoseconds(), 10, &TempFileNameBuffer), STR(".dll"), &TempFileNameBuffer);
			struct string DstPath = STR("Lel/TmpModules/");

			u8 ModulePathBufferData[MAX_PATH_LENGTH];
			struct string_buffer ModulePathBuffer = STR_BUFFER(ModulePathBufferData);
			struct string ModulePath = ConcatenatePaths(DstPath, TempFileName, &ModulePathBuffer);

			Win32CreateDirectory(PlatformDirPrefix_Temp, DstPath);
			if(Win32CopyFile(FileInfo.Prefix, FileInfo.Path, PlatformDirPrefix_Temp, ModulePath)){
				wchar_t DllPathBuffer[MAX_PATH];

				if(AssemblePath(PlatformDirPrefix_Temp, ModulePath, DllPathBuffer, ARRAY_COUNT(DllPathBuffer))){
					Module->Handle = LoadLibraryW(DllPathBuffer);
					Module->LastModified = FileInfo.LastModified;
					Result = Module->Handle != NULL;
					DEBUG_PRINTW(L"Loaded module: ");
					DEBUG_PRINTW(DllPathBuffer);
					DEBUG_PRINTW(L"\n");
				}
			}
		}
	}

	return Result;
}

static void ReloadAppModule(struct module_info* AppModule, struct application_interface* Interface){
	if(ReloadModule(AppModule)){
		initialize_application_interface* InitInterface = (initialize_application_interface*)GetProcAddress(AppModule->Handle, "InitializeApplicationInterface");

		if(!InitInterface)
			Win32UserMessage(PlatformMessage_FatalError, STR("InitializeApplicationInterface entry point not found in app module"));

		InitInterface(Interface);
	}

	if(!AppModule->Handle)
		Win32UserMessage(PlatformMessage_FatalError, STR("Unable to load app module"));
}

static void ReloadRenderModule(struct module_info* RenderModule, struct render_interface* Renderer){
	if(ReloadModule(RenderModule)){
		initialize_render_interface* InitInterface = (initialize_render_interface*)GetProcAddress(RenderModule->Handle, "InitializeRenderInterface");

		if(!InitInterface)
			Win32UserMessage(PlatformMessage_FatalError, STR("InitializeRenderInterface entry point not found in render module"));

		InitInterface(Renderer);
	}

	if(!RenderModule->Handle)
		Win32UserMessage(PlatformMessage_FatalError, STR("Unable to load render module"));
}

static BOOL WINAPI SignalHandler(DWORD Signal){
	UNUSED(Signal);
	g_InterruptedR = true;

	return true;
}

static PLATFORM_FILE_INFO_CALLBACK(CleanDllsCallback){
	UNUSED(UserData);

	if(!Win32DeleteFile(FileInfo->Prefix, FileInfo->Path)){
		wchar_t Path[MAX_PATH_LENGTH];

		if(AssemblePath(FileInfo->Prefix, FileInfo->Path, Path, ARRAY_COUNT(Path))){
			HMODULE Handle = GetModuleHandleW(Path);

			if(Handle){
				FreeLibrary(Handle);
				Win32DeleteFile(FileInfo->Prefix, FileInfo->Path);
			}
		}
	}

	return true;
}

// Entry point

static void UpdateAndRenderApplication(struct application_interface* App, struct input_state* Input, struct render_interface* Renderer, b32 ExitForced, b32 AppWasReloaded){
	if(ExitForced){
		App->State = AppState_ExitForced;
	}else if(g_InterruptedR){
		DEBUG_PRINTA("Interrupted");
		App->State = AppState_ExitRequested;
		g_InterruptedR = false;
	}

	App->UpdateAndRender(App, Input, Renderer, AppWasReloaded);

	// UpdateAndRender might change the state back to running but if ExitForced we always want to quit no matter what
	if(ExitForced)
		App->State = AppState_Running;

	Input->CharCount = 0;
}

#ifdef NO_CRT
#define NO_DLLMAIN
#include "lel/crt.c"

static void MakeArgv(int* argc, char*** argv){
	HMODULE Shell32 = LoadLibraryW(L"Shell32.dll");

	if(Shell32){
		typedef wchar_t**(WINAPI*command_line_to_argvw)(const wchar_t*, int*);
		command_line_to_argvw CommandLineToArgvW = (command_line_to_argvw)GetProcAddress(Shell32, "CommandLineToArgvW");

		if(CommandLineToArgvW){
			wchar_t** ArgvW = CommandLineToArgvW(GetCommandLineW(), argc);
			SIZE_T Offset = *argc * sizeof(char*);
			SIZE_T AllocSize = Offset + LocalSize(ArgvW);
			void* Buffer = HeapAlloc(GetProcessHeap(), 0, AllocSize);

			*argv = Buffer; // This is never freed so it stays valid until the process exits

			for(int i = 0; i < *argc; ++i){
				(*argv)[i] = (char*)Buffer + Offset;
				Offset += WideCharToMultiByte(CP_UTF8, 0, ArgvW[i], -1, (*argv)[i], (int)AllocSize - (int)Offset, NULL, NULL);
			}

			LocalFree(ArgvW);
		}

		FreeLibrary(Shell32);
	}
}

#if COMPILER_MSVC
int STDCALL mainCRTStartup(){
#elif COMPILER_GCC
int __main(){
#endif
	int argc = 0;
	char** argv = NULL;

	MakeArgv(&argc, &argv);
#else
int main(int argc, char** argv){
	UNUSED(argc);
	UNUSED(argv);
#endif
	SetConsoleCtrlHandler(SignalHandler, true);

	if(!InitializeWin32PlatformLayer())
		Win32UserMessage(PlatformMessage_FatalError, STR("Failed to initialize win32 platform layer"));

	struct application_interface App = {0};
	struct app_platform_info PlatformInfo = {&g_Win32Platform, (u32)argc, argv, 3, {STR("d3d11"), STR("opengl"), STR("lelgfx")}};
	struct app_startup_info StartupInfo = {.WindowWidth = 800, .WindowHeight = 600};
	struct module_info AppModule = {.Name = STR("app.dll")};

	ReloadAppModule(&AppModule, &App);

	struct string StartupError;

	if(!App.Startup(&App, &PlatformInfo, &StartupInfo, &StartupError))
		Win32UserMessage(PlatformMessage_FatalError, StartupError.Length > 0 ? StartupError : STR("Failed to initialize app"));

	if(StartupInfo.AppType == App_GUI){
#if !DEBUG
		FreeConsole();
#endif
		LoadUser32Functions();

		struct input_state Input = {0};
		struct render_interface Renderer = {0};
		struct module_info RenderModule = {.Name = STR("render_opengl.dll")};
		struct window_user_data WindowData = {.App = &App, .Input = &Input, .Renderer = &Renderer};
		HWND MainWindow = CreateWindow(StartupInfo.WindowTitle, StartupInfo.WindowWidth, StartupInfo.WindowHeight, StartupInfo.MaximizeWindow, &WindowData);

		ReloadRenderModule(&RenderModule, &Renderer);

		if(!RendererStartup(&Renderer, MainWindow, StartupInfo.RendererMemory, &StartupError))
			Win32UserMessage(PlatformMessage_FatalError, StartupError.Length > 0 ? StartupError : STR("Failed to initialize renderer"));

		while(App.State == AppState_Running){
			b32 AppWasReloaded = ReloadAppModule(&AppModule, &App);
			ReloadRenderModule(&RenderModule, &Renderer);

			MSG Msg;
			b32 ExitForced = false;

			while(PeekMessageW(&Msg, NULL, 0, 0, PM_REMOVE)){
				TranslateMessage(&Msg);
				DispatchMessageW(&Msg);

				if(Msg.message == WM_QUIT){ // Cannot recover from WM_QUIT
					ExitForced = true;
					App.State = AppState_ExitForced;
				}else if(Msg.message == WM_WINDOW_CLOSED){
					App.State = AppState_ExitRequested;
				}
			}

			UpdateAndRenderApplication(&App, &Input, &Renderer, ExitForced, AppWasReloaded);

			if(ExitForced)
				break;
		}

		RendererShutdown(&Renderer);
		DestroyWindow(MainWindow);
	}

	App.Shutdown(&App);

	// Clean temporary dlls
	Win32FindMatchingFiles(PlatformDirPrefix_Temp, STR("Lel/TmpModules/"), STR("*.dll"), CleanDllsCallback, NULL);
	ExitProcess((UINT)App.ExitCode);
}

#ifdef STATIC_BUILD
#include "lel/build.c"
#else
#include "lel/platform.c"
#include "lel/string.c"
#endif

// Force use of dedicated gpu
EXPORT DWORD NvOptimusEnablement = 1;
EXPORT DWORD AmdPowerXpressRequestHighPerformance = 1;
