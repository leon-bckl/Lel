#ifndef LEL_WIN32_INCLUDED
#define LEL_WIN32_INCLUDED

#if defined(__GNUC__) || defined(__clang__)
	#pragma GCC diagnostic push
	#pragma GCC diagnostic ignored "-Wpedantic"
#elif defined(_MSC_VER)
	#pragma warning(push)
	#pragma warning(disable : 4201) /* nonstandard extension used: nameless struct/union */
#endif

#ifdef __cplusplus
extern "C"{
#endif

#if 0
	#define DUMMYSTRUCTNAME s
	#define DUMMYUNIONNAME u
#else
	#define DUMMYSTRUCTNAME
	#define DUMMYUNIONNAME
#endif

/*
 * Basic types
 */

typedef unsigned char      BYTE;
typedef unsigned short     WORD;
typedef unsigned long      DWORD;
typedef int                BOOL;

typedef short              SHORT;
typedef unsigned short     USHORT;
typedef int                INT;
typedef unsigned int       UINT;
typedef long               LONG;
typedef unsigned long      ULONG;

#ifdef _MSC_VER
typedef __int64            LONGLONG;
typedef unsigned __int64   ULONGLONG;
#else
typedef long long          LONGLONG;
typedef unsigned long long ULONGLONG;
#endif

#ifdef _WIN64
typedef LONGLONG           iptr;
typedef ULONGLONG          uptr;
#else
typedef int                iptr;
typedef unsigned int       uptr;
#endif

typedef iptr               LONG_PTR;
typedef uptr               ULONG_PTR;
typedef uptr               DWORD_PTR;
typedef uptr               SIZE_T;

typedef uptr               WPARAM;
typedef iptr               LPARAM;
typedef iptr               LRESULT;
typedef long               HRESULT;

#ifndef __cplusplus
typedef unsigned short     wchar_t;
#endif

typedef void*              HANDLE;
typedef HANDLE             HINSTANCE;
typedef HANDLE             HMODULE;
typedef HANDLE             HWND;
typedef HANDLE             HICON;
typedef HANDLE             HCURSOR;
typedef HANDLE             HBRUSH;
typedef HANDLE             HKL;
typedef HANDLE             HRAWINPUT;
typedef HANDLE             HDC;
typedef HANDLE             HGLRC;

typedef union{
	struct{
		DWORD LowPart;
		LONG  HighPart;
	} DUMMYSTRUCTNAME;
	struct{
		DWORD LowPart;
		LONG  HighPart;
	} u;
	LONGLONG  QuadPart;
} LARGE_INTEGER;

typedef struct {
	LONG x;
	LONG y;
} POINT;

typedef struct {
	LONG left;
	LONG top;
	LONG right;
	LONG bottom;
} RECT;

typedef struct{
	unsigned long  Data1;
	unsigned short Data2;
	unsigned short Data3;
	unsigned char  Data4[8];
} GUID;

/*
 * Miscellaneous defines
 */

#define WINAPI __stdcall
#define DLLIMPORT __declspec(dllimport)
#define MAX_PATH 260
#define INFINITE 0xFFFFFFFF
#define LOWORD(l) ((WORD)(((DWORD_PTR)(l)) & 0xffff))
#define HIWORD(l) ((WORD)((((DWORD_PTR)(l)) >> 16) & 0xffff))
#define MAKEINTRESOURCEW(i) ((LPWSTR)((ULONG_PTR)((WORD)(i))))
#define INVALID_HANDLE_VALUE ((HANDLE)(iptr)-1)
#define HIGH_SURROGATE_START  0xD800
#define HIGH_SURROGATE_END    0xDBFF
#define LOW_SURROGATE_START   0xDC00
#define LOW_SURROGATE_END     0xDFFF
#define IS_HIGH_SURROGATE(c) ((c) >= HIGH_SURROGATE_START && (c) <= HIGH_SURROGATE_END)
#define IS_LOW_SURROGATE(c) ((c) >= LOW_SURROGATE_START && (c) <= LOW_SURROGATE_END)
#define IS_SURROGATE_PAIR(hc,lc) (IS_HIGH_SURROGATE(hc) && IS_LOW_SURROGATE(lc))

/*
 * Kernel32
 */

typedef int(WINAPI*PROC)(void);
typedef int(WINAPI*FARPROC)(void);

DLLIMPORT __declspec(noreturn) void WINAPI ExitProcess(UINT uExitCode);
DLLIMPORT HMODULE WINAPI GetModuleHandleW(const wchar_t* lpModuleName);
DLLIMPORT HMODULE WINAPI LoadLibraryW(const wchar_t* lpLibFileName);
DLLIMPORT FARPROC WINAPI GetProcAddress(HMODULE hModule, const char* lpProcName);
DLLIMPORT BOOL WINAPI FreeLibrary(HMODULE hLibModule);
DLLIMPORT DWORD WINAPI GetModuleFileNameW(HMODULE hModule,	wchar_t* lpFilename, DWORD nSize);
DLLIMPORT DWORD WINAPI GetCurrentDirectoryW(DWORD nBufferLength, wchar_t* lpBuffer);
DLLIMPORT DWORD WINAPI GetTempPathW(DWORD nBufferLength, wchar_t* lpBuffer);
DLLIMPORT BOOL WINAPI CloseHandle(HANDLE hObject);
DLLIMPORT wchar_t* WINAPI GetCommandLineW(void);
DLLIMPORT HANDLE WINAPI LocalFree(HANDLE hMem);
DLLIMPORT SIZE_T WINAPI LocalSize(HANDLE hMem);
DLLIMPORT HANDLE WINAPI GetProcessHeap(void);
DLLIMPORT void* WINAPI HeapAlloc(HANDLE hHeap, DWORD dwFlags, SIZE_T dwBytes);
DLLIMPORT BOOL WINAPI HeapFree(HANDLE hHeap, DWORD dwFlags, void* lpMem);
DLLIMPORT BOOL WINAPI FreeConsole(void);

#define SIGNAL_HANDLER(name) BOOL WINAPI name(DWORD CtrlType)
typedef SIGNAL_HANDLER(HANDLER_ROUTINE);

DLLIMPORT BOOL WINAPI SetConsoleCtrlHandler(HANDLER_ROUTINE* HandlerRoutine, BOOL Add);

#define STD_INPUT_HANDLE ((DWORD)-10)
#define STD_OUTPUT_HANDLE ((DWORD)-11)
#define STD_ERROR_HANDLE ((DWORD)-12)

DLLIMPORT HANDLE WINAPI GetStdHandle(DWORD nStdHandle);
DLLIMPORT BOOL WINAPI WriteConsoleW(HANDLE hConsoleOutput, const wchar_t* lpBuffer, DWORD nNumberOfCharsToWrite, DWORD* lpNumberOfCharsWritten, void* lpReserved);
DLLIMPORT BOOL WINAPI GetConsoleMode(HANDLE hConsoleHandle, DWORD* lpMode);

#define PAGE_NOACCESS          0x01
#define PAGE_READONLY          0x02
#define PAGE_READWRITE         0x04
#define PAGE_EXECUTE           0x10
#define PAGE_EXECUTE_READ      0x20
#define PAGE_EXECUTE_READWRITE 0x40
#define PAGE_EXECUTE_WRITECOPY 0x80
#define PAGE_GUARD             0x100

#define MEM_COMMIT   0x00001000
#define MEM_RESERVE  0x00002000
#define MEM_DECOMMIT 0x00004000
#define MEM_RELEASE  0x00008000

DLLIMPORT void* WINAPI VirtualAlloc(void* lpAddress, SIZE_T dwSize, DWORD flAllocationType, DWORD flProtect);
DLLIMPORT BOOL WINAPI VirtualProtect(void* lpAddress, SIZE_T dwSize, DWORD flNewProtect, DWORD* lpflOldProtect);
DLLIMPORT BOOL WINAPI VirtualFree(void* lpAddress, SIZE_T dwSize, DWORD dwFreeType);

typedef struct{
	union {
		DWORD dwOemId;
		struct {
			WORD wProcessorArchitecture;
			WORD wReserved;
		} DUMMYSTRUCTNAME;
	} DUMMYUNIONNAME;
	DWORD     dwPageSize;
	void*     lpMinimumApplicationAddress;
	void*     lpMaximumApplicationAddress;
	DWORD_PTR dwActiveProcessorMask;
	DWORD     dwNumberOfProcessors;
	DWORD     dwProcessorType;
	DWORD     dwAllocationGranularity;
	WORD      wProcessorLevel;
	WORD      wProcessorRevision;
} SYSTEM_INFO;

DLLIMPORT void WINAPI GetSystemInfo(SYSTEM_INFO* lpSystemInfo);

typedef struct{
	DWORD     dwLength;
	DWORD     dwMemoryLoad;
	ULONGLONG ullTotalPhys;
	ULONGLONG ullAvailPhys;
	ULONGLONG ullTotalPageFile;
	ULONGLONG ullAvailPageFile;
	ULONGLONG ullTotalVirtual;
	ULONGLONG ullAvailVirtual;
	ULONGLONG ullAvailExtendedVirtual;
} MEMORYSTATUSEX;

DLLIMPORT BOOL WINAPI GlobalMemoryStatusEx(MEMORYSTATUSEX* lpBuffer);

typedef struct{
	WORD wYear;
	WORD wMonth;
	WORD wDayOfWeek;
	WORD wDay;
	WORD wHour;
	WORD wMinute;
	WORD wSecond;
	WORD wMilliseconds;
} SYSTEMTIME;

DLLIMPORT void WINAPI GetLocalTime(SYSTEMTIME* lpSystemTime);

typedef struct SECURITY_ATTRIBUTES SECURITY_ATTRIBUTES;

#define THREAD_PROC(name) DWORD WINAPI name(void* lpThreadParameter)
typedef THREAD_PROC(THREAD_START_ROUTINE);

DLLIMPORT HANDLE WINAPI CreateThread(SECURITY_ATTRIBUTES* lpThreadAttributes,
                                     SIZE_T dwStackSize,
                                     THREAD_START_ROUTINE* lpStartAddress,
                                     void* lpParameter,
                                     DWORD dwCreationFlags,
                                     DWORD* lpThreadId);
DLLIMPORT BOOL WINAPI TerminateThread(HANDLE hThread, DWORD dwExitCode);
DLLIMPORT DWORD WINAPI GetCurrentThreadId(void);
DLLIMPORT HANDLE WINAPI CreateSemaphoreW(SECURITY_ATTRIBUTES* lpSemaphoreAttributes, LONG lInitialCount, LONG lMaximumCount, const wchar_t* lpName);
DLLIMPORT BOOL WINAPI ReleaseSemaphore(HANDLE hSemaphore, LONG lReleaseCount, LONG* lpPreviousCount);

#define SYNCHRONIZE 0x00100000L

DLLIMPORT HANDLE WINAPI CreateMutexW(SECURITY_ATTRIBUTES* lpMutexAttributes, BOOL bInitialOwner, const wchar_t* lpName);
DLLIMPORT HANDLE WINAPI OpenMutexW(DWORD dwDesiredAccess, BOOL bInheritHandle, const wchar_t* lpName);
DLLIMPORT BOOL WINAPI ReleaseMutex(HANDLE hMutex);

DLLIMPORT DWORD WINAPI WaitForSingleObject(HANDLE hHandle, DWORD dwMilliseconds);
DLLIMPORT DWORD WINAPI WaitForMultipleObjects(DWORD nCount, const HANDLE* lpHandles, BOOL bWaitAll, DWORD dwMilliseconds);

#define FILE_ATTRIBUTE_READONLY  0x00000001
#define FILE_ATTRIBUTE_HIDDEN    0x00000002
#define FILE_ATTRIBUTE_DIRECTORY 0x00000010
#define FILE_ATTRIBUTE_NORMAL    0x00000080

typedef struct{
	DWORD dwLowDateTime;
	DWORD dwHighDateTime;
} FILETIME;

typedef struct{
	DWORD    dwFileAttributes;
	FILETIME ftCreationTime;
	FILETIME ftLastAccessTime;
	FILETIME ftLastWriteTime;
	DWORD    nFileSizeHigh;
	DWORD    nFileSizeLow;
} WIN32_FILE_ATTRIBUTE_DATA;

typedef enum{
	GetFileExInfoStandard,
	GetFileExMaxInfoLevel
} GET_FILEEX_INFO_LEVELS;

DLLIMPORT DWORD WINAPI GetFileAttributesW(const wchar_t* lpFileName);
DLLIMPORT BOOL WINAPI GetFileAttributesExW(const wchar_t* lpFileName, GET_FILEEX_INFO_LEVELS fInfoLevelId, void* lpFileInformation);

typedef struct {
	DWORD    dwFileAttributes;
	FILETIME ftCreationTime;
	FILETIME ftLastAccessTime;
	FILETIME ftLastWriteTime;
	DWORD    nFileSizeHigh;
	DWORD    nFileSizeLow;
	DWORD    dwReserved0;
	DWORD    dwReserved1;
	wchar_t  cFileName[MAX_PATH];
	wchar_t  cAlternateFileName[14];
} WIN32_FIND_DATAW;

DLLIMPORT HANDLE WINAPI FindFirstFileW(const wchar_t* lpFileName, WIN32_FIND_DATAW* lpFindFileData);
DLLIMPORT BOOL WINAPI FindNextFileW(HANDLE hFindFile, WIN32_FIND_DATAW* lpFindFileData);
DLLIMPORT BOOL WINAPI FindClose(HANDLE hFindFile);
DLLIMPORT BOOL WINAPI CreateDirectoryW(const wchar_t* lpPathName, SECURITY_ATTRIBUTES* lpSecurityAttributes);
DLLIMPORT DWORD WINAPI GetFullPathNameW(const wchar_t* lpFileName, DWORD nBufferLength, wchar_t* lpBuffer, wchar_t** lpFilePart);

#define GENERIC_READ  0x80000000L
#define GENERIC_WRITE 0x40000000L

#define CREATE_NEW        1
#define CREATE_ALWAYS     2
#define OPEN_EXISTING     3
#define OPEN_ALWAYS       4
#define TRUNCATE_EXISTING 5

#define INVALID_FILE_SIZE ((DWORD)0xFFFFFFFF)
#define INVALID_SET_FILE_POINTER ((DWORD)-1)
#define INVALID_FILE_ATTRIBUTES ((DWORD)-1)

#define FILE_SHARE_READ 0x00000001

DLLIMPORT HANDLE WINAPI CreateFileW(const wchar_t* lpFileName,
                                    DWORD dwDesiredAccess,
                                    DWORD dwShareMode,
                                    SECURITY_ATTRIBUTES* lpSecurityAttributes,
                                    DWORD dwCreationDisposition,
                                    DWORD dwFlagsAndAttributes,
                                    HANDLE hTemplateFile);

typedef struct OVERLAPPED OVERLAPPED;

DLLIMPORT BOOL WINAPI ReadFile(HANDLE hFile, void* lpBuffer, DWORD nNumberOfBytesToRead, DWORD* lpNumberOfBytesRead, OVERLAPPED* lpOverlapped);
DLLIMPORT BOOL WINAPI WriteFile(HANDLE hFile, const void* lpBuffer, DWORD nNumberOfBytesToWrite, DWORD* lpNumberOfBytesWritten, OVERLAPPED* lpOverlapped);
DLLIMPORT BOOL WINAPI GetFileSizeEx(HANDLE hFile, LARGE_INTEGER* lpFileSize);
DLLIMPORT BOOL WINAPI CopyFileW(const wchar_t* lpExistingFileName, const wchar_t* lpNewFileName, BOOL bFailIfExists);
DLLIMPORT BOOL WINAPI RemoveDirectoryW(const wchar_t* lpPathName);
DLLIMPORT BOOL WINAPI DeleteFileW(const wchar_t* lpFileName);

#define FILE_BEGIN   0
#define FILE_CURRENT 1
#define FILE_END     2

DLLIMPORT BOOL WINAPI SetFilePointerEx(HANDLE hFile, LARGE_INTEGER liDistanceToMove, LARGE_INTEGER* lpNewFilePointer, DWORD dwMoveMethod);

DLLIMPORT BOOL WINAPI QueryPerformanceCounter(LARGE_INTEGER* lpPerformanceCount);
DLLIMPORT BOOL WINAPI QueryPerformanceFrequency(LARGE_INTEGER* lpFrequency);
DLLIMPORT void WINAPI Sleep(DWORD dwMilliseconds);

DLLIMPORT void WINAPI OutputDebugStringA(const char* lpOutputString);
DLLIMPORT void WINAPI OutputDebugStringW(const wchar_t* lpOutputString);

#define CP_UTF8 65001

DLLIMPORT int WINAPI MultiByteToWideChar(UINT CodePage,
										 DWORD dwFlags,
										 const char* lpMultiByteStr,
										 int cbMultiByte,
										 wchar_t* lpWideCharStr,
										 int cchWideChar);

DLLIMPORT int WINAPI WideCharToMultiByte(UINT CodePage,
										 DWORD dwFlags,
										 const wchar_t* lpWideCharStr,
										 int cchWideChar,
										 char* lpMultiByteStr,
										 int cbMultiByte,
										 const char* lpDefaultChar,
										 BOOL* lpUsedDefaultChar);

/*
 * User32
 */

#define MB_OK                0x00000000L
#define MB_OKCANCEL          0x00000001L
#define MB_ABORTRETRYIGNORE  0x00000002L
#define MB_YESNOCANCEL       0x00000003L
#define MB_YESNO             0x00000004L
#define MB_RETRYCANCEL       0x00000005L
#define MB_CANCELTRYCONTINUE 0x00000006L

#define MB_ICONERROR         0x00000010L
#define MB_ICONWARNING       0x00000030L
#define MB_ICONINFORMATION   0x00000040L

#define SM_CXSCREEN        0
#define SM_CYSCREEN        1
#define SM_CXVIRTUALSCREEN 78
#define SM_CYVIRTUALSCREEN 79

typedef struct {
	HWND   hwnd;
	UINT   message;
	WPARAM wParam;
	LPARAM lParam;
	DWORD  time;
	POINT  pt;
} MSG;

#define PM_NOREMOVE 0x0000
#define PM_REMOVE   0x0001

#define IMAGE_BITMAP 0
#define IMAGE_ICON   1

#define LR_SHARED 0x00008000

#define WINDOW_PROC(name) LRESULT WINAPI name(HWND hWnd, UINT Msg, WPARAM wParam, LPARAM lParam)
typedef WINDOW_PROC(window_proc);
typedef window_proc* WNDPROC;

#define WM_DESTROY         0x0002
#define WM_PAINT           0x000F
#define WM_CLOSE           0x0010
#define WM_QUIT            0x0012
#define WM_ACTIVATEAPP     0x001C
#define WM_GETMINMAXINFO   0x0024
#define WM_INPUTLANGCHANGE 0x0051
#define WM_INPUT           0x00FF
#define WM_CHAR            0x0102
#define WM_SYSCHAR         0x0106
#define WM_MOUSEMOVE       0x0200
#define WM_USER            0x0400

typedef struct{
	POINT ptReserved;
	POINT ptMaxSize;
	POINT ptMaxPosition;
	POINT ptMinTrackSize;
	POINT ptMaxTrackSize;
} MINMAXINFO;

#define CS_VREDRAW 0x0001
#define CS_HREDRAW 0x0002
#define CS_OWNDC   0x0020

typedef struct{
	UINT           cbSize;
	UINT           style;
	WNDPROC        lpfnWndProc;
	int            cbClsExtra;
	int            cbWndExtra;
	HINSTANCE      hInstance;
	HICON          hIcon;
	HCURSOR        hCursor;
	HBRUSH         hbrBackground;
	const wchar_t* lpszMenuName;
	const wchar_t* lpszClassName;
	HICON          hIconSm;
} WNDCLASSEXW;

#define WS_EX_TOPMOST       0x00000008L
#define WS_OVERLAPPEDWINDOW 0xcf0000L

#define CW_USEDEFAULT ((int)0x80000000)

#define SW_HIDE            0
#define SW_SHOWNORMAL      1
#define SW_NORMAL          1
#define SW_SHOWMINIMIZED   2
#define SW_SHOWMAXIMIZED   3
#define SW_MAXIMIZE        3
#define SW_SHOWNOACTIVATE  4
#define SW_SHOW            5
#define SW_MINIMIZE        6
#define SW_SHOWMINNOACTIVE 7
#define SW_SHOWNA          8
#define SW_RESTORE         9
#define SW_SHOWDEFAULT     10
#define SW_FORCEMINIMIZE   11

#define GWLP_USERDATA (-21)

#if defined(_WIN64) || defined(WIN64)
	#define WINDOW_LONG LONG_PTR
#else
	#define GetWindowLongPtrW GetWindowLongW
	#define SetWindowLongPtrW SetWindowLongW
	#define WINDOW_LONG LONG
#endif

#define SWP_NOSIZE         0x0001
#define SWP_NOMOVE         0x0002
#define SWP_NOZORDER       0x0004
#define SWP_NOREDRAW       0x0008
#define SWP_NOACTIVATE     0x0010
#define SWP_FRAMECHANGED   0x0020
#define SWP_SHOWWINDOW     0x0040
#define SWP_HIDEWINDOW     0x0080
#define SWP_NOCOPYBITS     0x0100
#define SWP_NOOWNERZORDER  0x0200
#define SWP_NOSENDCHANGING 0x0400

#define KLF_NOTELLSHELL 0x00000080

#define GET_X_LPARAM(lp) ((int)(short)LOWORD(lp))
#define GET_Y_LPARAM(lp) ((int)(short)HIWORD(lp))

#define VK_BACK       0x08
#define VK_TAB        0x09
#define VK_CLEAR      0x0C
#define VK_RETURN     0x0D
#define VK_SHIFT      0x10
#define VK_CONTROL    0x11
#define VK_MENU       0x12
#define VK_PAUSE      0x13
#define VK_CAPITAL    0x14
#define VK_ESCAPE     0x1B
#define VK_SPACE      0x20
#define VK_PRIOR      0x21
#define VK_NEXT       0x22
#define VK_END        0x23
#define VK_HOME       0x24
#define VK_LEFT       0x25
#define VK_UP         0x26
#define VK_RIGHT      0x27
#define VK_DOWN       0x28
#define VK_SNAPSHOT   0x2C
#define VK_INSERT     0x2D
#define VK_DELETE     0x2E
#define VK_LWIN       0x5B
#define VK_RWIN       0x5C
#define VK_APPS       0x5D
#define VK_NUMPAD0    0x60
#define VK_NUMPAD1    0x61
#define VK_NUMPAD2    0x62
#define VK_NUMPAD3    0x63
#define VK_NUMPAD4    0x64
#define VK_NUMPAD5    0x65
#define VK_NUMPAD6    0x66
#define VK_NUMPAD7    0x67
#define VK_NUMPAD8    0x68
#define VK_NUMPAD9    0x69
#define VK_MULTIPLY   0x6A
#define VK_ADD        0x6B
#define VK_SEPARATOR  0x6C
#define VK_SUBTRACT   0x6D
#define VK_DECIMAL    0x6E
#define VK_DIVIDE     0x6F
#define VK_F1         0x70
#define VK_F2         0x71
#define VK_F3         0x72
#define VK_F4         0x73
#define VK_F5         0x74
#define VK_F6         0x75
#define VK_F7         0x76
#define VK_F8         0x77
#define VK_F9         0x78
#define VK_F10        0x79
#define VK_F11        0x7A
#define VK_F12        0x7B
#define VK_F13        0x7C
#define VK_F14        0x7D
#define VK_F15        0x7E
#define VK_F16        0x7F
#define VK_F17        0x80
#define VK_F18        0x81
#define VK_F19        0x82
#define VK_F20        0x83
#define VK_F21        0x84
#define VK_F22        0x85
#define VK_F23        0x86
#define VK_F24        0x87
#define VK_NUMLOCK    0x90
#define VK_SCROLL     0x91
#define VK_LSHIFT     0xA0
#define VK_RSHIFT     0xA1
#define VK_LCONTROL   0xA2
#define VK_RCONTROL   0xA3
#define VK_LMENU      0xA4
#define VK_RMENU      0xA5
#define VK_OEM_1      0xBA
#define VK_OEM_PLUS   0xBB
#define VK_OEM_COMMA  0xBC
#define VK_OEM_MINUS  0xBD
#define VK_OEM_PERIOD 0xBE
#define VK_OEM_2      0xBF
#define VK_OEM_3      0xC0
#define VK_OEM_4      0xDB
#define VK_OEM_5      0xDC
#define VK_OEM_6      0xDD
#define VK_OEM_7      0xDE
#define VK_OEM_8      0xDF
#define VK_OEM_102    0xE2

#define MAPVK_VK_TO_VSC    0
#define MAPVK_VSC_TO_VK    1
#define MAPVK_VSC_TO_VK_EX 3
#define MAPVK_VK_TO_VSC_EX 4

#define RI_KEY_MAKE  0
#define RI_KEY_BREAK 1
#define RI_KEY_E0    2
#define RI_KEY_E1    4

#define RIM_INPUT 0

#define RIM_TYPEMOUSE    0
#define RIM_TYPEKEYBOARD 1
#define RIM_TYPEHID      2
#define RIM_TYPEMAX      2

typedef struct{
	DWORD dwType;
	DWORD dwSize;
	HANDLE hDevice;
	WPARAM wParam;
} RAWINPUTHEADER;

#define WHEEL_DELTA 120

#define RI_MOUSE_LEFT_BUTTON_DOWN   0x0001
#define RI_MOUSE_LEFT_BUTTON_UP     0x0002
#define RI_MOUSE_RIGHT_BUTTON_DOWN  0x0004
#define RI_MOUSE_RIGHT_BUTTON_UP    0x0008
#define RI_MOUSE_MIDDLE_BUTTON_DOWN 0x0010
#define RI_MOUSE_MIDDLE_BUTTON_UP   0x0020
#define RI_MOUSE_BUTTON_4_DOWN      0x0040
#define RI_MOUSE_BUTTON_4_UP        0x0080
#define RI_MOUSE_BUTTON_5_DOWN      0x0100
#define RI_MOUSE_BUTTON_5_UP        0x0200
#define RI_MOUSE_WHEEL              0x0400

#define MOUSE_MOVE_RELATIVE      0
#define MOUSE_MOVE_ABSOLUTE      1
#define MOUSE_VIRTUAL_DESKTOP    2
#define MOUSE_ATTRIBUTES_CHANGED 4

typedef struct{
	USHORT usFlags;

	union {
		ULONG ulButtons;
		struct {
			USHORT  usButtonFlags;
			USHORT  usButtonData;
		} DUMMYSTRUCTNAME;
	} DUMMYUNIONNAME;

	ULONG ulRawButtons;
	LONG  lLastX;
	LONG  lLastY;
	ULONG ulExtraInformation;

} RAWMOUSE;

typedef struct {
	USHORT MakeCode;
	USHORT Flags;
	USHORT Reserved;
	USHORT VKey;
	UINT   Message;
	ULONG  ExtraInformation;
} RAWKEYBOARD;

typedef struct {
	DWORD dwSizeHid;
	DWORD dwCount;
	BYTE bRawData[1];
} RAWHID;

typedef struct {
	RAWINPUTHEADER header;
	union {
		RAWMOUSE    mouse;
		RAWKEYBOARD keyboard;
		RAWHID      hid;
	} data;
} RAWINPUT;

#define GET_RAWINPUT_CODE_WPARAM(wParam) ((wParam) & 0xff)

#define HID_USAGE_PAGE_GENERIC     ((USHORT)0x01)

#define HID_USAGE_GENERIC_MOUSE    ((USHORT)0x02)
#define HID_USAGE_GENERIC_KEYBOARD ((USHORT)0x06)

typedef struct {
	USHORT usUsagePage;
	USHORT usUsage;
	DWORD  dwFlags;
	HWND   hwndTarget;
} RAWINPUTDEVICE;

#define RID_INPUT 0x10000003

#define USER32_FUNCS \
	WIN32_FUNC(MessageBoxW, int, (HWND hWnd, const wchar_t* lpText, const wchar_t* lpCaption, UINT uType)) \
	WIN32_FUNC(GetSystemMetrics, int, (int nIndex)) \
	WIN32_FUNC(PostQuitMessage, void, (int nExitCode)) \
	WIN32_FUNC(PeekMessageW, BOOL, (MSG* lpMsg, HWND hWnd, UINT wMsgFilterMin, UINT wMsgFilterMax, UINT wRemoveMsg)) \
	WIN32_FUNC(WaitMessage, BOOL, (void)) \
	WIN32_FUNC(TranslateMessage, BOOL, (const MSG* lpMsg)) \
	WIN32_FUNC(DispatchMessageW, LRESULT, (const MSG* lpMsg)) \
	WIN32_FUNC(PostMessageW, BOOL, (HWND hWnd, UINT Msg, WPARAM wParam, LPARAM lParam)) \
	WIN32_FUNC(PostThreadMessageW, BOOL, (DWORD idThread, UINT Msg, WPARAM wParam, LPARAM lParam)) \
	WIN32_FUNC(LoadImageW, HANDLE, (HINSTANCE hInst, const wchar_t* name, UINT type, int cx, int cy, UINT fuLoad)) \
	WIN32_FUNC(DefWindowProcW, LRESULT, (HWND hWnd, UINT Msg, WPARAM wParam, LPARAM lParam)) \
	WIN32_FUNC(RegisterClassExW, WORD, (const WNDCLASSEXW* lpWndClass)) \
	WIN32_FUNC(CreateWindowExW, HWND, (DWORD dwExStyle, const wchar_t* lpClassName, const wchar_t* lpWindowName, DWORD dwStyle, int X, int Y, int nWidth, int nHeight, HWND hWndParent, HANDLE hMenu, HINSTANCE hInstance, void* lpParam)) \
	WIN32_FUNC(DestroyWindow, BOOL, (HWND hWnd)) \
	WIN32_FUNC(ShowWindow, BOOL, (HWND hWnd, int nCmdShow)) \
	WIN32_FUNC(GetWindowLongPtrW, WINDOW_LONG, (HWND hWnd, int nIndex)) \
	WIN32_FUNC(SetWindowLongPtrW, WINDOW_LONG, (HWND hWnd, int nIndex, WINDOW_LONG dwNewLong)) \
	WIN32_FUNC(SetWindowPos, BOOL, (HWND hWnd, HWND hWndInsertAfter, int X, int Y, int cx, int cy, UINT uFlags)) \
	WIN32_FUNC(GetFocus, HWND, (void)) \
	WIN32_FUNC(IsZoomed, BOOL, (HWND hWnd)) \
	WIN32_FUNC(GetWindowRect, BOOL, (HWND hWnd, RECT* lpRect)) \
	WIN32_FUNC(GetClientRect, BOOL, (HWND hWnd, RECT* lpRect)) \
	WIN32_FUNC(ClientToScreen, BOOL, (HWND hWnd, POINT* lpPoint)) \
	WIN32_FUNC(GetDC, HDC, (HWND hWnd)) \
	WIN32_FUNC(ClipCursor, BOOL, (const RECT* lpRect)) \
	WIN32_FUNC(GetKeyboardLayout, HKL, (DWORD idThread)) \
	WIN32_FUNC(LoadKeyboardLayoutW, HKL, (const wchar_t* pwszKLID, UINT Flags)) \
	WIN32_FUNC(ActivateKeyboardLayout, HKL, (HKL hkl, UINT Flags)) \
	WIN32_FUNC(MapVirtualKeyW, UINT, (UINT uCode, UINT uMapType)) \
	WIN32_FUNC(MapVirtualKeyExW, UINT, (UINT uCode, UINT uMapType, HKL dwhkl)) \
	WIN32_FUNC(GetKeyNameTextW, int, (LONG lParam, wchar_t* lpString, int cchSize)) \
	WIN32_FUNC(RegisterRawInputDevices, BOOL, (const RAWINPUTDEVICE* pRawInputDevices, UINT uiNumDevices, UINT cbSize)) \
	WIN32_FUNC(GetRawInputData, UINT, (HRAWINPUT hRawInput, UINT uiCommand, void* pData, UINT* pcbSize, UINT cbSizeHeader))

/*
 * Gdi32
 */

#define PFD_DRAW_TO_WINDOW 0x00000004
#define PFD_SUPPORT_OPENGL 0x00000020
#define PFD_DOUBLEBUFFER   0x00000001
#define PFD_DEPTH_DONTCARE 0x20000000

#define PFD_TYPE_RGBA 0

typedef struct{
	WORD  nSize;
	WORD  nVersion;
	DWORD dwFlags;
	BYTE  iPixelType;
	BYTE  cColorBits;
	BYTE  cRedBits;
	BYTE  cRedShift;
	BYTE  cGreenBits;
	BYTE  cGreenShift;
	BYTE  cBlueBits;
	BYTE  cBlueShift;
	BYTE  cAlphaBits;
	BYTE  cAlphaShift;
	BYTE  cAccumBits;
	BYTE  cAccumRedBits;
	BYTE  cAccumGreenBits;
	BYTE  cAccumBlueBits;
	BYTE  cAccumAlphaBits;
	BYTE  cDepthBits;
	BYTE  cStencilBits;
	BYTE  cAuxBuffers;
	BYTE  iLayerType;
	BYTE  bReserved;
	DWORD dwLayerMask;
	DWORD dwVisibleMask;
	DWORD dwDamageMask;
} PIXELFORMATDESCRIPTOR;

#define GDI32_FUNCS \
	WIN32_FUNC(ChoosePixelFormat, int, (HDC hdc, const PIXELFORMATDESCRIPTOR* ppfd)) \
	WIN32_FUNC(SetPixelFormat, BOOL, (HDC hdc, int format, const PIXELFORMATDESCRIPTOR* ppfd)) \
	WIN32_FUNC(SwapBuffers, BOOL, (HDC hdc))

#ifdef __cplusplus
}
#endif

#if defined(__GNUC__) || defined(__clang__)
	#pragma GCC diagnostic pop
#elif defined(_MSC_VER)
	#pragma warning(pop)
#endif

#endif /* LEL_WIN32_INCLUDED */
