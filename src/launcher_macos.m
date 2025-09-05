#import "lel/input.h"
#import "lel/memory.h"
#import "lel/render.h"
#import "lel/string.h"
#import "lel/os.h"
#import "lel/application.h"

#import <time.h>
#import <dlfcn.h>
#import <unistd.h>
#import <dirent.h>
#import <os/log.h>
#import <signal.h>
#import <fnmatch.h>
#import <copyfile.h>
#import <sys/mman.h>
#import <sys/stat.h>
#import <sys/sysctl.h>
#import <mach-o/dyld.h>
#import <AppKit/AppKit.h>
#import <Carbon/Carbon.h>
#import <GameController/GameController.h>

// Globals

static struct os_interface   g_MacOs;
static struct os_init_config g_Config;

static char                  g_BasePathBuffer[MAX_PATH_LENGTH];
static struct string         g_BasePath;
static char                  g_UserPathBuffer[MAX_PATH_LENGTH];
static struct string         g_UserPath;
static char                  g_SavePathBuffer[MAX_PATH_LENGTH];
static struct string         g_SavePath;
static char                  g_TempPathBuffer[MAX_PATH_LENGTH];
static struct string         g_TempPath;
static char                  g_CurrPathBuffer[MAX_PATH_LENGTH];
static struct string         g_CurrPath;

static volatile sig_atomic_t g_Interrupted     = false;
static b32                   g_ErrorMessageBox = true;

static NSWindow*             g_CursorCaptureWindow;
static b32                   g_CapturingCursor = false;

static os_log_t              g_Log = OS_LOG_DEFAULT;

// Helpers

static void DebugLog(enum_os_debug_message_type Type, struct string Message)
{
	os_log_type_t LogType;

	switch(Type)
	{
	case OsDebugMessage_Warning:
	case OsDebugMessage_Error:
		LogType = OS_LOG_TYPE_ERROR;
		break;
	default:
		LogType = OS_LOG_TYPE_DEBUG;
	}

	printf("%.*s\n", EXPAND_STRING(Message));
	os_log_with_type(g_Log, LogType, "%{public}.*s", EXPAND_STRING(Message));
}

static void DebugLogf(enum_os_debug_message_type Type, const char* Fmt, ...)
{
	char    Buffer[1024];
	va_list ap;
	va_start(ap, Fmt);
	int     Len = vsnprintf(Buffer, sizeof(Buffer), Fmt, ap);
	va_end(ap);

	if(Len > 0)
	{
		if(Len > (int)sizeof(Buffer))
			Len = sizeof(Buffer);

		DebugLog(Type, MakeString((const u8*)Buffer, (usize)Len));
	}
}

static b32 AssemblePath(enum_os_path_prefix Prefix, struct string Path, char* Buffer, usize BufferSize)
{
	if(Prefix != OsPathPrefix_None && !OsIsSafeRelativePath(Path))
	{
		ASSERT(!"Unsafe relative path");
		DebugLogf(OsDebugMessage_Error, "Unsafe relative path: %.*s", EXPAND_STRING(Path));
		return false;
	}

	struct string BasePath;

	switch(Prefix)
	{
	case OsPathPrefix_None:
		BasePath = STR("");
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

	if(BufferSize <= BasePath.Length + Path.Length + 2)
	{
		ASSERT(!"Path too long");
		DebugLog(OsDebugMessage_Error, STR("AssemblePath: Buffer not large enough"));
		return false;
	}

	struct string_buffer StringBuffer  = MakeStringBuffer(Buffer, BufferSize);
	const struct string  AssembledPath = PathConcat(BasePath, Path, &StringBuffer);

	Buffer[AssembledPath.Length] = '\0';

	return true;
}

static b32 IsDebuggerPresent(void)
{
	int    mib[4];
	struct kinfo_proc info;
	size_t size;

	mib[0] = CTL_KERN;
	mib[1] = KERN_PROC;
	mib[2] = KERN_PROC_PID;
	mib[3] = getpid();

	size = sizeof(info);
	if(sysctl(mib, sizeof(mib) / sizeof(*mib), &info, &size, NULL, 0) == -1)
		return false;

	return (info.kp_proc.p_flag & P_TRACED) != 0;
}

/*
 * macOS interface
 */

static OS_COMMIT_MEMORY(MacOsCommitMemory)
{
	void*       MemoryPageAligned = (void*)ALIGN_DOWN((uptr)Memory, g_MacOs.PageSize);
	const usize AlignmentOffset   = (uptr)Memory - (uptr)MemoryPageAligned;
	const usize PageAlignedSize   = ALIGN_UP(Size + AlignmentOffset, g_MacOs.PageSize);
	return mprotect(MemoryPageAligned, PageAlignedSize, PROT_READ | PROT_WRITE) != -1;
}

static OS_DECOMMIT_MEMORY(MacOsDecommitMemory)
{
	void*       MemoryPageAligned = (void*)ALIGN_DOWN((uptr)Memory, g_MacOs.PageSize);
	const usize AlignmentOffset   = (uptr)Memory - (uptr)MemoryPageAligned;
	const usize PageAlignedSize   = ALIGN_UP(Size + AlignmentOffset, g_MacOs.PageSize);
	mprotect(MemoryPageAligned, PageAlignedSize, PROT_NONE);
}

static OS_NANOSECONDS(MacOsNanoseconds)
{
	return clock_gettime_nsec_np(CLOCK_MONOTONIC_RAW);
}

static OS_TIME(MacOsLocalTime)
{
	struct timespec TimeSpec;
	u16             Milliseconds;

	clock_gettime(CLOCK_REALTIME, &TimeSpec);

	// Round nanoseconds to milliseconds
	if(TimeSpec.tv_nsec >= 999500000)
	{
		TimeSpec.tv_sec++;
		Milliseconds = 0;
	}
	else
	{
		Milliseconds = (u16)((TimeSpec.tv_nsec + 500000) / 1000000);
	}

	struct tm* LocalTime = localtime(&TimeSpec.tv_sec);
	ASSERT(LocalTime);

	if(LocalTime)
	{
		DateTime->Year        = (u16)LocalTime->tm_year + 1900;
		DateTime->Millisecond = Milliseconds;
		DateTime->Second      = (u8)LocalTime->tm_sec;
		DateTime->Minute      = (u8)LocalTime->tm_min;
		DateTime->Hour        = (u8)LocalTime->tm_hour;
		DateTime->Day         = (u8)LocalTime->tm_mday;
		DateTime->Month       = (u8)LocalTime->tm_mon + 1;
		DateTime->DayOfWeek   = (u8)LocalTime->tm_wday + 1;
	}
}

static OS_SLEEP(MacOsSleep)
{
	const long      Nanoseconds = Milliseconds * 1000000l;
	struct timespec TimeSpec;

	TimeSpec.tv_nsec = Nanoseconds % 1000000000l;
	TimeSpec.tv_sec = (Nanoseconds - TimeSpec.tv_nsec) / 1000000000l;

	if(nanosleep(&TimeSpec, 0) == -1 && !IsDebuggerPresent())
		g_Interrupted = true;
}

static OS_CONSOLE_MESSAGE(MacOsConsoleMessage)
{
	fwrite(Message.Data, sizeof(Message.Data[0]), Message.Length, Type == OsConsole_Stdout ? stdout : stderr);
}

static OS_USER_MESSAGE(MacOsUserMessage)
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

	@autoreleasepool
	{
		const char* MsgTypeStr[] = {
			"Info",
			"Warning",
			"Error",
			"Fatal Error"
		};

		if(g_ErrorMessageBox)
		{
			NSAlert* Alert = [NSAlert new];

			switch(Type)
			{
			case OsMessage_Warning:
				Alert.alertStyle = NSAlertStyleWarning;
				break;
			case OsMessage_Error:
			case OsMessage_FatalError:
				Alert.alertStyle = NSAlertStyleCritical;
				break;
			default:
				Alert.alertStyle = NSAlertStyleInformational;
			}

			Alert.window.level = NSModalPanelWindowLevel;
			Alert.messageText = [[NSString alloc] initWithUTF8String:MsgTypeStr[Type]];
			Alert.informativeText = [[NSString alloc] initWithBytes:Message.Data length:Message.Length encoding:NSUTF8StringEncoding];
			[Alert addButtonWithTitle:@"OK"];
			[NSApp activateIgnoringOtherApps:YES];
			[Alert runModal];
		}
		else
		{
			enum_os_console_out Out = Type >= OsMessage_Warning ? OsConsole_Stderr : OsConsole_Stdout;
			MacOsConsoleMessage(Out, StringFromCString(MsgTypeStr[Type]));
			MacOsConsoleMessage(Out, STR(": "));
			MacOsConsoleMessage(Out, Message);
			MacOsConsoleMessage(Out, STR("\n"));
		}
	}

	if(Type == OsMessage_FatalError)
		abort();
}

static OS_DEBUG_MESSAGE(MacOsDebugMessage)
{
	DebugLog(Type, Message);
}

static OS_MAKE_DIRECTORY(MacOsMakeDirectory)
{
	char PathBuffer[MAX_PATH_LENGTH];

	if(!AssemblePath(Prefix, Path, PathBuffer, ARRAY_COUNT(PathBuffer)))
		return false;

	for(char* c = *PathBuffer == '/' ? PathBuffer + 1 : PathBuffer; *c; ++c)
	{
		while(*c && *c != '/')
			++c;

		const char curr = *c;

		*c = '\0';

		if(access(PathBuffer, F_OK) != 0)
		{
			if(mkdir(PathBuffer, S_IRWXU | S_IRWXG | S_IROTH | S_IXOTH))
				return false;
		}

		*c = curr;
	}

	return true;
}

static OS_FIND_FILE(MacOsFindFile)
{
	char PathBuffer[MAX_PATH_LENGTH];

	if(!AssemblePath(Prefix, Path, PathBuffer, ARRAY_COUNT(PathBuffer)))
		return false;

	struct stat sb;

	if(stat(PathBuffer, &sb) != 0)
		return false;

	Out->Prefix = Prefix;
	Out->Path = Path;
	Out->Flags = S_ISDIR(sb.st_mode) ? FileInfo_Directory : 0;
	Out->Size = (u64)sb.st_size;
	Out->LastModified = (os_file_time)sb.st_mtime;

	return true;
}

static OS_FIND_MATCHING_FILES(MacOsFindMatchingFiles)
{
	char TempPath[MAX_PATH_LENGTH];

	if(!AssemblePath(Prefix, Path, TempPath, ARRAY_COUNT(TempPath)))
		return;

	usize       DirPathLen        = CStringLength(TempPath);
	const usize RelativePathStart = DirPathLen - Path.Length;

	if(!IsPathSeparator((u32)TempPath[DirPathLen - 1]))
	{
		if(DirPathLen + 2 >= ARRAY_COUNT(TempPath))
			return;

		TempPath[DirPathLen++] = '/';
		TempPath[DirPathLen] = '\0';
	}

	DIR* Dir = opendir(TempPath);

	if(!Dir)
		return;

	char PatternBuffer[128];

	if(Pattern.Length >= ARRAY_COUNT(PatternBuffer))
		return;

	MemoryCopy(PatternBuffer, Pattern.Data, Pattern.Length);
	PatternBuffer[Pattern.Length] = '\0';

	for(struct dirent* Entry = readdir(Dir); Entry; Entry = readdir(Dir))
	{
		if(Entry->d_name[0] == '.')
		{
			if(Entry->d_name[1] == '\0' || (Entry->d_name[1] == '.' && Entry->d_name[2] == '\0'))
				continue;
		}

		if(fnmatch(PatternBuffer, Entry->d_name, FNM_CASEFOLD) != 0)
			continue;

		const struct string FileName = StringFromCString(Entry->d_name);

		if(DirPathLen + FileName.Length + 1 >= ARRAY_COUNT(TempPath))
			continue;

		MemoryCopy(TempPath + DirPathLen, FileName.Data, FileName.Length);
		TempPath[DirPathLen + FileName.Length] = '\0';

		struct stat sb;

		if(stat(TempPath, &sb) != 0)
			continue;

		struct os_file_info FileInfo;
		FileInfo.Prefix = Prefix;
		FileInfo.Path = MakeString((u8*)TempPath + RelativePathStart, DirPathLen - RelativePathStart + FileName.Length);
		FileInfo.Flags = S_ISDIR(sb.st_mode) ? FileInfo_Directory : 0;
		FileInfo.Size = (u64)sb.st_size;
		FileInfo.LastModified = (os_file_time)sb.st_mtime;

		if(!Callback(&FileInfo, UserData))
			break;
	}

	closedir(Dir);
}

static OS_REAL_PATH(MacOsRealPath)
{
	char          TempPath[MAX_PATH_LENGTH];
	struct string Result = {0};

	if(Prefix == OsPathPrefix_None || OsIsSafeRelativePath(Path))
	{
		if(AssemblePath(Prefix, Path, TempPath, sizeof(TempPath)))
		{
			char* RealPath = realpath(TempPath, NULL);

			if(RealPath)
			{
				usize Len = CStringLength(RealPath);

				if(Len <= Buffer->Size - Buffer->Used)
					Result = StringBufferPush(Buffer, StringFromCString(RealPath));

				free(RealPath);
			}
		}
	}

	return Result;
}

static OS_OPEN_FILE(MacOsOpenFile)
{
	char                  TempPath[MAX_PATH_LENGTH];
	struct os_file_handle File = {0};

	if(AssemblePath(Prefix, Path, TempPath, ARRAY_COUNT(TempPath)))
	{
		int Flags = Mode == OsFile_Read ? O_RDONLY : (O_WRONLY | O_CREAT);

		if(Mode == OsFile_WriteTruncate)
			Flags |= O_TRUNC;

		const int FileHandle = open(TempPath, Flags, S_IRWXU | S_IRWXG | S_IROTH | S_IXOTH);

		if(FileHandle >= 0)
		{
			File.OsHandle = (void*)(iptr)FileHandle;
			File.IsValid = true;

			if(Mode == OsFile_WriteAppend)
				lseek(FileHandle, 0, SEEK_END);
		}
	}

	return File;
}

static OS_CLOSE_FILE(MacOsCloseFile)
{
	if(File->IsValid)
	{
		close((int)(iptr)File->OsHandle);
		File->IsValid = false;
	}
}

static OS_READ_FILE(MacOsReadFile)
{
	if(!File->IsValid)
		return false;

	return read((int)(iptr)File->OsHandle, Buffer, Size) == (ssize_t)Size;
}

static OS_WRITE_FILE(MacOsWriteFile)
{
	if(!File->IsValid)
		return false;

	return write((int)(iptr)File->OsHandle, Data, Size) == (ssize_t)Size;
}

static OS_FILE_POS(MacOsFilePos)
{
	if(!File->IsValid)
		return false;

	return (u64)lseek((int)(iptr)File->OsHandle, 0, SEEK_CUR);
}

static OS_SET_FILE_POS(MacOsSetFilePos)
{
	if(!File->IsValid)
		return false;

	return lseek((int)(iptr)File->OsHandle, (off_t)Pos, SEEK_SET) >= 0;
}

static OS_COPY_FILE(MacOsCopyFile)
{
	char SrcPathBuffer[MAX_PATH_LENGTH];
	char DstPathBuffer[MAX_PATH_LENGTH];

	if(!AssemblePath(SrcPrefix, SrcPath, SrcPathBuffer, ARRAY_COUNT(SrcPathBuffer)))
		return false;

	if(!AssemblePath(DstPrefix, DstPath, DstPathBuffer, ARRAY_COUNT(DstPathBuffer)))
		return false;

	return copyfile(SrcPathBuffer, DstPathBuffer, NULL, COPYFILE_ALL) == 0;
}

static OS_DELETE_FILE(MacOsDeleteFile)
{
	char PathBuffer[MAX_PATH_LENGTH];

	if(!AssemblePath(Prefix, Path, PathBuffer, ARRAY_COUNT(PathBuffer)))
		return false;

	return remove(PathBuffer) == 0;
}

static OS_QUERY_INTERFACE(MacOsQueryInterface)
{
	UNUSED(Id);
	return NULL;
}

// Windowing

static void MoveCursorToWindow(NSWindow* Window)
{
	const NSRect  WindowRect  = Window.frame;
	const CGPoint ScreenPoint = CGPointMake(CGRectGetMidX(WindowRect), Window.screen.frame.size.height - CGRectGetMidY(WindowRect));
	NSNumber*     DisplayId   = Window.screen.deviceDescription[@"NSScreenNumber"];
	CGDisplayMoveCursorToPoint(DisplayId.unsignedIntValue, ScreenPoint);
}

static void CaptureCursor(b32 Capture, b32 CurrentlyHidden)
{
	g_CapturingCursor = Capture;

	if(Capture)
	{
		CGAssociateMouseAndMouseCursorPosition(NO);
		[NSCursor hide];
	}
	else
	{
		CGAssociateMouseAndMouseCursorPosition(YES);

		if(!CurrentlyHidden)
			[NSCursor unhide];
	}
}

static void CaptureCursorInWindow(b32 Capture, b32 CurrentlyHidden, NSWindow* Window)
{
	if(Capture)
	{
		[NSApp activateIgnoringOtherApps:YES];
		[Window makeKeyAndOrderFront:nil];
		MoveCursorToWindow(Window);
		g_CursorCaptureWindow = Window;
	}
	else
	{
		g_CursorCaptureWindow = nil;
	}

	CaptureCursor(Capture, CurrentlyHidden);
}

/*
 * Input processing
 */

static const enum_keyboard_key KeyCodeMap[] = { // Mapping between carbon key codes and enum_keyboard_key
	[kVK_Escape]              = Key_Escape,
	[kVK_Delete]              = Key_Backspace,
	[kVK_Tab]                 = Key_Tab,
	[kVK_ANSI_Grave]          = Key_Grave,
	[kVK_ANSI_Minus]          = Key_Minus,
	[kVK_ANSI_Equal]          = Key_Plus,
	[kVK_ANSI_LeftBracket]    = Key_LeftBracket,
	[kVK_ANSI_RightBracket]   = Key_RightBracket,
	[kVK_ANSI_Backslash]      = Key_Backslash,
	[kVK_ANSI_Semicolon]      = Key_Semicolon,
	[kVK_ANSI_Quote]          = Key_Apostrophe,
	[kVK_ANSI_Period]         = Key_Period,
	[kVK_ANSI_Comma]          = Key_Comma,
	[kVK_ANSI_Slash]          = Key_Slash,
	[kVK_ISO_Section]         = Key_NonUsBackslash,
	[kVK_Return]              = Key_Enter,
	[kVK_Space]               = Key_Space,
	[kVK_ANSI_A]              = Key_A,
	[kVK_ANSI_B]              = Key_B,
	[kVK_ANSI_C]              = Key_C,
	[kVK_ANSI_D]              = Key_D,
	[kVK_ANSI_E]              = Key_E,
	[kVK_ANSI_F]              = Key_F,
	[kVK_ANSI_G]              = Key_G,
	[kVK_ANSI_H]              = Key_H,
	[kVK_ANSI_I]              = Key_I,
	[kVK_ANSI_J]              = Key_J,
	[kVK_ANSI_K]              = Key_K,
	[kVK_ANSI_L]              = Key_L,
	[kVK_ANSI_M]              = Key_M,
	[kVK_ANSI_N]              = Key_N,
	[kVK_ANSI_O]              = Key_O,
	[kVK_ANSI_P]              = Key_P,
	[kVK_ANSI_Q]              = Key_Q,
	[kVK_ANSI_R]              = Key_R,
	[kVK_ANSI_S]              = Key_S,
	[kVK_ANSI_T]              = Key_T,
	[kVK_ANSI_U]              = Key_U,
	[kVK_ANSI_V]              = Key_V,
	[kVK_ANSI_W]              = Key_W,
	[kVK_ANSI_X]              = Key_X,
	[kVK_ANSI_Y]              = Key_Y,
	[kVK_ANSI_Z]              = Key_Z,
	[kVK_ANSI_1]              = Key_1,
	[kVK_ANSI_2]              = Key_2,
	[kVK_ANSI_3]              = Key_3,
	[kVK_ANSI_4]              = Key_4,
	[kVK_ANSI_5]              = Key_5,
	[kVK_ANSI_6]              = Key_6,
	[kVK_ANSI_7]              = Key_7,
	[kVK_ANSI_8]              = Key_8,
	[kVK_ANSI_9]              = Key_9,
	[kVK_ANSI_0]              = Key_0,
	[kVK_LeftArrow]           = Key_Left,
	[kVK_RightArrow]          = Key_Right,
	[kVK_UpArrow]             = Key_Up,
	[kVK_DownArrow]           = Key_Down,
	[kVK_CapsLock]            = Key_CapsLock,
	[kVK_Shift]               = Key_LeftShift,
	[kVK_RightShift]          = Key_RightShift,
	[kVK_Control]             = Key_LeftControl,
	[kVK_RightControl]        = Key_RightControl,
	[kVK_Command]             = Key_LeftCommand,
	[kVK_RightCommand]        = Key_RightCommand,
	[kVK_Option]              = Key_LeftAlt,
	[kVK_RightOption]         = Key_RightAlt,
	[0x6e]                    = Key_Menu,
	[kVK_F1]                  = Key_F1,
	[kVK_F2]                  = Key_F2,
	[kVK_F3]                  = Key_F3,
	[kVK_F4]                  = Key_F4,
	[kVK_F5]                  = Key_F5,
	[kVK_F6]                  = Key_F6,
	[kVK_F7]                  = Key_F7,
	[kVK_F8]                  = Key_F8,
	[kVK_F9]                  = Key_F9,
	[kVK_F10]                 = Key_F10,
	[kVK_F11]                 = Key_F11,
	[kVK_F12]                 = Key_F12,
	[kVK_F13]                 = Key_F13,
	[kVK_F14]                 = Key_F14,
	[kVK_F15]                 = Key_F15,
	[kVK_F16]                 = Key_F16,
	[kVK_F17]                 = Key_F17,
	[kVK_F18]                 = Key_F18,
	[kVK_F19]                 = Key_F19,
	[kVK_F20]                 = Key_F20,
	[kVK_Help]                = Key_Insert,
	[kVK_ForwardDelete]       = Key_Delete,
	[kVK_Home]                = Key_Home,
	[kVK_End]                 = Key_End,
	[kVK_PageUp]              = Key_PageUp,
	[kVK_PageDown]            = Key_PageDown,
	[kVK_ANSI_KeypadClear]    = Key_NumLock,
	[kVK_ANSI_KeypadEquals]   = Key_NumEquals,
	[kVK_ANSI_KeypadDivide]   = Key_NumDivide,
	[kVK_ANSI_KeypadMultiply] = Key_NumMultiply,
	[kVK_ANSI_KeypadMinus]    = Key_NumSubtract,
	[kVK_ANSI_KeypadPlus]     = Key_NumAdd,
	[kVK_ANSI_KeypadEnter]    = Key_NumEnter,
	[kVK_ANSI_KeypadDecimal]  = Key_NumDecimal,
	[kVK_ANSI_Keypad0]        = Key_Num0,
	[kVK_ANSI_Keypad1]        = Key_Num1,
	[kVK_ANSI_Keypad2]        = Key_Num2,
	[kVK_ANSI_Keypad3]        = Key_Num3,
	[kVK_ANSI_Keypad4]        = Key_Num4,
	[kVK_ANSI_Keypad5]        = Key_Num5,
	[kVK_ANSI_Keypad6]        = Key_Num6,
	[kVK_ANSI_Keypad7]        = Key_Num7,
	[kVK_ANSI_Keypad8]        = Key_Num8,
	[kVK_ANSI_Keypad9]        = Key_Num9
};

@interface MacOsWindowContentView : NSView<NSWindowDelegate>
{
	struct application_interface* App;
	struct render_interface*      Renderer;
	NSTrackingArea*               TrackingArea;
	b32                           CapturingCursor;
	enum_application_window_state WindowState;
	struct input_state            Input;
	GCExtendedGamepad*            ConnectedGamepads[MAX_GAMEPADS];
}
@end

@implementation MacOsWindowContentView
- (instancetype)initWithApp:(struct application_interface*)app andRenderer:(struct render_interface*)renderer
{
	self = [super init];

	if(self)
	{
		App = app;
		Renderer = renderer;

		[self updateTrackingAreas];
		NSNotificationCenter* nc = NSNotificationCenter.defaultCenter;

		[nc addObserver:self selector:@selector(controllerDidConnect:) name:GCControllerDidConnectNotification object:nil];
		[nc addObserver:self selector:@selector(controllerDidDisconnect:) name:GCControllerDidDisconnectNotification object:nil];

		// TODO: Figure out where/if to call the remove observer function
		/* NSNotificationCenter* nc = [NSNotificationCenter defaultCenter];

		[nc removeObserver:self name:GCControllerDidConnectNotification object:nil];
		[nc removeObserver:self name:GCControllerDidDisconnectNotification object:nil]; */
	}

	return self;
}

- (void)drawRect:(NSRect)dirtyRect
{
	UNUSED(dirtyRect);
	struct app_display_info Display;

	Display.Width       = (u32)self.frame.size.width;
	Display.Height      = (u32)self.frame.size.height;
	Display.ScaleFactor = (f32)self.window.backingScaleFactor;

	const b32 SkipRendering = (NSApp.occlusionState & NSApplicationOcclusionStateVisible) == 0 ||
	                          !Renderer->BeginFrame(Renderer, Display.Width, Display.Height, Display.ScaleFactor);

	App->UpdateAndRender(App, &Input, &Display, SkipRendering ? NULL : Renderer);

	if(!SkipRendering)
		Renderer->EndFrame(Renderer);

	if(App->WindowState != WindowState)
	{
		const b32 OldFullscreenState = (self.window.styleMask & NSWindowStyleMaskFullScreen) != 0;
		const b32 DesiredFullscreenState = (App->WindowState == AppWindow_Fullscreen);

		if(OldFullscreenState != DesiredFullscreenState)
		{
			DebugLog(OsDebugMessage_Info, STR("Toggling fullscreen"));
			[self.window toggleFullScreen:nil];

			const b32 NewFullscreenState = (self.window.styleMask & NSWindowStyleMaskFullScreen) != 0;

			if(NewFullscreenState)
				WindowState = AppWindow_Fullscreen;

			if(NewFullscreenState != OldFullscreenState)
				DebugLogf(OsDebugMessage_Info, "Switched fullscreen state to %s", DesiredFullscreenState ? "true" : "false");
			else
				DebugLogf(OsDebugMessage_Warning, "Failed to switch fullscreen state to %s", DesiredFullscreenState ? "true" : "false");
		}

		if(App->WindowState != AppWindow_Fullscreen)
		{
			if(App->WindowState == AppWindow_Normal)
			{
				DebugLog(OsDebugMessage_Info, STR("Restoring window"));

				if(self.window.isZoomed)
					[self.window setIsZoomed:NO];
				else if(self.window.isMiniaturized)
					[self.window deminiaturize:nil];

				WindowState = AppWindow_Normal;
			}
			else if(App->WindowState == AppWindow_Maximized)
			{
				if(!self.window.isZoomed)
				{
					DebugLog(OsDebugMessage_Info, STR("Maximizing window"));
					[self.window zoom:nil];
					WindowState = AppWindow_Maximized;
				}
			}
			else if(App->WindowState == AppWindow_Minimized)
			{
				if(!self.window.isMiniaturized)
				{
					DebugLog(OsDebugMessage_Info, STR("Minimizing window"));
					[self.window miniaturize:nil];
					WindowState = AppWindow_Minimized;
				}
			}
		}

		App->WindowState = WindowState;
	}

	if(CapturingCursor != App->CaptureCursor)
	{
		CaptureCursorInWindow(App->CaptureCursor, App->HideCursor, self.window);
		CapturingCursor = App->CaptureCursor;
	}

	InputStateNewFrame(&Input);
}

- (BOOL)acceptsFirstResponder
{
	return YES;
}

- (BOOL)acceptsFirstMouse:(NSEvent*)event
{
	UNUSED(event);
	return YES;
}

- (void)updateTrackingAreas
{
	if(TrackingArea)
	{
		[self removeTrackingArea:TrackingArea];
		TrackingArea = nil;
	}

	NSTrackingAreaOptions Options = NSTrackingMouseEnteredAndExited |
	                                NSTrackingMouseMoved |
	                                /* NSTrackingActiveInKeyWindow | */
	                                NSTrackingActiveAlways |
	                                NSTrackingAssumeInside |
	                                NSTrackingInVisibleRect |
	                                NSTrackingEnabledDuringMouseDrag;
	TrackingArea = [[NSTrackingArea alloc] initWithRect:self.bounds options:Options owner:self userInfo:nil];
	[self addTrackingArea:TrackingArea];
	[super updateTrackingAreas];
}

- (void)keyDown:(NSEvent*)event
{
	const unsigned short KeyCode = event.keyCode;

	if(KeyCode >= ARRAY_COUNT(KeyCodeMap))
		return;

	const char* Chars = event.characters.UTF8String;

	while(*Chars)
	{
		if(Input.Keyboard.CharCount >= MAX_INPUT_CHARS)
			break;

		u32 Codepoint = Utf8ToCodepoint((u8*)Chars);

		// HACK: Convert backspace and delete to make it consistent with windows
		if(Codepoint == 0x7F)
			Codepoint = 0x8;
		else if(Codepoint == 0xF728)
			Codepoint = 0x7F;

		if(Codepoint < 0xF700 || Codepoint > 0xF8FF){ // Ignore code points reserved for function keys
			u32 Modifiers = 0;

			if(event.modifierFlags & NSEventModifierFlagShift)
				Modifiers |= KeyModifier_Shift;

			if(event.modifierFlags & NSEventModifierFlagControl)
				Modifiers |= KeyModifier_Control;

			if(event.modifierFlags & NSEventModifierFlagOption)
				Modifiers |= KeyModifier_Alt;

			if(event.modifierFlags & NSEventModifierFlagCommand)
				Modifiers |= KeyModifier_Command;

			Input.Keyboard.Chars[Input.Keyboard.CharCount].Codepoint = Codepoint;
			Input.Keyboard.Chars[Input.Keyboard.CharCount].Modifiers = Modifiers;
			++Input.Keyboard.CharCount;
		}

		Chars += Utf8CharSize((u8)*Chars);
	}

	if(!Input.Keyboard.Keys[KeyCodeMap[KeyCode]].IsPressed){ // Ignore repeat
		Input.Keyboard.Keys[KeyCodeMap[KeyCode]].IsPressed = true;
		++Input.Keyboard.Keys[KeyCodeMap[KeyCode]].TransitionCount;
	}
}

- (void)keyUp:(NSEvent*)event
{
	const unsigned short KeyCode = event.keyCode;

	if(KeyCode >= ARRAY_COUNT(KeyCodeMap))
		return;

	if(Input.Keyboard.Keys[KeyCodeMap[KeyCode]].IsPressed)
	{
		Input.Keyboard.Keys[KeyCodeMap[KeyCode]].IsPressed = false;
		++Input.Keyboard.Keys[KeyCodeMap[KeyCode]].TransitionCount;
	}
}

- (void)flagsChanged:(NSEvent*)event
{
	const unsigned short KeyCode = event.keyCode;

	if(KeyCode >= ARRAY_COUNT(KeyCodeMap))
		return;

	const enum_keyboard_key    Key      = KeyCodeMap[KeyCode];
	const NSEventModifierFlags ModFlags = event.modifierFlags;
	b8                         Pressed  = false;

	// The flags used to check the left/right modifier key state can be found in IOKit/hidsystem/IOLLEvent.h
	switch(Key)
	{
	case Key_LeftShift:
		Pressed = (ModFlags & NX_DEVICELSHIFTKEYMASK) != 0;
		break;
	case Key_RightShift:
		Pressed = (ModFlags & NX_DEVICERSHIFTKEYMASK) != 0;
		break;
	case Key_LeftControl:
		Pressed = (ModFlags & NX_DEVICELCTLKEYMASK) != 0;
		break;
	case Key_RightControl:
		Pressed = (ModFlags & NX_DEVICERCTLKEYMASK) != 0;
		break;
	case Key_LeftAlt:
		Pressed = (ModFlags & NX_DEVICELALTKEYMASK) != 0;
		break;
	case Key_RightAlt:
		Pressed = (ModFlags & NX_DEVICERALTKEYMASK) != 0;
		break;
	case Key_LeftCommand:
		Pressed = (ModFlags & NX_DEVICELCMDKEYMASK) != 0;
		break;
	case Key_RightCommand:
		Pressed = (ModFlags & NX_DEVICERCMDKEYMASK) != 0;
		break;
	case Key_CapsLock:
		// NOTE: CapsLock works like a toggle key here
		Pressed = (ModFlags & NX_ALPHASHIFTMASK) != 0;
		break;
	default:
		break;
	}

	Input.Keyboard.Keys[Key].IsPressed = Pressed;
	++Input.Keyboard.Keys[Key].TransitionCount;
}

// Mouse input

- (void)updateMousePos:(NSEvent*)event
{
	const NSPoint LocationInWindow = event.locationInWindow;
	Input.Mouse.XPos = MAX((i32)LocationInWindow.x, 0);
	Input.Mouse.YPos = MAX((i32)(self.frame.size.height - LocationInWindow.y), 0);
}

/*
 * HACK: This should be called for all mouse button events.
 *       It checks, whether the mouse is currently in the window and if the cursor should be captured again after the window was out of focus.
 */
- (void)checkCursorCapture:(NSEvent*)event
{
	ASSERT(event.window == self.window);

	if(!g_CapturingCursor && self.window == g_CursorCaptureWindow && NSPointInRect(event.locationInWindow, self.frame))
		CaptureCursorInWindow(true, App->HideCursor, event.window);
}

- (void)mouseDown:(NSEvent*)event
{
	switch(event.type)
	{
	case NSEventTypeLeftMouseDown:
		Input.Mouse.Buttons[MouseButton_Left].IsPressed = true;
		++Input.Mouse.Buttons[MouseButton_Left].TransitionCount;
		[self checkCursorCapture:event];
		break;
	case NSEventTypeRightMouseDown:
		Input.Mouse.Buttons[MouseButton_Right].IsPressed = true;
		++Input.Mouse.Buttons[MouseButton_Right].TransitionCount;
		[self checkCursorCapture:event];
		break;
	case NSEventTypeOtherMouseDown:
		switch(event.buttonNumber)
		{
		case 2:
			Input.Mouse.Buttons[MouseButton_Middle].IsPressed = true;
			++Input.Mouse.Buttons[MouseButton_Middle].TransitionCount;
			break;
		case 3:
			Input.Mouse.Buttons[MouseButton_Extra1].IsPressed = true;
			++Input.Mouse.Buttons[MouseButton_Extra1].TransitionCount;
			break;
		case 4:
			Input.Mouse.Buttons[MouseButton_Extra2].IsPressed = true;
			++Input.Mouse.Buttons[MouseButton_Extra2].TransitionCount;
		}
	default:
		break;
	}

	[self updateMousePos:event];
}

- (void)mouseUp:(NSEvent*)event
{
	switch(event.type)
	{
	case NSEventTypeLeftMouseUp:
		Input.Mouse.Buttons[MouseButton_Left].IsPressed = false;
		++Input.Mouse.Buttons[MouseButton_Left].TransitionCount;
		break;
	case NSEventTypeRightMouseUp:
		Input.Mouse.Buttons[MouseButton_Right].IsPressed = false;
		++Input.Mouse.Buttons[MouseButton_Right].TransitionCount;
		break;
	case NSEventTypeOtherMouseUp:
		switch(event.buttonNumber)
		{
		case 2:
			Input.Mouse.Buttons[MouseButton_Middle].IsPressed = false;
			++Input.Mouse.Buttons[MouseButton_Middle].TransitionCount;
			break;
		case 3:
			Input.Mouse.Buttons[MouseButton_Extra1].IsPressed = false;
			++Input.Mouse.Buttons[MouseButton_Extra1].TransitionCount;
			break;
		case 4:
			Input.Mouse.Buttons[MouseButton_Extra2].IsPressed = false;
			++Input.Mouse.Buttons[MouseButton_Extra2].TransitionCount;
		}
	default:
		break;
	}

	[self updateMousePos:event];
}

- (void)scrollWheel:(NSEvent*)event
{
	if(event.hasPreciseScrollingDeltas)
	{
		// From glfw. The multiplication with 0.1 gives somewhat consistent values
		Input.Mouse.HorizontalScroll += (f32)event.scrollingDeltaX * 0.1f;
		Input.Mouse.VerticalScroll += (f32)event.scrollingDeltaY * 0.1f;
	}
	else
	{
		Input.Mouse.HorizontalScroll += (f32)event.scrollingDeltaX;
		Input.Mouse.VerticalScroll += (f32)event.scrollingDeltaY;
	}

	[self updateMousePos:event];
}

- (void)magnifyWithEvent:(NSEvent*)event
{
	Input.Mouse.Magnification += (f32)event.magnification;
	[self updateMousePos:event];
}

- (void)mouseMoved:(NSEvent*)event
{
	Input.Mouse.IsInside = true;
	Input.Mouse.RelXPos += (f32)event.deltaX;
	Input.Mouse.RelYPos += (f32)event.deltaY;
	[self updateMousePos:event];
}

- (void)mouseDragged:(NSEvent*)event
{
	[self mouseMoved:event];
}

- (void)rightMouseDragged:(NSEvent*)event
{
	[self mouseMoved:event];
}

- (void)otherMouseDragged:(NSEvent*)event
{
	[self mouseMoved:event];
}

- (void)mouseEntered:(NSEvent *)event
{
	Input.Mouse.IsInside = true;

	if(App->HideCursor || App->CaptureCursor)
		[NSCursor hide];
}

- (void)mouseExited:(NSEvent *)event
{
	Input.Mouse.IsInside = false;
	[NSCursor unhide];
}

// Controller input

- (void)controllerDidConnect:(NSNotification*)notification
{
	GCController* Controller = notification.object;
	DebugLogf(OsDebugMessage_Info, "Controller connected: %s", Controller.vendorName.UTF8String);
	GCExtendedGamepad* Gamepad = Controller.extendedGamepad;
	Controller.playerIndex     = GCControllerPlayerIndex1;

	if(Gamepad)
	{
		u32 GamepadIndex = MAX_GAMEPADS;

		for(u32 i = 0; i < MAX_GAMEPADS; ++i)
		{
			if(!ConnectedGamepads[i])
			{
				ConnectedGamepads[i] = Gamepad;
				GamepadIndex = i;
				break;
			}
		}

		if(GamepadIndex >= MAX_GAMEPADS)
		{
			DebugLogf(OsDebugMessage_Warning, "Cannot use newly connected gamepad because the maximum number (%i) is already connected", MAX_GAMEPADS);
			return;
		}

		Input.Gamepads[GamepadIndex].IsActive = true;

		Gamepad.valueChangedHandler = ^(GCExtendedGamepad* gamepad, GCControllerElement* element)
		{
			enum_gamepad_button Button;
			b8                  Pressed;

			if(element == gamepad.buttonA)
			{
				Button = GamepadButton_A;
				Pressed = !!gamepad.buttonA.isPressed;
			}
			else if(element == gamepad.buttonB)
			{
				Button = GamepadButton_B;
				Pressed = !!gamepad.buttonB.isPressed;
			}
			else if(element == gamepad.buttonX)
			{
				Button = GamepadButton_X;
				Pressed = !!gamepad.buttonX.isPressed;
			}
			else if(element == gamepad.buttonY)
			{
				Button = GamepadButton_Y;
				Pressed = !!gamepad.buttonY.isPressed;
			}
			else if(element == gamepad.dpad)
			{
				const b8 UpPressed    = !!gamepad.dpad.up.isPressed;
				const b8 DownPressed  = !!gamepad.dpad.down.isPressed;
				const b8 LeftPressed  = !!gamepad.dpad.left.isPressed;
				const b8 RightPressed = !!gamepad.dpad.right.isPressed;
				b8 DirectionChange = true;

				if(UpPressed != Input.Gamepads[GamepadIndex].Buttons[GamepadButton_DpadUp].IsPressed)
				{
					Button = GamepadButton_DpadUp;
					Pressed = UpPressed;
				}
				else if(DownPressed != Input.Gamepads[GamepadIndex].Buttons[GamepadButton_DpadDown].IsPressed)
				{
					Button = GamepadButton_DpadDown;
					Pressed = DownPressed;
				}
				else if(LeftPressed != Input.Gamepads[GamepadIndex].Buttons[GamepadButton_DpadLeft].IsPressed)
				{
					Button = GamepadButton_DpadLeft;
					Pressed = LeftPressed;
				}
				else if(RightPressed != Input.Gamepads[GamepadIndex].Buttons[GamepadButton_DpadRight].IsPressed)
				{
					Button = GamepadButton_DpadRight;
					Pressed = RightPressed;
				}
				else
				{
					DirectionChange = false;
				}

				Input.Gamepads[GamepadIndex].DPadXAxis = gamepad.dpad.xAxis.value;
				Input.Gamepads[GamepadIndex].DPadYAxis = gamepad.dpad.yAxis.value;

				if(!DirectionChange)
					return;
			}
			else if(element == gamepad.leftShoulder)
			{
				Button = GamepadButton_LeftShoulder;
				Pressed = !!gamepad.leftShoulder.isPressed;
			}
			else if(element == gamepad.rightShoulder)
			{
				Button = GamepadButton_RightShoulder;
				Pressed = !!gamepad.rightShoulder.isPressed;
			}
			else if(element == gamepad.leftTrigger)
			{
				Input.Gamepads[GamepadIndex].LeftTrigger = gamepad.leftTrigger.value;
				Pressed = !!gamepad.leftTrigger.isPressed;

				if(Pressed == Input.Gamepads[GamepadIndex].Buttons[GamepadButton_LeftTrigger].IsPressed)
					return;

				Button = GamepadButton_LeftTrigger;
			}
			else if(element == gamepad.rightTrigger)
			{
				Input.Gamepads[GamepadIndex].RightTrigger = gamepad.rightTrigger.value;
				Pressed = !!gamepad.rightTrigger.isPressed;

				if(Pressed == Input.Gamepads[GamepadIndex].Buttons[GamepadButton_RightTrigger].IsPressed)
					return;

				Button = GamepadButton_RightTrigger;
			}
			else if(element == gamepad.leftThumbstick)
			{
				const b8 UpPressed    = !!gamepad.leftThumbstick.up.isPressed;
				const b8 DownPressed  = !!gamepad.leftThumbstick.down.isPressed;
				const b8 LeftPressed  = !!gamepad.leftThumbstick.left.isPressed;
				const b8 RightPressed = !!gamepad.leftThumbstick.right.isPressed;
				b8 DirectionChange = true;

				if(UpPressed != Input.Gamepads[GamepadIndex].Buttons[GamepadButton_LeftStickUp].IsPressed)
				{
					Button = GamepadButton_LeftStickUp;
					Pressed = UpPressed;
				}
				else if(DownPressed != Input.Gamepads[GamepadIndex].Buttons[GamepadButton_LeftStickDown].IsPressed)
				{
					Button = GamepadButton_LeftStickDown;
					Pressed = DownPressed;
				}
				else if(LeftPressed != Input.Gamepads[GamepadIndex].Buttons[GamepadButton_LeftStickLeft].IsPressed)
				{
					Button = GamepadButton_LeftStickLeft;
					Pressed = LeftPressed;
				}
				else if(RightPressed != Input.Gamepads[GamepadIndex].Buttons[GamepadButton_LeftStickRight].IsPressed)
				{
					Button = GamepadButton_LeftStickRight;
					Pressed = RightPressed;
				}
				else
				{
					DirectionChange = false;
				}

				Input.Gamepads[GamepadIndex].LeftStickXAxis = gamepad.leftThumbstick.xAxis.value;
				Input.Gamepads[GamepadIndex].LeftStickYAxis = gamepad.leftThumbstick.yAxis.value;

				if(!DirectionChange)
					return;
			}
			else if(element == gamepad.leftThumbstickButton)
			{
				Button = GamepadButton_LeftStick;
				Pressed = !!gamepad.leftThumbstickButton.isPressed;
			}
			else if(element == gamepad.rightThumbstick)
			{
				const b8 UpPressed    = !!gamepad.rightThumbstick.up.isPressed;
				const b8 DownPressed  = !!gamepad.rightThumbstick.down.isPressed;
				const b8 LeftPressed  = !!gamepad.rightThumbstick.left.isPressed;
				const b8 RightPressed = !!gamepad.rightThumbstick.right.isPressed;
				b8 DirectionChange = true;

				if(UpPressed != Input.Gamepads[GamepadIndex].Buttons[GamepadButton_RightStickUp].IsPressed)
				{
					Button = GamepadButton_RightStickUp;
					Pressed = UpPressed;
				}
				else if(DownPressed != Input.Gamepads[GamepadIndex].Buttons[GamepadButton_RightStickDown].IsPressed)
				{
					Button = GamepadButton_RightStickDown;
					Pressed = DownPressed;
				}
				else if(LeftPressed != Input.Gamepads[GamepadIndex].Buttons[GamepadButton_RightStickLeft].IsPressed)
				{
					Button = GamepadButton_RightStickLeft;
					Pressed = LeftPressed;
				}
				else if(RightPressed != Input.Gamepads[GamepadIndex].Buttons[GamepadButton_RightStickRight].IsPressed)
				{
					Button = GamepadButton_RightStickRight;
					Pressed = RightPressed;
				}
				else
				{
					DirectionChange = false;
				}

				Input.Gamepads[GamepadIndex].RightStickXAxis = gamepad.rightThumbstick.xAxis.value;
				Input.Gamepads[GamepadIndex].RightStickYAxis = gamepad.rightThumbstick.yAxis.value;

				if(!DirectionChange)
					return;
			}
			else if(element == gamepad.rightThumbstickButton)
			{
				Button = GamepadButton_RightStick;
				Pressed = !!gamepad.rightThumbstickButton.isPressed;
			}
			else if(element == gamepad.buttonOptions)
			{
				Button = GamepadButton_Options;
				Pressed = !!gamepad.buttonOptions.isPressed;
			}
			else if(element == gamepad.buttonMenu)
			{
				Button = GamepadButton_Menu;
				Pressed = !!gamepad.buttonMenu.isPressed;
			}
			else if(element == gamepad.buttonHome)
			{
				Button = GamepadButton_Home;
				Pressed = !!gamepad.buttonHome.isPressed;
			}
			else
			{
				DebugLog(OsDebugMessage_Warning, STR("Unknown gamepad input"));
				return;
			}

			Input.Gamepads[GamepadIndex].Buttons[Button].IsPressed = Pressed;
			++Input.Gamepads[GamepadIndex].Buttons[Button].TransitionCount;
		};
	}
}

- (void)controllerDidDisconnect:(NSNotification*)notification
{
	GCController* Controller = notification.object;

	for(u32 i = 0; i < MAX_GAMEPADS; ++i)
	{
		if(ConnectedGamepads[i] == Controller.extendedGamepad)
		{
			MemoryZero(&Input.Gamepads[i], sizeof(struct gamepad_state));
			ConnectedGamepads[i] = nil;
			break;
		}
	}

	DebugLogf(OsDebugMessage_Info, "Controller disconnected %s", Controller.vendorName.UTF8String);
}

// Window delegate

- (BOOL)windowShouldClose:(NSWindow*)sender
{
	UNUSED(sender);
	DebugLog(OsDebugMessage_Info, STR("Exit requested by attempting to close window"));
	App->State = AppState_ExitRequested;
	return false;
}

- (void)windowDidBecomeKey:(NSNotification*)notification
{
	UNUSED(notification);

	if(g_CursorCaptureWindow == self.window)
	{
		const NSPoint WindowLocation = [self.window convertPointFromScreen:NSEvent.mouseLocation];
		const NSPoint ViewLocation   = [self convertPoint:WindowLocation fromView:nil];
		const BOOL    InWindow       = NSPointInRect(NSEvent.mouseLocation, self.frame);
		const BOOL    InContentView  = NSPointInRect(ViewLocation, self.bounds);

		if(!InWindow || InContentView)
			CaptureCursorInWindow(true, App->HideCursor, self.window); // Only capture the cursor again if the mouse is either in the content view or outside of the window but not in the title bar
	}

	App->OnEvent(App, AppEvent_GainedFocus);
}

- (void)windowDidResignKey:(NSNotification*)notification
{
	UNUSED(notification);
	App->OnEvent(App, AppEvent_LostFocus);

	if(g_CursorCaptureWindow == self.window)
		CaptureCursor(false, App->HideCursor);
}

- (void)windowDidResize:(NSNotification*)notification
{
	UNUSED(notification);

	if(g_CapturingCursor && g_CursorCaptureWindow == self.window)
		MoveCursorToWindow(self.window);
}

/*
 * HACK: For some reason no keyUp or mouseUp events are triggered after switching fullscreen.
 *       To fix it, reset all key and mouse buttons that are currently pressed since having to release and press a key again
 *       is better than pressing it and not getting any input the first time. Also it is unlikely that any keys or buttons
 *       are down anyway when switching to fullscreen.
 */
- (void)releaseKeysAndButtons
{
	for(u32 i = 0; i < Key_MAX; ++i)
	{
		if(Input.Keyboard.Keys[i].IsPressed)
		{
			Input.Keyboard.Keys[i].IsPressed = false;
			++Input.Keyboard.Keys[i].TransitionCount;
		}
	}

	for(u32 i = 0; i < MouseButton_MAX; ++i)
	{
		if(Input.Mouse.Buttons[i].IsPressed)
		{
			Input.Mouse.Buttons[i].IsPressed = false;
			++Input.Mouse.Buttons[i].TransitionCount;
		}
	}
}

- (void)windowDidEnterFullScreen:(NSNotification*)notification
{
	UNUSED(notification);
	App->WindowState = AppWindow_Fullscreen;
	WindowState = AppWindow_Fullscreen;
	[self releaseKeysAndButtons];
}

- (void)windowDidExitFullScreen:(NSNotification*)notification
{
	UNUSED(notification);
	App->WindowState = AppWindow_Normal;
	WindowState = AppWindow_Normal;
	[self releaseKeysAndButtons];
}

- (void)windowDidMiniaturize:(NSNotification*)notification
{
	UNUSED(notification);
	App->WindowState = AppWindow_Minimized;
	WindowState = AppWindow_Minimized;
	[self releaseKeysAndButtons];
}

- (void)windowDidDeminiaturize:(NSNotification *)notification
{
	UNUSED(notification);
	App->WindowState = AppWindow_Normal;
	WindowState = AppWindow_Normal;
	[self releaseKeysAndButtons];
}

- (void)windowDidMove:(NSNotification*)notification
{
	UNUSED(notification);

	if(g_CapturingCursor && g_CursorCaptureWindow == self.window)
		MoveCursorToWindow(self.window);
}

@end

/*
 * Main window class
 */

@interface MacOsWindow : NSWindow
{
	struct application_interface* App;
}
@end

@implementation MacOsWindow : NSWindow

- (id)initWithApp:(struct application_interface*)app renderer:(struct render_interface*)renderer width:(u32)width height:(u32)height
{
	self = [super initWithContentRect:NSMakeRect(0, 0, width, height)
		            styleMask:NSWindowStyleMaskTitled |
		                      NSWindowStyleMaskClosable |
		                      NSWindowStyleMaskMiniaturizable |
		                      NSWindowStyleMaskResizable
		            backing:NSBackingStoreBuffered
		            defer:NO];

	if(self)
	{
		App = app;
		MacOsWindowContentView* ContentView = [[MacOsWindowContentView alloc] initWithApp:app andRenderer:renderer];
		self.delegate = ContentView;
		self.collectionBehavior = NSWindowCollectionBehaviorFullScreenPrimary;
		self.contentView = ContentView;
		[self makeFirstResponder:self.contentView];
	}

	return self;
}

- (void)handleQuitEvent:(NSAppleEventDescriptor*)event withReplyEvent:(NSAppleEventDescriptor*)replyEvent
{
	UNUSED(event);
	UNUSED(replyEvent);
	DebugLog(OsDebugMessage_Info, STR("Exit requested via quit event"));
	App->State = AppState_ExitRequested;
}

// It is necessary to implement this function to avoid getting a system sound when a key is pressed
- (void)keyDown:(NSEvent*)event
{
	UNUSED(event);
}
@end

static NSWindow* MacOsCreateMainWindow(struct string Title, u32 Width, u32 Height, b32 AlwaysOnTop, struct application_interface* App, struct render_interface* Renderer)
{
	@autoreleasepool
	{
		DebugLogf(OsDebugMessage_Info, "Creating main window - Title: '%.*s', Dimensions: %ix%i", EXPAND_STRING(Title), Width, Height);

		NSWindow* Window = [[MacOsWindow alloc] initWithApp:App renderer:Renderer width:Width height:Height];

		if(!Window)
			MacOsUserMessage(OsMessage_FatalError, STR("Failed to create window"));

		[Window cascadeTopLeftFromPoint:NSMakePoint(20, 20)];
		Window.minSize = NSMakeSize(64, 64);
		Window.title = [[NSString alloc] initWithBytes:Title.Data length:Title.Length encoding:NSUTF8StringEncoding];
		Window.backgroundColor = NSColor.darkGrayColor;
		[Window makeKeyAndOrderFront:nil];
		[Window makeMainWindow];

		if(AlwaysOnTop)
			[Window setLevel:NSFloatingWindowLevel];

		// Catching case when user quits app by right-clicking the dock icon
		[NSAppleEventManager.sharedAppleEventManager setEventHandler:Window
		                                             andSelector:@selector(handleQuitEvent:withReplyEvent:)
		                                             forEventClass:kCoreEventClass
		                                             andEventID:kAEQuitApplication];

		return Window;
	}
}

/*
 * Initialization
 */

static b32 SetupAppSpecificPaths(struct string AppName)
{
	@autoreleasepool
	{
		if(AppName.Length == 0)
			AppName = STR("DefaultApp");

		NSString*           ApplicationSupportNSString = NSSearchPathForDirectoriesInDomains(NSApplicationSupportDirectory, NSUserDomainMask, YES).lastObject;
		const struct string ApplicationSupportDir      = StringFromCString(ApplicationSupportNSString.UTF8String);

		if(ApplicationSupportDir.Length >= ARRAY_COUNT(g_UserPathBuffer) - 2)
		{
			DebugLogf(OsDebugMessage_Error, "Application Support directory path is too long: %s", ApplicationSupportNSString.UTF8String);
			return false;
		}

		// User path

		{
			MemoryCopy(g_UserPathBuffer, ApplicationSupportDir.Data, ApplicationSupportDir.Length);
			g_UserPathBuffer[ApplicationSupportDir.Length] = '\0';
			g_UserPath = StringFromCString(g_UserPathBuffer);

			if(g_UserPath.Data[g_UserPath.Length - 1] != '/')
				g_UserPathBuffer[g_UserPath.Length++] = '/';

			if(g_UserPath.Length + AppName.Length + 2 >= ARRAY_COUNT(g_UserPathBuffer))
			{
				DebugLogf(OsDebugMessage_Error, "User path is too long: %.*s%.*s", EXPAND_STRING(g_UserPath), EXPAND_STRING(AppName));
				return false;
			}

			struct string_buffer TempBuffer = MakeStringBuffer(g_UserPathBuffer, sizeof(g_UserPathBuffer));
			TempBuffer.Used = g_UserPath.Length;
			g_UserPath.Length += OsMakeValidDirectoryOrFileName(AppName, true, &TempBuffer).Length;
			g_UserPath.Length += StringBufferPush(&TempBuffer, STR("/")).Length;
		}

		// Save path

		{
			MemoryCopy(g_SavePathBuffer, g_UserPathBuffer, ARRAY_COUNT(g_UserPathBuffer));
			g_SavePath = MakeString((const u8*)g_SavePathBuffer, g_UserPath.Length);

			const struct string SaveDir = STR("Saves/");

			if(g_SavePath.Length + SaveDir.Length + 2 >= ARRAY_COUNT(g_UserPathBuffer))
			{
				DebugLogf(OsDebugMessage_Error, "Save path is too long: %.*s%.*s%.*s", EXPAND_STRING(g_UserPath), EXPAND_STRING(AppName), EXPAND_STRING(SaveDir));
				return false;
			}

			struct string_buffer TempBuffer = MakeStringBuffer(g_SavePathBuffer, sizeof(g_SavePathBuffer));
			TempBuffer.Used = g_SavePath.Length;
			g_SavePath.Length += StringBufferPush(&TempBuffer, SaveDir).Length;
		}

		// Temp path

		{
			NSString*           TempDirNSString = NSTemporaryDirectory();
			const struct string TempDir         = StringFromCString(TempDirNSString.UTF8String);

			if(TempDir.Length + AppName.Length + 2 >= ARRAY_COUNT(g_UserPathBuffer))
			{
				DebugLogf(OsDebugMessage_Error, "Temp path is too long: %.*s%.*s", EXPAND_STRING(g_TempPath), EXPAND_STRING(AppName));
				return false;
			}

			MemoryCopy(g_TempPathBuffer, TempDir.Data, TempDir.Length);
			g_TempPathBuffer[TempDir.Length] = '\0';
			g_TempPath = StringFromCString(g_TempPathBuffer);

			if(g_TempPath.Data[g_TempPath.Length - 1] != '/')
				g_TempPathBuffer[g_TempPath.Length++] = '/';

			struct string_buffer TempBuffer = MakeStringBuffer(g_TempPathBuffer, sizeof(g_TempPathBuffer));
			TempBuffer.Used = g_TempPath.Length;
			g_TempPath.Length += OsMakeValidDirectoryOrFileName(AppName, false, &TempBuffer).Length;
			g_TempPath.Length += StringBufferPush(&TempBuffer, STR("/")).Length;
		}

		return true;
	}
}

static b32 InitializeMacOsLayer(void)
{
	@autoreleasepool
	{
		/*
		 * The cwd is "/" by default if the app is started via Finder.
		 * This is not ideal because it would give the filesystem functions access to the entire system.
		 * So just chdir to the executable directory.
		 */
		{
			char Buffer[MAX_PATH_LENGTH];
			if(getcwd(Buffer, ARRAY_COUNT(Buffer)) && strcmp(Buffer, "/") == 0)
			{
				uint32_t BufferSize = ARRAY_COUNT(Buffer);
				if(_NSGetExecutablePath(Buffer, &BufferSize) >= 0)
				{
					Buffer[PathWithoutFileName(StringFromCString(Buffer)).Length] = '\0';
					chdir(Buffer);
				}
			}
		}

		g_Log = os_log_create("com.lel.macos", "DebugLog");

		NSProcessInfo* processInfo = NSProcessInfo.processInfo;

		DebugLogf(OsDebugMessage_Info, "macOS %s", processInfo.operatingSystemVersionString.UTF8String);
		DebugLogf(OsDebugMessage_Info, "Logical cpu cores: %i", processInfo.activeProcessorCount);
		DebugLogf(OsDebugMessage_Info, "Physical memory: %i gb", processInfo.physicalMemory / GIGABYTES(1));

		// Initialize os interface

		// If we're an app bundle, we're a GUI app and display user messages using a message box (might be overridden if the app reports itself as a console app in its Startup function)
		g_ErrorMessageBox = NSBundle.mainBundle && NSBundle.mainBundle.bundleIdentifier;

		g_MacOs.ProcessorCount    = (u32)processInfo.activeProcessorCount;
		g_MacOs.PhysicalMemory    = processInfo.physicalMemory;
		g_MacOs.PageSize          = (usize)getpagesize();
		g_MacOs.CommitMemory      = MacOsCommitMemory;
		g_MacOs.DecommitMemory    = MacOsDecommitMemory;
		g_MacOs.Nanoseconds       = MacOsNanoseconds;
		g_MacOs.LocalTime         = MacOsLocalTime;
		g_MacOs.Sleep             = MacOsSleep;
		g_MacOs.ConsoleMessage    = MacOsConsoleMessage;
		g_MacOs.UserMessage       = MacOsUserMessage;
		g_MacOs.DebugMessage      = MacOsDebugMessage;
		g_MacOs.MakeDirectory     = MacOsMakeDirectory;
		g_MacOs.FindFile          = MacOsFindFile;
		g_MacOs.FindMatchingFiles = MacOsFindMatchingFiles;
		g_MacOs.RealPath          = MacOsRealPath;
		g_MacOs.OpenFile          = MacOsOpenFile;
		g_MacOs.CloseFile         = MacOsCloseFile;
		g_MacOs.ReadFile          = MacOsReadFile;
		g_MacOs.WriteFile         = MacOsWriteFile;
		g_MacOs.FilePos           = MacOsFilePos;
		g_MacOs.SetFilePos        = MacOsSetFilePos;
		g_MacOs.CopyFile          = MacOsCopyFile;
		g_MacOs.DeleteFile        = MacOsDeleteFile;
		g_MacOs.QueryInterface    = MacOsQueryInterface;

		// Initialize base and current working directory

		NSBundle* Bundle = [NSBundle mainBundle];

		if(Bundle && Bundle.bundleIdentifier)
		{
			const struct string ResourcesDir = StringFromCString(Bundle.resourcePath.UTF8String);

			if(ResourcesDir.Length >= ARRAY_COUNT(g_BasePathBuffer) - 2)
			{
				DebugLogf(OsDebugMessage_Error, "Resource directory path is too long: %.*s", EXPAND_STRING(ResourcesDir));
				return false;
			}

			MemoryCopy(g_BasePathBuffer, ResourcesDir.Data, ResourcesDir.Length);
			g_BasePathBuffer[ResourcesDir.Length] = '\0';
		}
		else
		{
			uint32_t BufferSize = sizeof(g_BasePathBuffer);

			if(_NSGetExecutablePath(g_BasePathBuffer, &BufferSize) < 0)
			{
				DebugLog(OsDebugMessage_Error, STR("Path to executable is too long"));
				return false;
			}

			char* RealPath = realpath(g_BasePathBuffer, NULL);

			if(RealPath)
			{
				const usize Len = CStringLength(RealPath);

				if(Len >= sizeof(g_BasePathBuffer) + 2)
				{
					DebugLogf(OsDebugMessage_Error, "Path to executable is too long: %s", RealPath);
					free(RealPath);
					return false;
				}

				const struct string ExecutableDir = PathWithoutFileName(StringFromCString(RealPath));
				MemoryCopy(g_BasePathBuffer, ExecutableDir.Data, ExecutableDir.Length);
				g_BasePathBuffer[ExecutableDir.Length] = '\0';
				free(RealPath);
			}
		}

		g_BasePath = StringFromCString(g_BasePathBuffer);

		if(g_BasePath.Data[g_BasePath.Length - 1] != '/')
			g_BasePathBuffer[g_BasePath.Length++] = '/';

		if(!getcwd(g_CurrPathBuffer, ARRAY_COUNT(g_CurrPathBuffer) - 2))
		{
			DebugLog(OsDebugMessage_Error, STR("Current working directory path is too long"));
			return false;
		}

		g_CurrPath = StringFromCString(g_CurrPathBuffer);

		if(g_CurrPath.Data[g_CurrPath.Length - 1] != '/')
			g_CurrPathBuffer[g_CurrPath.Length++] = '/';

		if(!SetupAppSpecificPaths(STR("DefaultApp")))
			return false;
	}

	return true;
}

struct module_info{
	struct string Name;
	u64           LastModified;
	void*         Handle;
};

#ifndef STATIC_BUILD
static b32 ReloadModule(struct module_info* Module, struct string ModuleNamePrefix)
{
	@autoreleasepool
	{
		u8                   ModulePathBufferData[MAX_PATH_LENGTH * 2];
		struct string_buffer ModulePathBuffer = STR_BUFFER(ModulePathBufferData);
		NSBundle*            Bundle           = NSBundle.mainBundle;
		struct string        ModulePath;

		if(Bundle && Bundle.bundleIdentifier)
		{
			ModulePath = StringFromCString(Bundle.builtInPlugInsPath.UTF8String);
		}
		else
		{
			ModulePath = g_BasePath;
			ModulePath = PathConcat(ModulePath, STR("Modules"), &ModulePathBuffer);
		}

		if(ModuleNamePrefix.Length > 0 && !StringStartsWithCaseInsensitive(Module->Name, ModuleNamePrefix))
		{
			ModulePath = PathConcat(ModulePath, ModuleNamePrefix, &ModulePathBuffer);
			ModulePath = StringConcat(ModulePath, Module->Name, &ModulePathBuffer);
		}
		else
		{
			ModulePath = PathConcat(ModulePath, Module->Name, &ModulePathBuffer);
		}

		const struct string ModuleExt = STR(".dylib");

		if(!StringEndsWithCaseInsensitive(ModulePath, ModuleExt))
			ModulePath = StringConcat(ModulePath, ModuleExt, &ModulePathBuffer);

		// Add zero terminator so ModulePath.Data can be used directly instead of having to copy to a separate temporary buffer
		ASSERT(ModulePathBuffer.Used < ModulePathBuffer.Size);
		ModulePathBuffer.Data[ModulePathBuffer.Used] = '\0';

		struct stat sb;

		if(stat((const char*)ModulePath.Data, &sb) == 0)
		{
			if(Module->LastModified != (u64)sb.st_mtime || !Module->Handle)
			{
				Module->LastModified = (u64)sb.st_mtime;

				if(Module->Handle)
				{
					DebugLogf(OsDebugMessage_Info, "dlclose %.*s (%p)", EXPAND_STRING(ModulePath), Module->Handle);
					dlclose(Module->Handle);
				}

				Module->Handle = dlopen((const char*)ModulePath.Data, RTLD_LAZY);
				DebugLogf(Module->Handle ? OsDebugMessage_Info : OsDebugMessage_Error, "dlopen %.*s (%p) - error: %s", EXPAND_STRING(ModulePath), Module->Handle, dlerror());

				return Module->Handle != NULL;
			}
		}
		else
		{
			DebugLogf(OsDebugMessage_Error, "Unable to find module '%.*s' at %.*s", EXPAND_STRING(Module->Name), EXPAND_STRING(ModulePath));
		}
	}

	return false;
}
#endif

#ifdef STATIC_BUILD
void InitializeApplicationInterface(struct application_interface* Interface);
#endif

static b32 ReloadAppModule(struct module_info* Module, struct application_interface* Interface)
{
#ifndef STATIC_BUILD
	if(ReloadModule(Module, STR("app_")))
	{
		initialize_application_interface* InitInterface = (initialize_application_interface*)dlsym(Module->Handle, "InitializeApplicationInterface");

		if(!InitInterface)
			MacOsUserMessage(OsMessage_FatalError, STR("InitializeApplicationInterface not found in app module"));

		InitInterface(Interface);

		return true;
	}

	return false;
#else
	UNUSED(Module);
	InitializeApplicationInterface(Interface);
	return true;
#endif
}

#ifdef STATIC_BUILD
void InitializeRenderInterface(struct render_interface* Renderer);
#endif

static b32 ReloadRenderModule(struct module_info* Module, struct render_interface* Renderer)
{
#ifndef STATIC_BUILD
	if(ReloadModule(Module, STR("render_")))
	{
		initialize_render_interface* InitInterface = (initialize_render_interface*)dlsym(Module->Handle, "InitializeRenderInterface");

		if(!InitInterface)
			MacOsUserMessage(OsMessage_FatalError, STR("InitializeRenderInterface not found in app module"));

		InitInterface(Renderer);

		return true;
	}

	return false;
#else
	UNUSED(Module);
	InitializeRenderInterface(Renderer);
	return true;
#endif
}

// Entry point

static void SignalHandler(int Signal)
{
	UNUSED(Signal);
	g_Interrupted = true;
}

static void InitGuiApp(struct string AppName)
{
	[NSApplication sharedApplication];
	[NSApp setActivationPolicy:NSApplicationActivationPolicyRegular];

	// Initialize main menu bar

	NSMenu*     MainMenu = [NSMenu new];
	NSMenuItem* Item     = [NSMenuItem new];
	NSString*   QuitText = [[NSString alloc] initWithFormat:@"Quit %.*s", EXPAND_STRING(AppName)];

	Item.submenu           = [NSMenu new];
	Item.submenu.itemArray = @[[[NSMenuItem alloc] initWithTitle:QuitText action:@selector(handleQuitEvent:withReplyEvent:) keyEquivalent:@"q"]];
	MainMenu.itemArray     = @[Item];
	NSApp.mainMenu         = MainMenu;

	g_ErrorMessageBox = true;
}

int main(int argc, char** argv)
{
	if(!InitializeMacOsLayer())
	{
		MacOsUserMessage(OsMessage_FatalError, STR("Failed to initialize platform"));
		return 1;
	}

	struct os_file_info InitCfgFile = {0};
	InitCfgFile.Prefix = OsPathPrefix_Base;
	InitCfgFile.Path   = STR("init.cfg");
	OsReadInitConfig(&g_MacOs, &argc, &argv, &InitCfgFile, &g_Config);

	struct application_interface App = {0};
	struct module_info AppModule = {.Name = g_Config.App};

	if(!ReloadAppModule(&AppModule, &App))
	{
		MacOsUserMessage(OsMessage_FatalError, STR("Failed to load app"));
		return 1;
	}

	if(!SetupAppSpecificPaths(App.AppName))
	{
		MacOsUserMessage(OsMessage_FatalError, STR("Failed to set up the application specific paths"));
		return 1;
	}

	// Read config again from the user directory now that the path is initialized
	InitCfgFile.Prefix = OsPathPrefix_User;
	OsReadInitConfig(&g_MacOs, NULL, NULL, &InitCfgFile, &g_Config);

	// Reload app module if the config overrides the name
	if(g_Config.App.Length > 0 && !StringEqualCaseInsensitive(AppModule.Name, g_Config.App))
	{
		AppModule.Name = g_Config.App;

		if(!ReloadAppModule(&AppModule, &App))
		{
			MacOsUserMessage(OsMessage_FatalError, STR("Failed to load app"));
			return 1;
		}

		SetupAppSpecificPaths(App.AppName);
	}

	DebugLogf(OsDebugMessage_Info, "Base path: %.*s", EXPAND_STRING(g_BasePath));
	DebugLogf(OsDebugMessage_Info, "User path: %.*s", EXPAND_STRING(g_UserPath));
	DebugLogf(OsDebugMessage_Info, "Save path: %.*s", EXPAND_STRING(g_SavePath));
	DebugLogf(OsDebugMessage_Info, "Temp path: %.*s", EXPAND_STRING(g_TempPath));
	DebugLogf(OsDebugMessage_Info, "Curr path: %.*s", EXPAND_STRING(g_CurrPath));

	// Allocate application memory

	ASSERT(g_MacOs.PhysicalMemory > 0);
	const usize MemorySize = g_Config.Memory > 0 ? g_Config.Memory : g_MacOs.PhysicalMemory;
	void*       Memory     = mmap(NULL, MemorySize, PROT_NONE, MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);

	if(!Memory || Memory == MAP_FAILED)
	{
		MacOsUserMessage(OsMessage_FatalError, STR("Failed to reserve memory"));
		return 1;
	}

	DebugLogf(OsDebugMessage_Info, "Total reserved memory: %.2f mb", (f32)MemorySize / MEGABYTES(1));

	// Initialize application

	struct string           StartupError   = {0};
	struct app_startup_info StartupInfo    = {.WindowWidth = 800, .WindowHeight = 600};
	struct app_os_info      OsInfo         = {&g_MacOs, argv, (u32)argc, Memory, MemorySize};
	b32                     AppInitialized = App.Startup(&App, &OsInfo, &StartupInfo, &StartupError);

	if(StartupInfo.AppType == App_GUI)
		InitGuiApp(App.AppName); // Initialize gui even if app failed to initialize so a message box can be shown

	if(!AppInitialized)
	{
		MacOsUserMessage(OsMessage_FatalError, StartupError.Length > 0 ? StartupError : STR("Failed to initialize app"));
		return 1;
	}

	const usize AppMemorySize = ALIGN_UP(StartupInfo.MemoryBudget, g_MacOs.PageSize);

	if(AppMemorySize > MemorySize)
	{
		MacOsUserMessage(OsMessage_FatalError, STR("Application requested more than the available memory"));
		return 1;
	}

	DebugLogf(OsDebugMessage_Info, "Memory reserved for app: %.2f mb", (f32)AppMemorySize / MEGABYTES(1));

	// Run main loop with message pump for GUI apps

	if(StartupInfo.AppType == App_GUI)
	{
		signal(SIGINT, SignalHandler);
		signal(SIGTERM, SignalHandler);

		struct render_interface Renderer     = {0};
		struct module_info      RenderModule = {.Name = g_Config.Renderer};

		if(!ReloadRenderModule(&RenderModule, &Renderer))
		{
			MacOsUserMessage(OsMessage_FatalError, STR("Failed to load renderer"));
			return 1;
		}

		NSWindow* MainWindow = MacOsCreateMainWindow(
			StartupInfo.WindowTitle.Length > 0 ? StartupInfo.WindowTitle : App.AppName,
			StartupInfo.WindowWidth,
			StartupInfo.WindowHeight,
			DEBUG,
			&App,
			&Renderer);

		const usize RendererMemorySize = MemorySize - AppMemorySize;
		void*       MemoryRenderer     = (u8*)Memory + AppMemorySize;

		DebugLogf(OsDebugMessage_Info, "Memory available to renderer: %.2f mb", (f32)RendererMemorySize / MEGABYTES(1));

		StartupError = (struct string){0};

		if(!Renderer.Initialize(&Renderer, (__bridge void*)MainWindow, MemoryRenderer, RendererMemorySize, &g_MacOs, &StartupError))
		{
			MacOsUserMessage(OsMessage_FatalError, StartupError.Length > 0 ? StartupError : STR("Failed to initialize renderer"));
			return 1;
		}

		[NSApp finishLaunching];
		[NSApp activateIgnoringOtherApps:YES];

		DebugLog(OsDebugMessage_Info, STR("Entering main loop"));

		while(App.State == AppState_Running)
		{
#if !defined(STATIC_BUILD) && !defined(SHIPPING_BUILD)
			App.WasReloaded      = ReloadAppModule(&AppModule, &App);
			Renderer.WasReloaded = ReloadRenderModule(&RenderModule, &Renderer);
#endif

			@autoreleasepool
			{
				NSEvent* Event;
				NSDate*  UntilDate = App.WaitEvents ? NSDate.distantFuture : nil;

				while((Event = [NSApp nextEventMatchingMask:NSEventMaskAny untilDate:UntilDate inMode:NSDefaultRunLoopMode dequeue:YES]))
				{
					[NSApp sendEvent:Event];
					UntilDate = nil;
				}
			}

			if(g_Interrupted)
			{
				DebugLog(OsDebugMessage_Info, STR("Interrupted"));
				App.State = AppState_ExitRequested;
				g_Interrupted = false;
			}

			// The app is updated and rendered in the drawRect function of the window's content view which is triggered here
			MainWindow.contentView.needsDisplay = YES;
		}

		DebugLog(OsDebugMessage_Info, STR("Exiting main loop"));
		Renderer.Shutdown(&Renderer);
		MainWindow = nil;
	}

	DebugLog(OsDebugMessage_Info, STR("Shutting down"));
	App.Shutdown(&App);

	return App.ExitCode;
}
