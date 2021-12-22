#include "../win32.h"
#include "../lel.h"

#define APP_SHORT_NAME "Lel"
#define APP_DISPLAY_NAME "Lel Test App"

// Globals

static struct platform_interface Win32Platform;

static wchar_t                   DataDirectory[MAX_PATH];
static wchar_t                   UserDirectory[MAX_PATH];
static wchar_t                   SaveDirectory[MAX_PATH];
static wchar_t                   TempDirectory[MAX_PATH];
static wchar_t                   CurrDirectory[MAX_PATH];

static HKL                       USKeyboardLayout;
static keyboard_key              KeysByKeyCode[256]; // Mapping between windows key codes and keyboard_key

static u64                       TimerFrequency;

static struct input_state        Input;

static b8                        ExitRequested;

static b32                       ErrorMessageBox = true;

#define WIN32_FUNC(name, ret, args) static ret(WINAPI*name)args;
USER32_FUNCS
#undef WIN32_FUNC

// Helpers

struct window_user_data{
	struct application_data* App;
	struct renderer_data*    Renderer;
	fullscreen_mode          FullscreenMode;
	b32                      WasMaximized;
	RECT                     Rect;
};

static b8 ConvertToWindowsPath(struct string Path, wchar_t* Buffer, DWORD BufferSize){
	if(Path.Size == 0){
		*Buffer = L'\0';

		return true;
	}else if(Path.Size >= BufferSize){
		return false;
	}

	if(MultiByteToWideChar(CP_UTF8, 0, Path.Data, (int)Path.Size, Buffer, BufferSize)){
		for(wchar_t* c = Buffer; *c; ++c){
			if(*c == L'/')
				*c = L'\\';
		}

		Buffer[Path.Size] = L'\0';

		return true;
	}

	return false;
}

static mem_size WideStringLength(const wchar_t* Str){
	mem_size Result = 0;

	while(*(Str++))
		++Result;

	return Result;
}

static b8 AssemblePath(platform_directory Directory, struct string Prefix, struct string FileName, wchar_t* Buffer, DWORD BufferSize){
	const wchar_t* BasePath = NULL;

	switch(Directory){
	case PlatformDirectory_None:
		BasePath = L"";
		break;
	case PlatformDirectory_Base:
		BasePath = DataDirectory;
		break;
	case PlatformDirectory_User:
		BasePath = UserDirectory;
		break;
	case PlatformDirectory_Save:
		BasePath = SaveDirectory;
		break;
	case PlatformDirectory_Temp:
		BasePath = TempDirectory;
		break;
	case PlatformDirectory_Curr:
		BasePath = CurrDirectory;
	}

	DWORD Len = (DWORD)WideStringLength(BasePath);

	if(BufferSize <= Len)
		return false;

	CopyMemory(Buffer, BasePath, Len * sizeof(wchar_t));
	Buffer[Len] = '\0';

	if(!ConvertToWindowsPath(Prefix, Buffer + Len, BufferSize - Len))
		return false;

	Len += (DWORD)WideStringLength(Buffer + Len);

	if(Len > 0 && Buffer[Len - 1] != '/' && Buffer[Len - 1] != '\\' && FileName.Size > 0 && FileName.Data[0] != '/'){
		if(Len >= BufferSize)
			return false;

		Buffer[Len] = '\\';
		Buffer[Len + 1] = '\0';
		++Len;
	}

	return ConvertToWindowsPath(FileName, Buffer + Len, BufferSize - Len);
}

/*
 * Windowing
 */

static void Win32SetWindowUserData(HWND Window, struct window_user_data* UserData){
	SetWindowLongPtrW(Window, GWLP_USERDATA, (LONG_PTR)UserData);
	SetWindowPos(Window, NULL, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOOWNERZORDER | SWP_NOREDRAW | SWP_NOSIZE);
}

static struct window_user_data* GetWindowUserData(HWND Window){
	return (struct window_user_data*)GetWindowLongPtrW(Window, GWLP_USERDATA);
}

static WINDOW_PROC(WindowProc){
	switch(Msg){
	case WM_INPUT:
		{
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

					if(KeyCode == VK_SHIFT){
						KeyCode = MapVirtualKeyW(ScanCode, MAPVK_VSC_TO_VK_EX);
					}else if(IsExtendedKey){
						switch(KeyCode){
						case VK_CONTROL: KeyCode = VK_RCONTROL;  break;
						case VK_MENU:    KeyCode = VK_RMENU;     break;
						case VK_RETURN:  KeyCode = VK_SEPARATOR; break;
						}
					}else{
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
								UINT k = MapVirtualKeyExW(ScanCode, MAPVK_VSC_TO_VK, USKeyboardLayout);

								if(k != 0)
									KeyCode = k;
							}
						}
					}

					if(KeyCode < ARRAY_SIZE(KeysByKeyCode))
						Input.Keys[KeysByKeyCode[KeyCode]] = (Keyboard->Flags & RI_KEY_BREAK) == 0;
				}else if(RawInput.header.dwType == RIM_TYPEMOUSE){
					const RAWMOUSE* Mouse = &RawInput.data.mouse;

					// Buttons

					if(Mouse->usButtonFlags & RI_MOUSE_LEFT_BUTTON_DOWN)
						Input.Buttons[MouseButton_Left] = true;
					else if(Mouse->usButtonFlags & RI_MOUSE_LEFT_BUTTON_UP)
						Input.Buttons[MouseButton_Left] = false;

					if(Mouse->usButtonFlags & RI_MOUSE_RIGHT_BUTTON_DOWN)
						Input.Buttons[MouseButton_Right] = true;
					else if(Mouse->usButtonFlags & RI_MOUSE_RIGHT_BUTTON_UP)
						Input.Buttons[MouseButton_Right] = false;

					if(Mouse->usButtonFlags & RI_MOUSE_MIDDLE_BUTTON_DOWN)
						Input.Buttons[MouseButton_Middle] = true;
					else if(Mouse->usButtonFlags & RI_MOUSE_MIDDLE_BUTTON_UP)
						Input.Buttons[MouseButton_Middle] = false;

					if(Mouse->usButtonFlags & RI_MOUSE_BUTTON_4_DOWN)
						Input.Buttons[MouseButton_Extra1] = true;
					else if(Mouse->usButtonFlags & RI_MOUSE_BUTTON_4_UP)
						Input.Buttons[MouseButton_Extra1] = false;

					if(Mouse->usButtonFlags & RI_MOUSE_BUTTON_5_DOWN)
						Input.Buttons[MouseButton_Extra2] = true;
					else if(Mouse->usButtonFlags & RI_MOUSE_BUTTON_5_UP)
						Input.Buttons[MouseButton_Extra2] = false;

					// Wheel

					if(Mouse->usButtonFlags & RI_MOUSE_WHEEL)
						Input.VerticalScroll = (SHORT)Mouse->usButtonData / (float)WHEEL_DELTA;

					// Movement

					if((Mouse->usFlags & MOUSE_MOVE_ABSOLUTE) == MOUSE_MOVE_ABSOLUTE){
						b8 IsVirtualDesktop = (Mouse->usFlags & MOUSE_VIRTUAL_DESKTOP) == MOUSE_VIRTUAL_DESKTOP;
						int Width = GetSystemMetrics(IsVirtualDesktop ? SM_CXVIRTUALSCREEN : SM_CXSCREEN);
						int Height = GetSystemMetrics(IsVirtualDesktop ? SM_CYVIRTUALSCREEN : SM_CYSCREEN);
						float X = (Mouse->lLastX / 65535.0f) * Width;
						float Y = (Mouse->lLastY / 65535.0f) * Height;

						static float PrevX = -1.0f;
						static float PrevY = -1.0f;

						if(PrevX >= 0.0f){ // Prevent initial high relative movement
							Input.RelMouseX = X - PrevX;
							Input.RelMouseY = Y - PrevY;
						}

						PrevX = X;
						PrevY = Y;
					}else if(Mouse->lLastX != 0 || Mouse->lLastY != 0){
						Input.RelMouseX = (float)Mouse->lLastX;
						Input.RelMouseY = (float)Mouse->lLastY;
					}
				}
			}

			DefWindowProcW(hWnd, Msg, wParam, lParam);

			return 0;
		}
	case WM_MOUSEMOVE:
		{
			Input.MouseX = MAX(GET_X_LPARAM(lParam), 0);
			Input.MouseY = MAX(GET_Y_LPARAM(lParam), 0);

			return 0;
		}
	case WM_CHAR:
		{
			int BufferSize = (int)sizeof(Input.Chars) - (int)Input.NumChars;

			if(BufferSize > 0){
				wchar_t InputChar = LOWORD(wParam);

				Input.NumChars += WideCharToMultiByte(CP_UTF8, 0, &InputChar, 1, &Input.Chars[Input.NumChars], BufferSize, NULL, NULL);
			}

			return 0;
		}
#if 0
	case WM_PAINT:
		{
			struct window_user_data* WindowData = GetWindowUserData(hWnd);

			if(WindowData)
				UpdateAndRenderApplication(hWnd, WindowData->App, WindowData->Renderer);

			break;
		}
	case WM_ACTIVATEAPP:
		{
			struct window_user_data* WindowData = GetWindowUserData(hWnd);

			if(WindowData){
				if(wParam){ // Gained focus
					WindowData->App->Impl.FocusChange(WindowData->App, true);

					fullscreen_mode Mode = WindowData->Renderer->Impl.FullscreenMode(WindowData->Renderer);

					if(Mode != WindowData->FullscreenMode){
						if(WindowData->WasMaximized){ // Only restore window if it was manually maximized when focus was lost
							SetWindowPos(hWnd, NULL, WindowData->Rect.left, WindowData->Rect.top, 0, 0, SWP_NOSIZE); // Restore position
							ShowWindow(hWnd, SW_RESTORE);
						}

						WindowData->Renderer->Impl.SetFullscreenMode(WindowData->Renderer, WindowData->FullscreenMode);
					}
				}else{ // Lost focus
					WindowData->App->Impl.FocusChange(WindowData->App, false);

					WindowData->FullscreenMode = WindowData->Renderer->Impl.FullscreenMode(WindowData->Renderer);

					if(WindowData->FullscreenMode == Fullscreen_Exclusive)
						WindowData->Renderer->Impl.SetFullscreenMode(WindowData->Renderer, Fullscreen_None);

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
		}
#endif
	case WM_CLOSE:
	case WM_DESTROY:
		PostQuitMessage(0);

		return 0;
	}

	return DefWindowProcW(hWnd, Msg, wParam, lParam);
}

#define MAIN_WINDOWCLASS_NAME L"LelMainWindow"

static HWND Win32CreateWindow(const char* Title, u32 Width, u32 Height, b32 Maximize, struct window_user_data* UserData){
	static b8 WindowClassRegistered = false;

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

	wchar_t TitleW[64] = {0};

	if(!MultiByteToWideChar(CP_UTF8, 0, Title, -1, TitleW, ARRAY_SIZE(TitleW)))
		return NULL;

	HWND Window = CreateWindowExW(DEBUG ? WS_EX_TOPMOST : 0,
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
	Win32SetWindowUserData(Window, UserData);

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

	RegisterRawInputDevices(RawInput, ARRAY_SIZE(RawInput), sizeof(RAWINPUTDEVICE));

	return Window;
}

static void CALL Win32DestroyWindow(HWND Window){
	DestroyWindow(Window);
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
	wchar_t Path[MAX_PATH_LENGTH];

	if(!AssemblePath(Parent, RelativePath, STR_LIT(""), Path, ARRAY_SIZE(Path)))
		return false;

	for(wchar_t* p = Path; *p; ++p){
		while(*p && *p != L'/' && *p != L'\\')
			++p;

		wchar_t curr = *p;

		*p = L'\0';

		DWORD attributes = GetFileAttributesW(Path);

		if(attributes == INVALID_FILE_ATTRIBUTES || (attributes & FILE_ATTRIBUTE_DIRECTORY) == 0){
			if(!CreateDirectoryW(Path, NULL))
				return false;
		}

		*p = curr;
	}

	return true;
}

static PLATFORM_FIND_FILE(Win32FindFile){
	wchar_t                   Path[MAX_PATH_LENGTH];
	struct platform_file_info FileInfo;

	FileInfo.Directory = Directory;
	FileInfo.Prefix = RelativePath;
	FileInfo.Name = STR_LIT("");

	if(!PlatformPathIsAccessible(&FileInfo) || !AssemblePath(FileInfo.Directory, FileInfo.Prefix, FileInfo.Name, Path, ARRAY_SIZE(Path)))
		return false;

	WIN32_FILE_ATTRIBUTE_DATA Attributes;

	if(GetFileAttributesExW(Path, GetFileExInfoStandard, &Attributes)){
		Out->Directory = Directory;
		Out->Prefix = PathWithoutFileName(RelativePath);
		Out->Name = FileNameFromPath(RelativePath);
		Out->IsDirectory = (Attributes.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) != 0;
		Out->Size = ((u64)Attributes.nFileSizeHigh << 32) | Attributes.nFileSizeLow;
		Out->LastModified = ((u64)Attributes.ftLastWriteTime.dwHighDateTime << 32) | Attributes.ftLastWriteTime.dwLowDateTime;

		return true;
	}

	return false;
}

static PLATFORM_FIND_MATCHING_FILES(Win32FindMatchingFiles){
	wchar_t TempPath[MAX_PATH_LENGTH];
	char    PrefixPath[MAX_PATH_LENGTH / 2];
	struct  platform_file_info FileInfo;

	FileInfo.Directory = Directory;
	FileInfo.Prefix = Prefix;
	FileInfo.Name = Pattern;

	if(!PlatformPathIsAccessible(&FileInfo) || !AssemblePath(Directory, Prefix, Pattern, TempPath, ARRAY_SIZE(TempPath)))
		return;

	CopyMemory(PrefixPath, Prefix.Data, Prefix.Size);
	CopyMemory(PrefixPath + Prefix.Size, Pattern.Data, Pattern.Size);

	WIN32_FIND_DATAW FindData;
	HANDLE FindHandle = FindFirstFileW(TempPath, &FindData);

	if(FindHandle != INVALID_HANDLE_VALUE){
		char TempFileName[128];

		FileInfo.Prefix = PathWithoutFileName(MakeString(PrefixPath, Prefix.Size + Pattern.Size));

		do{
			if((FindData.dwFileAttributes & FILE_ATTRIBUTE_HIDDEN) != 0 || FindData.cFileName[0] == L'.')
				continue;

			if(!WideCharToMultiByte(CP_UTF8, 0, FindData.cFileName, -1, TempFileName, ARRAY_SIZE(TempFileName), NULL, NULL))
				continue;

			FileInfo.Directory = Directory;
			FileInfo.Name = C_STR(TempFileName);
			FileInfo.IsDirectory = (FindData.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) != 0;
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

	if(!AssemblePath(FileInfo->Directory, FileInfo->Prefix, FileInfo->Name, TempPath, ARRAY_SIZE(TempPath)))
		return false;

	wchar_t RealPath[MAX_PATH_LENGTH];

	if(!GetFullPathNameW(TempPath, ARRAY_SIZE(RealPath), RealPath, NULL))
		return false;

	DWORD Len = WideCharToMultiByte(CP_UTF8, 0, RealPath, -1, Buffer, MAX_PATH_LENGTH, NULL, NULL);

	if(Len == 0)
		return false;

	*Size = Len;

	return true;
}

static PLATFORM_OPEN_FILE(Win32OpenFile){
	wchar_t Path[MAX_PATH_LENGTH];

	Out->IsValid = false;

	if(!PlatformPathIsAccessible(Info))
		return;

	if(AssemblePath(Info->Directory, Info->Prefix, Info->Name, Path, ARRAY_SIZE(Path))){
		DWORD Access;
		DWORD Create;

		if(Mode == PlatformFile_Read){
			Access = GENERIC_READ;
			Create = OPEN_EXISTING;
		}else{
			Access = GENERIC_WRITE;
			Create = CREATE_ALWAYS;
		}

		HANDLE FileHandle = CreateFileW(Path, Access, FILE_SHARE_READ, NULL, Create, FILE_ATTRIBUTE_NORMAL, NULL);

		if(FileHandle != INVALID_HANDLE_VALUE){
			if(Mode == PlatformFile_Read){
				// Update file size in case it has changed or wasn't set already in the file info
				LARGE_INTEGER FileSize = {0};

				GetFileSizeEx(FileHandle, &FileSize);

				Info->Size = FileSize.QuadPart;
			}else if(Mode == PlatformFile_WriteAppend){
				SetFilePointerEx(FileHandle, (LARGE_INTEGER){0}, NULL, FILE_END);
			}

			Out->IsValid = true;
			Out->Handle = FileHandle;
		}
	}
}

static PLATFORM_CLOSE_FILE(Win32CloseFile){
	CloseHandle((HANDLE)File->Handle);
}

static PLATFORM_READ_FILE(Win32ReadFile){
	DWORD NumRead;

	do{
		DWORD ReadSize = Size > U32_MAX ? U32_MAX : (DWORD)Size;

		Size -= ReadSize;

		if(!ReadFile((HANDLE)File->Handle, Buffer, ReadSize, &NumRead, NULL))
			return false;

		Buffer = (u8*)Buffer + ReadSize;
	}while(Size > 0);

	return true;
}

static PLATFORM_WRITE_FILE(Win32WriteFile){
	DWORD NumWritten;

	do{
		DWORD WriteSize = Size > U32_MAX ? U32_MAX : (DWORD)Size;

		Size -= WriteSize;

		if(!WriteFile((HANDLE)File->Handle, Data, WriteSize, &NumWritten, NULL))
			return false;

		Data = (u8*)Data + WriteSize;
	}while(Size > 0);

	return true;
}

static PLATFORM_FILE_POS(Win32FilePos){
	LARGE_INTEGER Pos;

    SetFilePointerEx((HANDLE)File->Handle, (LARGE_INTEGER){0}, &Pos, FILE_CURRENT);

    return (mem_size)Pos.QuadPart;
}

static PLATFORM_SET_FILE_POS(Win32SetFilePos){
	LARGE_INTEGER NewPos = {0};

	NewPos.QuadPart = Pos;

	return SetFilePointerEx((HANDLE)File->Handle, NewPos, NULL, FILE_BEGIN) != 0;
}

static PLATFORM_COPY_FILE(Win32CopyFile){
	wchar_t SrcPath[MAX_PATH_LENGTH];
	wchar_t DstPath[MAX_PATH_LENGTH];

	if(!AssemblePath(Info->Directory, Info->Prefix, Info->Name, SrcPath, ARRAY_SIZE(SrcPath)))
		return false;

	if(!AssemblePath(DestDir, DestPrefix, DestName, DstPath, ARRAY_SIZE(DstPath)))
		return false;

	return CopyFileW(SrcPath, DstPath, false) != false;
}

static PLATFORM_DELETE_FILE(Win32DeleteFile){
	wchar_t Path[MAX_PATH_LENGTH];

	if(!AssemblePath(Info->Directory, Info->Prefix, Info->Name, Path, ARRAY_SIZE(Path)))
		return false;

	if(Info->IsDirectory)
		return RemoveDirectoryW(Path) != false;

	return DeleteFileW(Path) != false;
}

static PLATFORM_NANOSECONDS(Win32Nanoseconds){
	LARGE_INTEGER Count;

	QueryPerformanceCounter(&Count);

	return (u64)Count.QuadPart * 1000000000ULL / TimerFrequency;
}

static PLATFORM_REPORT_ERROR(Win32ReportError){
	wchar_t MsgW[1024];

	if(MultiByteToWideChar(CP_UTF8, 0, Msg, -1, MsgW, ARRAY_SIZE(MsgW))){
#if DEBUG
		OutputDebugStringW(MsgW);
#endif

		if(MessageBoxW)
			MessageBoxW(NULL, MsgW, Error == Platform_Error_Fatal ? L"FATAL ERROR" : L"ERROR", MB_OK | MB_ICONERROR);
	}

	if(Error == Platform_Error_Fatal)
		ExitProcess(1);
}

static PLATFORM_SLEEP(Win32Sleep){
	Sleep(Milliseconds);
}

/*
 * Initialization
 */

static b8 InitializeWin32PlatformLayer(void){
	// Initialize timer

	LARGE_INTEGER Freq;

	QueryPerformanceFrequency(&Freq);
	TimerFrequency = (u64)Freq.QuadPart;

	SYSTEM_INFO SystemInfo;

	GetSystemInfo(&SystemInfo);

	// Load functions from User32.dll. TODO: Only load them if actually needed, i.e. the application is a GUI app
#define WIN32_FUNC(name, ret, args) \
	name = (ret(WINAPI*)args)GetProcAddress(User32, #name); \
	if(!name) \
		return false;

	HMODULE User32 = LoadLibraryW(L"User32.dll");

	if(!User32)
		return false;

	USER32_FUNCS

#undef WIN32_FUNC

	// Initialize functions

	Win32Platform.AllocationGranularity = SystemInfo.dwPageSize;
	Win32Platform.ReserveMemory         = Win32ReserveMemory;
	Win32Platform.CommitMemory          = Win32CommitMemory;
	Win32Platform.DecommitMemory        = Win32DecommitMemory;
	Win32Platform.FreeMemory            = Win32FreeMemory;
	Win32Platform.CreateDirectory       = Win32CreateDirectory;
	Win32Platform.FindFile              = Win32FindFile;
	Win32Platform.FindMatchingFiles     = Win32FindMatchingFiles;
	Win32Platform.RealPath              = Win32RealPath;
	Win32Platform.OpenFile              = Win32OpenFile;
	Win32Platform.CloseFile             = Win32CloseFile;
	Win32Platform.ReadFile              = Win32ReadFile;
	Win32Platform.WriteFile             = Win32WriteFile;
	Win32Platform.FilePos               = Win32FilePos;
	Win32Platform.SetFilePos            = Win32SetFilePos;
	Win32Platform.CopyFile              = Win32CopyFile;
	Win32Platform.DeleteFile            = Win32DeleteFile;
	Win32Platform.Nanoseconds           = Win32Nanoseconds;
	Win32Platform.ReportError           = Win32ReportError;
	Win32Platform.Sleep                 = Win32Sleep;

	// Initialize data and current working directory

	DWORD ModuleNameLength = GetModuleFileNameW(NULL, DataDirectory, ARRAY_SIZE(DataDirectory));

	if(ModuleNameLength == 0)
		return false;

	for(DWORD i = ModuleNameLength - 1; i > 0; --i){
		if(DataDirectory[i] == L'\\'){
			DataDirectory[i + 1] = L'\0';
			break;
		}
	}

	DWORD CwdLen = GetCurrentDirectoryW(ARRAY_SIZE(CurrDirectory), CurrDirectory);

	if(CwdLen == 0 || CwdLen >= ARRAY_SIZE(CurrDirectory) - 1)
		return false;

	CurrDirectory[CwdLen] = L'\\';

	// Initialize user directories that depend on the application name

	wchar_t AppNameW[128];

	if(!ConvertToWindowsPath(STR_LIT(APP_SHORT_NAME), AppNameW, ARRAY_SIZE(AppNameW)))
		return false;

	HMODULE Shell32 = LoadLibraryW(L"Shell32.dll");
	HMODULE Ole32 = LoadLibraryW(L"Ole32.dll");

	if(!Shell32 || !Ole32)
		return false;

	typedef HRESULT(WINAPI*sh_get_known_folder_path)(const GUID*, DWORD, HANDLE, wchar_t**);
	sh_get_known_folder_path SHGetKnownFolderPath = (sh_get_known_folder_path)GetProcAddress(Shell32, "SHGetKnownFolderPath");
	typedef void(WINAPI*co_task_mem_free)(void*);
	co_task_mem_free CoTaskMemFree = (co_task_mem_free)GetProcAddress(Ole32, "CoTaskMemFree");

	if(!SHGetKnownFolderPath || !CoTaskMemFree)
		return false;

	wchar_t* TempPath;
	mem_size PathLength;
	mem_size AppNameLength = WideStringLength(AppNameW);
	const GUID FOLDERID_LocalAppData = {0xF1B32785, 0x6FBA, 0x4FCF, {0x9D, 0x55, 0x7B, 0x8E, 0x7F, 0x15, 0x70, 0x91}};

	SHGetKnownFolderPath(&FOLDERID_LocalAppData, 0, NULL, &TempPath);
	PathLength = WideStringLength(TempPath);

	if(PathLength + AppNameLength + 2 >= ARRAY_SIZE(UserDirectory))
		return false;

	CopyMemory(UserDirectory, TempPath, PathLength * sizeof(wchar_t));
	UserDirectory[PathLength] = L'\\';
	++PathLength;
	CopyMemory(UserDirectory + PathLength, AppNameW, AppNameLength * sizeof(wchar_t));
	PathLength += AppNameLength;
	UserDirectory[PathLength] = L'\\';
	CoTaskMemFree(TempPath);

	const GUID FOLDERID_SavedGames = {0x4c5c32ff, 0xbb9d, 0x43b0, {0xb5, 0xb4, 0x2d, 0x72, 0xe5, 0x4e, 0xaa, 0xa4}};

	SHGetKnownFolderPath(&FOLDERID_SavedGames, 0, NULL, &TempPath);
	PathLength = WideStringLength(TempPath);

	if(PathLength + AppNameLength + 2 >= ARRAY_SIZE(SaveDirectory))
		return false;

	CopyMemory(SaveDirectory, TempPath, PathLength * sizeof(wchar_t));
	SaveDirectory[PathLength] = L'\\';
	++PathLength;
	CopyMemory(SaveDirectory + PathLength, AppNameW, AppNameLength * sizeof(wchar_t));
	PathLength += AppNameLength;
	SaveDirectory[PathLength] = L'\\';
	CoTaskMemFree(TempPath);

	FreeLibrary(Shell32);
	FreeLibrary(Ole32);

	DWORD TempLen = GetTempPathW(ARRAY_SIZE(TempDirectory), TempDirectory);

	if(TempLen + AppNameLength >= ARRAY_SIZE(TempDirectory) - 1)
		return false;

	CopyMemory(TempDirectory + TempLen, AppNameW, AppNameLength * sizeof(wchar_t));
	TempDirectory[TempLen + AppNameLength] = L'\\';

#if DEBUG
	OutputDebugStringW(L"Data directory: ");
	OutputDebugStringW(DataDirectory);
	OutputDebugStringW(L"\nUser directory: ");
	OutputDebugStringW(UserDirectory);
	OutputDebugStringW(L"\nSave directory: ");
	OutputDebugStringW(SaveDirectory);
	OutputDebugStringW(L"\nTemp directory: ");
	OutputDebugStringW(TempDirectory);
	OutputDebugStringW(L"\nCurr directory: ");
	OutputDebugStringW(CurrDirectory);
#endif

	// Get us keyboard layout to translate all keys to

	HKL UserKeyboardLayout = GetKeyboardLayout(0);

	USKeyboardLayout = LoadKeyboardLayoutW(L"00000409", KLF_NOTELLSHELL);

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

	return true;
}

struct module_info{
	u64 LastModified;
	HMODULE Handle;
	const char* Name;
};

static void UnloadModule(struct module_info* Module){
	if(Module->Handle){
		FreeLibrary(Module->Handle);
		Module->Handle = NULL;
	}
}

static BOOL WINAPI SignalHandler(DWORD Signal){
	UNUSED(Signal); // All possible signals indicate termination so we just request exit here
	ExitRequested = true;

	return true;
}

// Entry point

#ifdef NO_CRT
#include "../crt.c"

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

	if(!InitializeWin32PlatformLayer()){
#if DEBUG
		OutputDebugStringW(L"ERROR: Failed to initialize win32 platform layer\n");
#endif
		ExitProcess(1);
	}

	struct application_data App = {0};
	struct app_startup_info StartupInfo = {.WindowWidth = 800, .WindowHeight = 600};
	struct module_info AppModule = {0};

	UNUSED(StartupInfo);
	UNUSED(AppModule);

	ExitProcess((UINT)App.ExitCode);
}

#ifdef STATIC_BUILD
#include "../lel.c"
#else
#include "../platform.c"
#endif
