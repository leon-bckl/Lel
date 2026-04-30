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

static OsInterface   g_MacOs;
static OsInitConfig  g_Config;

static char          g_BasePathBuffer[MAX_PATH_LENGTH];
static String        g_BasePath;
static char          g_UserPathBuffer[MAX_PATH_LENGTH];
static String        g_UserPath;
static char          g_SavePathBuffer[MAX_PATH_LENGTH];
static String        g_SavePath;
static char          g_TempPathBuffer[MAX_PATH_LENGTH];
static String        g_TempPath;
static char          g_CurrPathBuffer[MAX_PATH_LENGTH];
static String        g_CurrPath;

static volatile sig_atomic_t g_Interrupted     = false;
static b32                   g_ErrorMessageBox = true;

static NSWindow*     g_CursorCaptureWindow;
static b32           g_CapturingCursor = false;

static os_log_t      g_Log = OS_LOG_DEFAULT;

// Helpers

static void DebugLog(OsDebugMessageType type, String message)
{
	os_log_type_t logType;

	switch(type)
	{
	case OsDebugMessage_Warning:
	case OsDebugMessage_Error:
		logType = OS_LOG_TYPE_ERROR;
		break;
	default:
		logType = OS_LOG_TYPE_DEBUG;
	}

	printf("%.*s\n", EXPAND_STRING(message));
	os_log_with_type(g_Log, logType, "%{public}.*s", EXPAND_STRING(message));
}

static void DebugLogf(OsDebugMessageType type, const char* fmt, ...)
{
	char    buffer[1024];
	va_list ap;
	va_start(ap, fmt);
	int     len = vsnprintf(buffer, sizeof(buffer), fmt, ap);
	va_end(ap);

	if(len > 0)
	{
		if(len > (int)sizeof(buffer))
			len = sizeof(buffer);

		DebugLog(type, MakeString((const u8*)buffer, (usize)len));
	}
}

static b32 AssemblePath(OsPathPrefix prefix, String path, char* buffer, usize bufferSize)
{
	if(prefix != OsPathPrefix_None && !OsIsSafeRelativePath(path))
	{
		ASSERT(!"Unsafe relative path");
		DebugLogf(OsDebugMessage_Error, "Unsafe relative path: %.*s", EXPAND_STRING(path));
		return false;
	}

	String basePath;

	switch(prefix)
	{
	case OsPathPrefix_None:
		basePath = STR("");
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

	if(bufferSize <= basePath.len + path.len + 2)
	{
		ASSERT(!"Path too long");
		DebugLog(OsDebugMessage_Error, STR("AssemblePath: Buffer not large enough"));
		return false;
	}

	StringBuffer stringBuffer  = MakeStringBuffer(buffer, bufferSize);
	const String assembledPath = PathConcat(basePath, path, &stringBuffer);

	buffer[assembledPath.len] = '\0';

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
	void*       memoryPageAligned = (void*)ALIGN_DOWN((uptr)memory, g_MacOs.pageSize);
	const usize alignmentOffset   = (uptr)memory - (uptr)memoryPageAligned;
	const usize pageAlignedSize   = ALIGN_UP(size + alignmentOffset, g_MacOs.pageSize);
	return mprotect(memoryPageAligned, pageAlignedSize, PROT_READ | PROT_WRITE) != -1;
}

static OS_DECOMMIT_MEMORY(MacOsDecommitMemory)
{
	void*       memoryPageAligned = (void*)ALIGN_DOWN((uptr)memory, g_MacOs.pageSize);
	const usize alignmentOffset   = (uptr)memory - (uptr)memoryPageAligned;
	const usize pageAlignedSize   = ALIGN_UP(size + alignmentOffset, g_MacOs.pageSize);
	mprotect(memoryPageAligned, pageAlignedSize, PROT_NONE);
}

static OS_NANOSECONDS(MacOsNanoseconds)
{
	return clock_gettime_nsec_np(CLOCK_MONOTONIC_RAW);
}

static OS_TIME(MacOsLocalTime)
{
	struct timespec timeSpec;
	u16             milliseconds;

	clock_gettime(CLOCK_REALTIME, &timeSpec);

	// Round nanoseconds to milliseconds
	if(timeSpec.tv_nsec >= 999500000)
	{
		timeSpec.tv_sec++;
		milliseconds = 0;
	}
	else
	{
		milliseconds = (u16)((timeSpec.tv_nsec + 500000) / 1000000);
	}

	struct tm* localTime = localtime(&timeSpec.tv_sec);
	ASSERT(localTime);

	if(localTime)
	{
		dateTime->year        = (u16)localTime->tm_year + 1900;
		dateTime->millisecond = milliseconds;
		dateTime->second      = (u8)localTime->tm_sec;
		dateTime->minute      = (u8)localTime->tm_min;
		dateTime->hour        = (u8)localTime->tm_hour;
		dateTime->day         = (u8)localTime->tm_mday;
		dateTime->month       = (u8)localTime->tm_mon + 1;
		dateTime->dayOfWeek   = (u8)localTime->tm_wday + 1;
	}
}

static OS_SLEEP(MacOsSleep)
{
	const long      nanoseconds = milliseconds * 1000000l;
	struct timespec timeSpec;

	timeSpec.tv_nsec = nanoseconds % 1000000000l;
	timeSpec.tv_sec = (nanoseconds - timeSpec.tv_nsec) / 1000000000l;

	if(nanosleep(&timeSpec, 0) == -1 && !IsDebuggerPresent())
		g_Interrupted = true;
}

static OS_CONSOLE_MESSAGE(MacOsConsoleMessage)
{
	fwrite(message.data, sizeof(message.data[0]), message.len, type == OsConsole_Stdout ? stdout : stderr);
}

static OS_USER_MESSAGE(MacOsUserMessage)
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

	@autoreleasepool
	{
		const char* msgTypeStr[] = {
			"Info",
			"Warning",
			"Error",
			"Fatal Error"
		};

		if(g_ErrorMessageBox)
		{
			NSAlert* alert = [NSAlert new];

			switch(type)
			{
			case OsMessage_Warning:
				alert.alertStyle = NSAlertStyleWarning;
				break;
			case OsMessage_Error:
			case OsMessage_FatalError:
				alert.alertStyle = NSAlertStyleCritical;
				break;
			default:
				alert.alertStyle = NSAlertStyleInformational;
			}

			alert.window.level    = NSModalPanelWindowLevel;
			alert.messageText     = [[NSString alloc] initWithUTF8String:msgTypeStr[type]];
			alert.informativeText = [[NSString alloc] initWithBytes:message.data length:message.len encoding:NSUTF8StringEncoding];
			[alert addButtonWithTitle:@"OK"];
			[NSApp activateIgnoringOtherApps:YES];
			[alert runModal];
		}
		else
		{
			OsConsoleOut out = type >= OsMessage_Warning ? OsConsole_Stderr : OsConsole_Stdout;
			MacOsConsoleMessage(out, StringFromCString(msgTypeStr[type]));
			MacOsConsoleMessage(out, STR(": "));
			MacOsConsoleMessage(out, message);
			MacOsConsoleMessage(out, STR("\n"));
		}
	}

	if(type == OsMessage_FatalError)
		abort();
}

static OS_DEBUG_MESSAGE(MacOsDebugMessage)
{
	DebugLog(type, message);
}

static OS_MAKE_DIRECTORY(MacOsMakeDirectory)
{
	char pathBuffer[MAX_PATH_LENGTH];

	if(!AssemblePath(prefix, path, pathBuffer, ARRAY_COUNT(pathBuffer)))
		return false;

	for(char* c = *pathBuffer == '/' ? pathBuffer + 1 : pathBuffer; *c; ++c)
	{
		while(*c && *c != '/')
			++c;

		const char curr = *c;

		*c = '\0';

		if(access(pathBuffer, F_OK) != 0)
		{
			if(mkdir(pathBuffer, S_IRWXU | S_IRWXG | S_IROTH | S_IXOTH))
				return false;
		}

		*c = curr;
	}

	return true;
}

static OS_FIND_FILE(MacOsFindFile)
{
	char pathBuffer[MAX_PATH_LENGTH];

	if(!AssemblePath(prefix, path, pathBuffer, ARRAY_COUNT(pathBuffer)))
		return false;

	struct stat sb;

	if(stat(pathBuffer, &sb) != 0)
		return false;

	out->prefix       = prefix;
	out->path         = path;
	out->flags        = S_ISDIR(sb.st_mode) ? FileInfo_Directory : 0;
	out->size         = (u64)sb.st_size;
	out->lastModified = (OsFileTime)sb.st_mtime;

	return true;
}

static OS_FIND_MATCHING_FILES(MacOsFindMatchingFiles)
{
	char tempPath[MAX_PATH_LENGTH];

	if(!AssemblePath(prefix, path, tempPath, ARRAY_COUNT(tempPath)))
		return;

	usize       dirPathLen        = CStringLength(tempPath);
	const usize relativePathStart = dirPathLen - path.len;

	if(!IsPathSeparator((u32)tempPath[dirPathLen - 1]))
	{
		if(dirPathLen + 2 >= ARRAY_COUNT(tempPath))
			return;

		tempPath[dirPathLen++] = '/';
		tempPath[dirPathLen]   = '\0';
	}

	DIR* dir = opendir(tempPath);

	if(!dir)
		return;

	char patternBuffer[128];

	if(pattern.len >= ARRAY_COUNT(patternBuffer))
		return;

	MemoryCopy(patternBuffer, pattern.data, pattern.len);
	patternBuffer[pattern.len] = '\0';

	for(struct dirent* entry = readdir(dir); entry; entry = readdir(dir))
	{
		if(entry->d_name[0] == '.')
		{
			if(entry->d_name[1] == '\0' || (entry->d_name[1] == '.' && entry->d_name[2] == '\0'))
				continue;
		}

		if(fnmatch(patternBuffer, entry->d_name, FNM_CASEFOLD) != 0)
			continue;

		const String fileName = StringFromCString(entry->d_name);

		if(dirPathLen + fileName.len + 1 >= ARRAY_COUNT(tempPath))
			continue;

		MemoryCopy(tempPath + dirPathLen, fileName.data, fileName.len);
		tempPath[dirPathLen + fileName.len] = '\0';

		struct stat sb;

		if(stat(tempPath, &sb) != 0)
			continue;

		OsFileInfo fileInfo;
		fileInfo.prefix       = prefix;
		fileInfo.path         = MakeString((u8*)tempPath + relativePathStart, dirPathLen - relativePathStart + fileName.len);
		fileInfo.flags        = S_ISDIR(sb.st_mode) ? FileInfo_Directory : 0;
		fileInfo.size         = (u64)sb.st_size;
		fileInfo.lastModified = (OsFileTime)sb.st_mtime;

		if(!callback(&fileInfo, userData))
			break;
	}

	closedir(dir);
}

static OS_REAL_PATH(MacOsRealPath)
{
	char   tempPath[MAX_PATH_LENGTH];
	String result = {0};

	if(prefix == OsPathPrefix_None || OsIsSafeRelativePath(path))
	{
		if(AssemblePath(prefix, path, tempPath, sizeof(tempPath)))
		{
			char* realPath = realpath(tempPath, NULL);

			if(realPath)
			{
				usize len = CStringLength(realPath);

				if(len <= buffer->size - buffer->used)
					result = StringBufferPush(buffer, StringFromCString(realPath));

				free(realPath);
			}
		}
	}

	return result;
}

static OS_OPEN_FILE(MacOsOpenFile)
{
	char         tempPath[MAX_PATH_LENGTH];
	OsFileHandle file = {0};

	if(AssemblePath(prefix, path, tempPath, ARRAY_COUNT(tempPath)))
	{
		int flags = mode == OsFile_Read ? O_RDONLY : (O_WRONLY | O_CREAT);

		if(mode == OsFile_WriteTruncate)
			flags |= O_TRUNC;

		const int fileHandle = open(tempPath, flags, S_IRWXU | S_IRWXG | S_IROTH | S_IXOTH);

		if(fileHandle >= 0)
		{
			file.osHandle = (void*)(iptr)fileHandle;
			file.isValid  = true;

			if(mode == OsFile_WriteAppend)
				lseek(fileHandle, 0, SEEK_END);
		}
	}

	return file;
}

static OS_CLOSE_FILE(MacOsCloseFile)
{
	if(file->isValid)
	{
		close((int)(iptr)file->osHandle);
		file->isValid = false;
	}
}

static OS_READ_FILE(MacOsReadFile)
{
	if(!file->isValid)
		return false;

	return read((int)(iptr)file->osHandle, buffer, size) == (ssize_t)size;
}

static OS_WRITE_FILE(MacOsWriteFile)
{
	if(!file->isValid)
		return false;

	return write((int)(iptr)file->osHandle, data, size) == (ssize_t)size;
}

static OS_FILE_POS(MacOsFilePos)
{
	if(!file->isValid)
		return false;

	return (u64)lseek((int)(iptr)file->osHandle, 0, SEEK_CUR);
}

static OS_SET_FILE_POS(MacOsSetFilePos)
{
	if(!file->isValid)
		return false;

	return lseek((int)(iptr)file->osHandle, (off_t)pos, SEEK_SET) >= 0;
}

static OS_COPY_FILE(MacOsCopyFile)
{
	char srcPathBuffer[MAX_PATH_LENGTH];
	char dstPathBuffer[MAX_PATH_LENGTH];

	if(!AssemblePath(srcPrefix, srcPath, srcPathBuffer, ARRAY_COUNT(srcPathBuffer)))
		return false;

	if(!AssemblePath(dstPrefix, dstPath, dstPathBuffer, ARRAY_COUNT(dstPathBuffer)))
		return false;

	return copyfile(srcPathBuffer, dstPathBuffer, NULL, COPYFILE_ALL) == 0;
}

static OS_DELETE_FILE(MacOsDeleteFile)
{
	char pathBuffer[MAX_PATH_LENGTH];

	if(!AssemblePath(prefix, path, pathBuffer, ARRAY_COUNT(pathBuffer)))
		return false;

	return remove(pathBuffer) == 0;
}

static OS_QUERY_INTERFACE(MacOsQueryInterface)
{
	UNUSED(id);
	return NULL;
}

// Windowing

static void MoveCursorToWindow(NSWindow* window)
{
	const NSRect  windowRect  = window.frame;
	const CGPoint screenPoint = CGPointMake(CGRectGetMidX(windowRect), window.screen.frame.size.height - CGRectGetMidY(windowRect));
	NSNumber*     displayId   = window.screen.deviceDescription[@"NSScreenNumber"];
	CGDisplayMoveCursorToPoint(displayId.unsignedIntValue, screenPoint);
}

static void CaptureCursor(b32 capture, b32 currentlyHidden)
{
	g_CapturingCursor = capture;

	if(capture)
	{
		CGAssociateMouseAndMouseCursorPosition(NO);
		[NSCursor hide];
	}
	else
	{
		CGAssociateMouseAndMouseCursorPosition(YES);

		if(!currentlyHidden)
			[NSCursor unhide];
	}
}

static void CaptureCursorInWindow(b32 capture, b32 currentlyHidden, NSWindow* window)
{
	if(capture)
	{
		[NSApp activateIgnoringOtherApps:YES];
		[window makeKeyAndOrderFront:nil];
		MoveCursorToWindow(window);
		g_CursorCaptureWindow = window;
	}
	else
	{
		g_CursorCaptureWindow = nil;
	}

	CaptureCursor(capture, currentlyHidden);
}

/*
 * Input processing
 */

static const KeyboardKey KeyCodeMap[] = { // Mapping between carbon key codes and KeyboardKey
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
	ApplicationInterface* App;
	RenderInterface*      Renderer;
	NSTrackingArea*       TrackingArea;
	b32                   CapturingCursor;
	ApplicationWindowState WindowState;
	InputState            Input;
	GCExtendedGamepad*    ConnectedGamepads[MAX_GAMEPADS];
}
@end

@implementation MacOsWindowContentView
- (instancetype)initWithApp:(ApplicationInterface*)app andRenderer:(RenderInterface*)renderer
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
	AppDisplayInfo display;

	display.width       = (u32)self.frame.size.width;
	display.height      = (u32)self.frame.size.height;
	display.scaleFactor = (f32)self.window.backingScaleFactor;

	const b32 skipRendering = (NSApp.occlusionState & NSApplicationOcclusionStateVisible) == 0 ||
	                          !Renderer->beginFrame(Renderer, display.width, display.height, display.scaleFactor);

	App->updateAndRender(App, &Input, &display, skipRendering ? NULL : Renderer);

	if(!skipRendering)
		Renderer->endFrame(Renderer);

	if(App->windowState != WindowState)
	{
		const b32 oldFullscreenState     = (self.window.styleMask & NSWindowStyleMaskFullScreen) != 0;
		const b32 desiredFullscreenState = (App->windowState == AppWindow_Fullscreen);

		if(oldFullscreenState != desiredFullscreenState)
		{
			DebugLog(OsDebugMessage_Info, STR("Toggling fullscreen"));
			[self.window toggleFullScreen:nil];

			const b32 newFullscreenState = (self.window.styleMask & NSWindowStyleMaskFullScreen) != 0;

			if(newFullscreenState)
				WindowState = AppWindow_Fullscreen;

			if(newFullscreenState != oldFullscreenState)
				DebugLogf(OsDebugMessage_Info, "Switched fullscreen state to %s", desiredFullscreenState ? "true" : "false");
			else
				DebugLogf(OsDebugMessage_Warning, "Failed to switch fullscreen state to %s", desiredFullscreenState ? "true" : "false");
		}

		if(App->windowState != AppWindow_Fullscreen)
		{
			if(App->windowState == AppWindow_Normal)
			{
				DebugLog(OsDebugMessage_Info, STR("Restoring window"));

				if(self.window.isZoomed)
					[self.window setIsZoomed:NO];
				else if(self.window.isMiniaturized)
					[self.window deminiaturize:nil];

				WindowState = AppWindow_Normal;
			}
			else if(App->windowState == AppWindow_Maximized)
			{
				if(!self.window.isZoomed)
				{
					DebugLog(OsDebugMessage_Info, STR("Maximizing window"));
					[self.window zoom:nil];
					WindowState = AppWindow_Maximized;
				}
			}
			else if(App->windowState == AppWindow_Minimized)
			{
				if(!self.window.isMiniaturized)
				{
					DebugLog(OsDebugMessage_Info, STR("Minimizing window"));
					[self.window miniaturize:nil];
					WindowState = AppWindow_Minimized;
				}
			}
		}

		App->windowState = WindowState;
	}

	if(CapturingCursor != App->captureCursor)
	{
		CaptureCursorInWindow(App->captureCursor, App->hideCursor, self.window);
		CapturingCursor = App->captureCursor;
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

	NSTrackingAreaOptions options = NSTrackingMouseEnteredAndExited |
	                                NSTrackingMouseMoved |
	                                /* NSTrackingActiveInKeyWindow | */
	                                NSTrackingActiveAlways |
	                                NSTrackingAssumeInside |
	                                NSTrackingInVisibleRect |
	                                NSTrackingEnabledDuringMouseDrag;
	TrackingArea = [[NSTrackingArea alloc] initWithRect:self.bounds options:options owner:self userInfo:nil];
	[self addTrackingArea:TrackingArea];
	[super updateTrackingAreas];
}

- (void)keyDown:(NSEvent*)event
{
	const unsigned short keyCode = event.keyCode;

	if(keyCode >= ARRAY_COUNT(KeyCodeMap))
		return;

	const char* chars = event.characters.UTF8String;

	while(*chars)
	{
		if(Input.keyboard.charCount >= MAX_INPUT_CHARS)
			break;

		u32 codepoint = Utf8ToCodepoint((u8*)chars);

		// HACK: Convert backspace and delete to make it consistent with windows
		if(codepoint == 0x7F)
			codepoint = 0x8;
		else if(codepoint == 0xF728)
			codepoint = 0x7F;

		if(codepoint < 0xF700 || codepoint > 0xF8FF){ // Ignore code points reserved for function keys
			u32 modifiers = 0;

			if(event.modifierFlags & NSEventModifierFlagShift)
				modifiers |= KeyModifier_Shift;

			if(event.modifierFlags & NSEventModifierFlagControl)
				modifiers |= KeyModifier_Control;

			if(event.modifierFlags & NSEventModifierFlagOption)
				modifiers |= KeyModifier_Alt;

			if(event.modifierFlags & NSEventModifierFlagCommand)
				modifiers |= KeyModifier_Command;

			Input.keyboard.chars[Input.keyboard.charCount].codepoint = codepoint;
			Input.keyboard.chars[Input.keyboard.charCount].modifiers  = modifiers;
			++Input.keyboard.charCount;
		}

		chars += Utf8CharSize((u8)*chars);
	}

	if(!Input.keyboard.keys[KeyCodeMap[keyCode]].isPressed){ // Ignore repeat
		Input.keyboard.keys[KeyCodeMap[keyCode]].isPressed = true;
		++Input.keyboard.keys[KeyCodeMap[keyCode]].transitionCount;
	}
}

- (void)keyUp:(NSEvent*)event
{
	const unsigned short keyCode = event.keyCode;

	if(keyCode >= ARRAY_COUNT(KeyCodeMap))
		return;

	if(Input.keyboard.keys[KeyCodeMap[keyCode]].isPressed)
	{
		Input.keyboard.keys[KeyCodeMap[keyCode]].isPressed = false;
		++Input.keyboard.keys[KeyCodeMap[keyCode]].transitionCount;
	}
}

- (void)flagsChanged:(NSEvent*)event
{
	const unsigned short   keyCode  = event.keyCode;

	if(keyCode >= ARRAY_COUNT(KeyCodeMap))
		return;

	const KeyboardKey          key      = KeyCodeMap[keyCode];
	const NSEventModifierFlags modFlags = event.modifierFlags;
	b8                         pressed  = false;

	// The flags used to check the left/right modifier key state can be found in IOKit/hidsystem/IOLLEvent.h
	switch(key)
	{
	case Key_LeftShift:
		pressed = (modFlags & NX_DEVICELSHIFTKEYMASK) != 0;
		break;
	case Key_RightShift:
		pressed = (modFlags & NX_DEVICERSHIFTKEYMASK) != 0;
		break;
	case Key_LeftControl:
		pressed = (modFlags & NX_DEVICELCTLKEYMASK) != 0;
		break;
	case Key_RightControl:
		pressed = (modFlags & NX_DEVICERCTLKEYMASK) != 0;
		break;
	case Key_LeftAlt:
		pressed = (modFlags & NX_DEVICELALTKEYMASK) != 0;
		break;
	case Key_RightAlt:
		pressed = (modFlags & NX_DEVICERALTKEYMASK) != 0;
		break;
	case Key_LeftCommand:
		pressed = (modFlags & NX_DEVICELCMDKEYMASK) != 0;
		break;
	case Key_RightCommand:
		pressed = (modFlags & NX_DEVICERCMDKEYMASK) != 0;
		break;
	case Key_CapsLock:
		// NOTE: CapsLock works like a toggle key here
		pressed = (modFlags & NX_ALPHASHIFTMASK) != 0;
		break;
	default:
		break;
	}

	Input.keyboard.keys[key].isPressed = pressed;
	++Input.keyboard.keys[key].transitionCount;
}

// Mouse input

- (void)updateMousePos:(NSEvent*)event
{
	const NSPoint locationInWindow = event.locationInWindow;
	Input.mouse.xPos = MAX((i32)locationInWindow.x, 0);
	Input.mouse.yPos = MAX((i32)(self.frame.size.height - locationInWindow.y), 0);
}

/*
 * HACK: This should be called for all mouse button events.
 *       It checks, whether the mouse is currently in the window and if the cursor should be captured again after the window was out of focus.
 */
- (void)checkCursorCapture:(NSEvent*)event
{
	ASSERT(event.window == self.window);

	if(!g_CapturingCursor && self.window == g_CursorCaptureWindow && NSPointInRect(event.locationInWindow, self.frame))
		CaptureCursorInWindow(true, App->hideCursor, event.window);
}

- (void)mouseDown:(NSEvent*)event
{
	switch(event.type)
	{
	case NSEventTypeLeftMouseDown:
		Input.mouse.buttons[MouseButton_Left].isPressed = true;
		++Input.mouse.buttons[MouseButton_Left].transitionCount;
		[self checkCursorCapture:event];
		break;
	case NSEventTypeRightMouseDown:
		Input.mouse.buttons[MouseButton_Right].isPressed = true;
		++Input.mouse.buttons[MouseButton_Right].transitionCount;
		[self checkCursorCapture:event];
		break;
	case NSEventTypeOtherMouseDown:
		switch(event.buttonNumber)
		{
		case 2:
			Input.mouse.buttons[MouseButton_Middle].isPressed = true;
			++Input.mouse.buttons[MouseButton_Middle].transitionCount;
			break;
		case 3:
			Input.mouse.buttons[MouseButton_Extra1].isPressed = true;
			++Input.mouse.buttons[MouseButton_Extra1].transitionCount;
			break;
		case 4:
			Input.mouse.buttons[MouseButton_Extra2].isPressed = true;
			++Input.mouse.buttons[MouseButton_Extra2].transitionCount;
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
		Input.mouse.buttons[MouseButton_Left].isPressed = false;
		++Input.mouse.buttons[MouseButton_Left].transitionCount;
		break;
	case NSEventTypeRightMouseUp:
		Input.mouse.buttons[MouseButton_Right].isPressed = false;
		++Input.mouse.buttons[MouseButton_Right].transitionCount;
		break;
	case NSEventTypeOtherMouseUp:
		switch(event.buttonNumber)
		{
		case 2:
			Input.mouse.buttons[MouseButton_Middle].isPressed = false;
			++Input.mouse.buttons[MouseButton_Middle].transitionCount;
			break;
		case 3:
			Input.mouse.buttons[MouseButton_Extra1].isPressed = false;
			++Input.mouse.buttons[MouseButton_Extra1].transitionCount;
			break;
		case 4:
			Input.mouse.buttons[MouseButton_Extra2].isPressed = false;
			++Input.mouse.buttons[MouseButton_Extra2].transitionCount;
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
		Input.mouse.horizontalScroll += (f32)event.scrollingDeltaX * 0.1f;
		Input.mouse.verticalScroll   += (f32)event.scrollingDeltaY * 0.1f;
	}
	else
	{
		Input.mouse.horizontalScroll += (f32)event.scrollingDeltaX;
		Input.mouse.verticalScroll   += (f32)event.scrollingDeltaY;
	}

	[self updateMousePos:event];
}

- (void)magnifyWithEvent:(NSEvent*)event
{
	Input.mouse.magnification += (f32)event.magnification;
	[self updateMousePos:event];
}

- (void)mouseMoved:(NSEvent*)event
{
	Input.mouse.isInside = true;
	Input.mouse.relXPos += (f32)event.deltaX;
	Input.mouse.relYPos += (f32)event.deltaY;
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
	Input.mouse.isInside = true;

	if(App->hideCursor || App->captureCursor)
		[NSCursor hide];
}

- (void)mouseExited:(NSEvent *)event
{
	Input.mouse.isInside = false;
	[NSCursor unhide];
}

// Controller input

- (void)controllerDidConnect:(NSNotification*)notification
{
	GCController* controller = notification.object;
	DebugLogf(OsDebugMessage_Info, "Controller connected: %s", controller.vendorName.UTF8String);
	GCExtendedGamepad* gamepad = controller.extendedGamepad;
	controller.playerIndex     = GCControllerPlayerIndex1;

	if(gamepad)
	{
		u32 gamepadIndex = MAX_GAMEPADS;

		for(u32 i = 0; i < MAX_GAMEPADS; ++i)
		{
			if(!ConnectedGamepads[i])
			{
				ConnectedGamepads[i] = gamepad;
				gamepadIndex = i;
				break;
			}
		}

		if(gamepadIndex >= MAX_GAMEPADS)
		{
			DebugLogf(OsDebugMessage_Warning, "Cannot use newly connected gamepad because the maximum number (%i) is already connected", MAX_GAMEPADS);
			return;
		}

		Input.gamepads[gamepadIndex].isActive = true;

		gamepad.valueChangedHandler = ^(GCExtendedGamepad* gp, GCControllerElement* element)
		{
			GamepadButton button;
			b8            pressed;

			if(element == gp.buttonA)
			{
				button  = GamepadButton_A;
				pressed = !!gp.buttonA.isPressed;
			}
			else if(element == gp.buttonB)
			{
				button  = GamepadButton_B;
				pressed = !!gp.buttonB.isPressed;
			}
			else if(element == gp.buttonX)
			{
				button  = GamepadButton_X;
				pressed = !!gp.buttonX.isPressed;
			}
			else if(element == gp.buttonY)
			{
				button  = GamepadButton_Y;
				pressed = !!gp.buttonY.isPressed;
			}
			else if(element == gp.dpad)
			{
				const b8 upPressed    = !!gp.dpad.up.isPressed;
				const b8 downPressed  = !!gp.dpad.down.isPressed;
				const b8 leftPressed  = !!gp.dpad.left.isPressed;
				const b8 rightPressed = !!gp.dpad.right.isPressed;
				b8 directionChange = true;

				if(upPressed != Input.gamepads[gamepadIndex].buttons[GamepadButton_DpadUp].isPressed)
				{
					button  = GamepadButton_DpadUp;
					pressed = upPressed;
				}
				else if(downPressed != Input.gamepads[gamepadIndex].buttons[GamepadButton_DpadDown].isPressed)
				{
					button  = GamepadButton_DpadDown;
					pressed = downPressed;
				}
				else if(leftPressed != Input.gamepads[gamepadIndex].buttons[GamepadButton_DpadLeft].isPressed)
				{
					button  = GamepadButton_DpadLeft;
					pressed = leftPressed;
				}
				else if(rightPressed != Input.gamepads[gamepadIndex].buttons[GamepadButton_DpadRight].isPressed)
				{
					button  = GamepadButton_DpadRight;
					pressed = rightPressed;
				}
				else
				{
					directionChange = false;
				}

				Input.gamepads[gamepadIndex].dPadXAxis = gp.dpad.xAxis.value;
				Input.gamepads[gamepadIndex].dPadYAxis = gp.dpad.yAxis.value;

				if(!directionChange)
					return;
			}
			else if(element == gp.leftShoulder)
			{
				button  = GamepadButton_LeftShoulder;
				pressed = !!gp.leftShoulder.isPressed;
			}
			else if(element == gp.rightShoulder)
			{
				button  = GamepadButton_RightShoulder;
				pressed = !!gp.rightShoulder.isPressed;
			}
			else if(element == gp.leftTrigger)
			{
				Input.gamepads[gamepadIndex].leftTrigger = gp.leftTrigger.value;
				pressed = !!gp.leftTrigger.isPressed;

				if(pressed == Input.gamepads[gamepadIndex].buttons[GamepadButton_LeftTrigger].isPressed)
					return;

				button = GamepadButton_LeftTrigger;
			}
			else if(element == gp.rightTrigger)
			{
				Input.gamepads[gamepadIndex].rightTrigger = gp.rightTrigger.value;
				pressed = !!gp.rightTrigger.isPressed;

				if(pressed == Input.gamepads[gamepadIndex].buttons[GamepadButton_RightTrigger].isPressed)
					return;

				button = GamepadButton_RightTrigger;
			}
			else if(element == gp.leftThumbstick)
			{
				const b8 upPressed    = !!gp.leftThumbstick.up.isPressed;
				const b8 downPressed  = !!gp.leftThumbstick.down.isPressed;
				const b8 leftPressed  = !!gp.leftThumbstick.left.isPressed;
				const b8 rightPressed = !!gp.leftThumbstick.right.isPressed;
				b8 directionChange = true;

				if(upPressed != Input.gamepads[gamepadIndex].buttons[GamepadButton_LeftStickUp].isPressed)
				{
					button  = GamepadButton_LeftStickUp;
					pressed = upPressed;
				}
				else if(downPressed != Input.gamepads[gamepadIndex].buttons[GamepadButton_LeftStickDown].isPressed)
				{
					button  = GamepadButton_LeftStickDown;
					pressed = downPressed;
				}
				else if(leftPressed != Input.gamepads[gamepadIndex].buttons[GamepadButton_LeftStickLeft].isPressed)
				{
					button  = GamepadButton_LeftStickLeft;
					pressed = leftPressed;
				}
				else if(rightPressed != Input.gamepads[gamepadIndex].buttons[GamepadButton_LeftStickRight].isPressed)
				{
					button  = GamepadButton_LeftStickRight;
					pressed = rightPressed;
				}
				else
				{
					directionChange = false;
				}

				Input.gamepads[gamepadIndex].leftStickXAxis = gp.leftThumbstick.xAxis.value;
				Input.gamepads[gamepadIndex].leftStickYAxis = gp.leftThumbstick.yAxis.value;

				if(!directionChange)
					return;
			}
			else if(element == gp.leftThumbstickButton)
			{
				button  = GamepadButton_LeftStick;
				pressed = !!gp.leftThumbstickButton.isPressed;
			}
			else if(element == gp.rightThumbstick)
			{
				const b8 upPressed    = !!gp.rightThumbstick.up.isPressed;
				const b8 downPressed  = !!gp.rightThumbstick.down.isPressed;
				const b8 leftPressed  = !!gp.rightThumbstick.left.isPressed;
				const b8 rightPressed = !!gp.rightThumbstick.right.isPressed;
				b8 directionChange = true;

				if(upPressed != Input.gamepads[gamepadIndex].buttons[GamepadButton_RightStickUp].isPressed)
				{
					button  = GamepadButton_RightStickUp;
					pressed = upPressed;
				}
				else if(downPressed != Input.gamepads[gamepadIndex].buttons[GamepadButton_RightStickDown].isPressed)
				{
					button  = GamepadButton_RightStickDown;
					pressed = downPressed;
				}
				else if(leftPressed != Input.gamepads[gamepadIndex].buttons[GamepadButton_RightStickLeft].isPressed)
				{
					button  = GamepadButton_RightStickLeft;
					pressed = leftPressed;
				}
				else if(rightPressed != Input.gamepads[gamepadIndex].buttons[GamepadButton_RightStickRight].isPressed)
				{
					button  = GamepadButton_RightStickRight;
					pressed = rightPressed;
				}
				else
				{
					directionChange = false;
				}

				Input.gamepads[gamepadIndex].rightStickXAxis = gp.rightThumbstick.xAxis.value;
				Input.gamepads[gamepadIndex].rightStickYAxis = gp.rightThumbstick.yAxis.value;

				if(!directionChange)
					return;
			}
			else if(element == gp.rightThumbstickButton)
			{
				button  = GamepadButton_RightStick;
				pressed = !!gp.rightThumbstickButton.isPressed;
			}
			else if(element == gp.buttonOptions)
			{
				button  = GamepadButton_Options;
				pressed = !!gp.buttonOptions.isPressed;
			}
			else if(element == gp.buttonMenu)
			{
				button  = GamepadButton_Menu;
				pressed = !!gp.buttonMenu.isPressed;
			}
			else if(element == gp.buttonHome)
			{
				button  = GamepadButton_Home;
				pressed = !!gp.buttonHome.isPressed;
			}
			else
			{
				DebugLog(OsDebugMessage_Warning, STR("Unknown gamepad input"));
				return;
			}

			Input.gamepads[gamepadIndex].buttons[button].isPressed = pressed;
			++Input.gamepads[gamepadIndex].buttons[button].transitionCount;
		};
	}
}

- (void)controllerDidDisconnect:(NSNotification*)notification
{
	GCController* controller = notification.object;

	for(u32 i = 0; i < MAX_GAMEPADS; ++i)
	{
		if(ConnectedGamepads[i] == controller.extendedGamepad)
		{
			MemoryZero(&Input.gamepads[i], sizeof(GamepadState));
			ConnectedGamepads[i] = nil;
			break;
		}
	}

	DebugLogf(OsDebugMessage_Info, "Controller disconnected %s", controller.vendorName.UTF8String);
}

// Window delegate

- (BOOL)windowShouldClose:(NSWindow*)sender
{
	UNUSED(sender);
	DebugLog(OsDebugMessage_Info, STR("Exit requested by attempting to close window"));
	App->state = AppState_ExitRequested;
	return false;
}

- (void)windowDidBecomeKey:(NSNotification*)notification
{
	UNUSED(notification);

	if(g_CursorCaptureWindow == self.window)
	{
		const NSPoint windowLocation = [self.window convertPointFromScreen:NSEvent.mouseLocation];
		const NSPoint viewLocation   = [self convertPoint:windowLocation fromView:nil];
		const BOOL    inWindow       = NSPointInRect(NSEvent.mouseLocation, self.frame);
		const BOOL    inContentView  = NSPointInRect(viewLocation, self.bounds);

		if(!inWindow || inContentView)
			CaptureCursorInWindow(true, App->hideCursor, self.window); // Only capture the cursor again if the mouse is either in the content view or outside of the window but not in the title bar
	}

	App->onEvent(App, AppEvent_GainedFocus);
}

- (void)windowDidResignKey:(NSNotification*)notification
{
	UNUSED(notification);
	App->onEvent(App, AppEvent_LostFocus);

	if(g_CursorCaptureWindow == self.window)
		CaptureCursor(false, App->hideCursor);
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
		if(Input.keyboard.keys[i].isPressed)
		{
			Input.keyboard.keys[i].isPressed = false;
			++Input.keyboard.keys[i].transitionCount;
		}
	}

	for(u32 i = 0; i < MouseButton_MAX; ++i)
	{
		if(Input.mouse.buttons[i].isPressed)
		{
			Input.mouse.buttons[i].isPressed = false;
			++Input.mouse.buttons[i].transitionCount;
		}
	}
}

- (void)windowDidEnterFullScreen:(NSNotification*)notification
{
	UNUSED(notification);
	App->windowState = AppWindow_Fullscreen;
	WindowState = AppWindow_Fullscreen;
	[self releaseKeysAndButtons];
}

- (void)windowDidExitFullScreen:(NSNotification*)notification
{
	UNUSED(notification);
	App->windowState = AppWindow_Normal;
	WindowState = AppWindow_Normal;
	[self releaseKeysAndButtons];
}

- (void)windowDidMiniaturize:(NSNotification*)notification
{
	UNUSED(notification);
	App->windowState = AppWindow_Minimized;
	WindowState = AppWindow_Minimized;
	[self releaseKeysAndButtons];
}

- (void)windowDidDeminiaturize:(NSNotification *)notification
{
	UNUSED(notification);
	App->windowState = AppWindow_Normal;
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
	ApplicationInterface* App;
}
@end

@implementation MacOsWindow : NSWindow

- (id)initWithApp:(ApplicationInterface*)app renderer:(RenderInterface*)renderer width:(u32)width height:(u32)height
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
		MacOsWindowContentView* contentView = [[MacOsWindowContentView alloc] initWithApp:app andRenderer:renderer];
		self.delegate = contentView;
		self.collectionBehavior = NSWindowCollectionBehaviorFullScreenPrimary;
		self.contentView = contentView;
		[self makeFirstResponder:self.contentView];
	}

	return self;
}

- (void)handleQuitEvent:(NSAppleEventDescriptor*)event withReplyEvent:(NSAppleEventDescriptor*)replyEvent
{
	UNUSED(event);
	UNUSED(replyEvent);
	DebugLog(OsDebugMessage_Info, STR("Exit requested via quit event"));
	App->state = AppState_ExitRequested;
}

// It is necessary to implement this function to avoid getting a system sound when a key is pressed
- (void)keyDown:(NSEvent*)event
{
	UNUSED(event);
}
@end

static NSWindow* MacOsCreateMainWindow(String title, u32 width, u32 height, b32 alwaysOnTop, ApplicationInterface* app, RenderInterface* renderer)
{
	@autoreleasepool
	{
		DebugLogf(OsDebugMessage_Info, "Creating main window - Title: '%.*s', Dimensions: %ix%i", EXPAND_STRING(title), width, height);

		NSWindow* window = [[MacOsWindow alloc] initWithApp:app renderer:renderer width:width height:height];

		if(!window)
			MacOsUserMessage(OsMessage_FatalError, STR("Failed to create window"));

		[window cascadeTopLeftFromPoint:NSMakePoint(20, 20)];
		window.minSize = NSMakeSize(64, 64);
		window.title = [[NSString alloc] initWithBytes:title.data length:title.len encoding:NSUTF8StringEncoding];
		window.backgroundColor = NSColor.darkGrayColor;
		[window makeKeyAndOrderFront:nil];
		[window makeMainWindow];

		if(alwaysOnTop)
			[window setLevel:NSFloatingWindowLevel];

		// Catching case when user quits app by right-clicking the dock icon
		[NSAppleEventManager.sharedAppleEventManager setEventHandler:window
		                                             andSelector:@selector(handleQuitEvent:withReplyEvent:)
		                                             forEventClass:kCoreEventClass
		                                             andEventID:kAEQuitApplication];

		return window;
	}
}

/*
 * Initialization
 */

static b32 SetupAppSpecificPaths(String appName)
{
	@autoreleasepool
	{
		if(appName.len == 0)
			appName = STR("DefaultApp");

		NSString*    applicationSupportNSString = NSSearchPathForDirectoriesInDomains(NSApplicationSupportDirectory, NSUserDomainMask, YES).lastObject;
		const String applicationSupportDir      = StringFromCString(applicationSupportNSString.UTF8String);

		if(applicationSupportDir.len >= ARRAY_COUNT(g_UserPathBuffer) - 2)
		{
			DebugLogf(OsDebugMessage_Error, "Application Support directory path is too long: %s", applicationSupportNSString.UTF8String);
			return false;
		}

		// User path

		{
			MemoryCopy(g_UserPathBuffer, applicationSupportDir.data, applicationSupportDir.len);
			g_UserPathBuffer[applicationSupportDir.len] = '\0';
			g_UserPath = StringFromCString(g_UserPathBuffer);

			if(g_UserPath.data[g_UserPath.len - 1] != '/')
				g_UserPathBuffer[g_UserPath.len++] = '/';

			if(g_UserPath.len + appName.len + 2 >= ARRAY_COUNT(g_UserPathBuffer))
			{
				DebugLogf(OsDebugMessage_Error, "User path is too long: %.*s%.*s", EXPAND_STRING(g_UserPath), EXPAND_STRING(appName));
				return false;
			}

			StringBuffer tempBuffer = MakeStringBuffer(g_UserPathBuffer, sizeof(g_UserPathBuffer));
			tempBuffer.used = g_UserPath.len;
			g_UserPath.len += OsMakeValidDirectoryOrFileName(appName, true, &tempBuffer).len;
			g_UserPath.len += StringBufferPush(&tempBuffer, STR("/")).len;
		}

		// Save path

		{
			MemoryCopy(g_SavePathBuffer, g_UserPathBuffer, ARRAY_COUNT(g_UserPathBuffer));
			g_SavePath = MakeString((const u8*)g_SavePathBuffer, g_UserPath.len);

			const String saveDir = STR("Saves/");

			if(g_SavePath.len + saveDir.len + 2 >= ARRAY_COUNT(g_UserPathBuffer))
			{
				DebugLogf(OsDebugMessage_Error, "Save path is too long: %.*s%.*s%.*s", EXPAND_STRING(g_UserPath), EXPAND_STRING(appName), EXPAND_STRING(saveDir));
				return false;
			}

			StringBuffer tempBuffer = MakeStringBuffer(g_SavePathBuffer, sizeof(g_SavePathBuffer));
			tempBuffer.used = g_SavePath.len;
			g_SavePath.len += StringBufferPush(&tempBuffer, saveDir).len;
		}

		// Temp path

		{
			NSString*    tempDirNSString = NSTemporaryDirectory();
			const String tempDir         = StringFromCString(tempDirNSString.UTF8String);

			if(tempDir.len + appName.len + 2 >= ARRAY_COUNT(g_UserPathBuffer))
			{
				DebugLogf(OsDebugMessage_Error, "Temp path is too long: %.*s%.*s", EXPAND_STRING(g_TempPath), EXPAND_STRING(appName));
				return false;
			}

			MemoryCopy(g_TempPathBuffer, tempDir.data, tempDir.len);
			g_TempPathBuffer[tempDir.len] = '\0';
			g_TempPath = StringFromCString(g_TempPathBuffer);

			if(g_TempPath.data[g_TempPath.len - 1] != '/')
				g_TempPathBuffer[g_TempPath.len++] = '/';

			StringBuffer tempBuffer = MakeStringBuffer(g_TempPathBuffer, sizeof(g_TempPathBuffer));
			tempBuffer.used = g_TempPath.len;
			g_TempPath.len += OsMakeValidDirectoryOrFileName(appName, false, &tempBuffer).len;
			g_TempPath.len += StringBufferPush(&tempBuffer, STR("/")).len;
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
			char buffer[MAX_PATH_LENGTH];
			if(getcwd(buffer, ARRAY_COUNT(buffer)) && strcmp(buffer, "/") == 0)
			{
				uint32_t bufferSize = ARRAY_COUNT(buffer);
				if(_NSGetExecutablePath(buffer, &bufferSize) >= 0)
				{
					buffer[PathWithoutFileName(StringFromCString(buffer)).len] = '\0';
					chdir(buffer);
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

		g_MacOs.processorCount    = (u32)processInfo.activeProcessorCount;
		g_MacOs.physicalMemory    = processInfo.physicalMemory;
		g_MacOs.pageSize          = (usize)getpagesize();
		g_MacOs.commitMemory      = MacOsCommitMemory;
		g_MacOs.decommitMemory    = MacOsDecommitMemory;
		g_MacOs.nanoseconds       = MacOsNanoseconds;
		g_MacOs.localTime         = MacOsLocalTime;
		g_MacOs.sleep             = MacOsSleep;
		g_MacOs.consoleMessage    = MacOsConsoleMessage;
		g_MacOs.userMessage       = MacOsUserMessage;
		g_MacOs.debugMessage      = MacOsDebugMessage;
		g_MacOs.makeDirectory     = MacOsMakeDirectory;
		g_MacOs.findFile          = MacOsFindFile;
		g_MacOs.findMatchingFiles = MacOsFindMatchingFiles;
		g_MacOs.realPath          = MacOsRealPath;
		g_MacOs.openFile          = MacOsOpenFile;
		g_MacOs.closeFile         = MacOsCloseFile;
		g_MacOs.readFile          = MacOsReadFile;
		g_MacOs.writeFile         = MacOsWriteFile;
		g_MacOs.filePos           = MacOsFilePos;
		g_MacOs.setFilePos        = MacOsSetFilePos;
		g_MacOs.copyFile          = MacOsCopyFile;
		g_MacOs.deleteFile        = MacOsDeleteFile;
		g_MacOs.queryInterface    = MacOsQueryInterface;

		// Initialize base and current working directory

		NSBundle* bundle = [NSBundle mainBundle];

		if(bundle && bundle.bundleIdentifier)
		{
			const String resourcesDir = StringFromCString(bundle.resourcePath.UTF8String);

			if(resourcesDir.len >= ARRAY_COUNT(g_BasePathBuffer) - 2)
			{
				DebugLogf(OsDebugMessage_Error, "Resource directory path is too long: %.*s", EXPAND_STRING(resourcesDir));
				return false;
			}

			MemoryCopy(g_BasePathBuffer, resourcesDir.data, resourcesDir.len);
			g_BasePathBuffer[resourcesDir.len] = '\0';
		}
		else
		{
			uint32_t bufferSize = sizeof(g_BasePathBuffer);

			if(_NSGetExecutablePath(g_BasePathBuffer, &bufferSize) < 0)
			{
				DebugLog(OsDebugMessage_Error, STR("Path to executable is too long"));
				return false;
			}

			char* realPath = realpath(g_BasePathBuffer, NULL);

			if(realPath)
			{
				const usize len = CStringLength(realPath);

				if(len >= sizeof(g_BasePathBuffer) + 2)
				{
					DebugLogf(OsDebugMessage_Error, "Path to executable is too long: %s", realPath);
					free(realPath);
					return false;
				}

				const String executableDir = PathWithoutFileName(StringFromCString(realPath));
				MemoryCopy(g_BasePathBuffer, executableDir.data, executableDir.len);
				g_BasePathBuffer[executableDir.len] = '\0';
				free(realPath);
			}
		}

		g_BasePath = StringFromCString(g_BasePathBuffer);

		if(g_BasePath.data[g_BasePath.len - 1] != '/')
			g_BasePathBuffer[g_BasePath.len++] = '/';

		if(!getcwd(g_CurrPathBuffer, ARRAY_COUNT(g_CurrPathBuffer) - 2))
		{
			DebugLog(OsDebugMessage_Error, STR("Current working directory path is too long"));
			return false;
		}

		g_CurrPath = StringFromCString(g_CurrPathBuffer);

		if(g_CurrPath.data[g_CurrPath.len - 1] != '/')
			g_CurrPathBuffer[g_CurrPath.len++] = '/';

		if(!SetupAppSpecificPaths(STR("DefaultApp")))
			return false;
	}

	return true;
}

typedef struct ModuleInfo{
	String name;
	u64    lastModified;
	void*  handle;
} ModuleInfo;

#ifndef STATIC_BUILD
static b32 ReloadModule(ModuleInfo* module, String moduleNamePrefix)
{
	@autoreleasepool
	{
		u8           modulePathBufferData[MAX_PATH_LENGTH * 2];
		StringBuffer modulePathBuffer = STR_BUFFER(modulePathBufferData);
		NSBundle*    bundle           = NSBundle.mainBundle;
		String       modulePath;

		if(bundle && bundle.bundleIdentifier)
		{
			modulePath = StringFromCString(bundle.builtInPlugInsPath.UTF8String);
		}
		else
		{
			modulePath = g_BasePath;
			modulePath = PathConcat(modulePath, STR("Modules"), &modulePathBuffer);
		}

		if(moduleNamePrefix.len > 0 && !StringStartsWithCaseInsensitive(module->name, moduleNamePrefix))
		{
			modulePath = PathConcat(modulePath, moduleNamePrefix, &modulePathBuffer);
			modulePath = StringConcat(modulePath, module->name, &modulePathBuffer);
		}
		else
		{
			modulePath = PathConcat(modulePath, module->name, &modulePathBuffer);
		}

		const String moduleExt = STR(".dylib");

		if(!StringEndsWithCaseInsensitive(modulePath, moduleExt))
			modulePath = StringConcat(modulePath, moduleExt, &modulePathBuffer);

		// Add zero terminator so modulePath.data can be used directly instead of having to copy to a separate temporary buffer
		ASSERT(modulePathBuffer.used < modulePathBuffer.size);
		modulePathBuffer.data[modulePathBuffer.used] = '\0';

		struct stat sb;

		if(stat((const char*)modulePath.data, &sb) == 0)
		{
			if(module->lastModified != (u64)sb.st_mtime || !module->handle)
			{
				module->lastModified = (u64)sb.st_mtime;

				if(module->handle)
				{
					DebugLogf(OsDebugMessage_Info, "dlclose %.*s (%p)", EXPAND_STRING(modulePath), module->handle);
					dlclose(module->handle);
				}

				module->handle = dlopen((const char*)modulePath.data, RTLD_LAZY);
				DebugLogf(module->handle ? OsDebugMessage_Info : OsDebugMessage_Error, "dlopen %.*s (%p) - error: %s", EXPAND_STRING(modulePath), module->handle, dlerror());

				return module->handle != NULL;
			}
		}
		else
		{
			DebugLogf(OsDebugMessage_Error, "Unable to find module '%.*s' at %.*s", EXPAND_STRING(module->name), EXPAND_STRING(modulePath));
		}
	}

	return false;
}
#endif

#ifdef STATIC_BUILD
void InitializeApplicationInterface(ApplicationInterface* interface);
#endif

static b32 ReloadAppModule(ModuleInfo* module, ApplicationInterface* interface)
{
#ifndef STATIC_BUILD
	if(ReloadModule(module, STR("app_")))
	{
		InitializeApplicationInterfaceFn* initInterface = (InitializeApplicationInterfaceFn*)dlsym(module->handle, "InitializeApplicationInterface");

		if(!initInterface)
			MacOsUserMessage(OsMessage_FatalError, STR("InitializeApplicationInterface not found in app module"));

		initInterface(interface);

		return true;
	}

	return false;
#else
	UNUSED(module);
	InitializeApplicationInterface(interface);
	return true;
#endif
}

#ifdef STATIC_BUILD
void InitializeRenderInterface(RenderInterface* renderer);
#endif

static b32 ReloadRenderModule(ModuleInfo* module, RenderInterface* renderer)
{
#ifndef STATIC_BUILD
	if(ReloadModule(module, STR("render_")))
	{
		InitializeRenderInterfaceFn* initInterface = (InitializeRenderInterfaceFn*)dlsym(module->handle, "InitializeRenderInterface");

		if(!initInterface)
			MacOsUserMessage(OsMessage_FatalError, STR("InitializeRenderInterface not found in app module"));

		initInterface(renderer);

		return true;
	}

	return false;
#else
	UNUSED(module);
	InitializeRenderInterface(renderer);
	return true;
#endif
}

// Entry point

static void SignalHandler(int signal)
{
	UNUSED(signal);
	g_Interrupted = true;
}

static void InitGuiApp(String appName)
{
	[NSApplication sharedApplication];
	[NSApp setActivationPolicy:NSApplicationActivationPolicyRegular];

	// Initialize main menu bar

	NSMenu*     mainMenu = [NSMenu new];
	NSMenuItem* item     = [NSMenuItem new];
	NSString*   quitText = [[NSString alloc] initWithFormat:@"Quit %.*s", EXPAND_STRING(appName)];

	item.submenu           = [NSMenu new];
	item.submenu.itemArray = @[[[NSMenuItem alloc] initWithTitle:quitText action:@selector(handleQuitEvent:withReplyEvent:) keyEquivalent:@"q"]];
	mainMenu.itemArray     = @[item];
	NSApp.mainMenu         = mainMenu;

	g_ErrorMessageBox = true;
}

int main(int argc, char** argv)
{
	if(!InitializeMacOsLayer())
	{
		MacOsUserMessage(OsMessage_FatalError, STR("Failed to initialize platform"));
		return 1;
	}

	OsFileInfo initCfgFile = {0};
	initCfgFile.prefix = OsPathPrefix_Base;
	initCfgFile.path   = STR("init.cfg");
	OsReadInitConfig(&g_MacOs, &argc, &argv, &initCfgFile, &g_Config);

	ApplicationInterface app       = {0};
	ModuleInfo           appModule = {.name = g_Config.app};

	if(!ReloadAppModule(&appModule, &app))
	{
		MacOsUserMessage(OsMessage_FatalError, STR("Failed to load app"));
		return 1;
	}

	if(!SetupAppSpecificPaths(app.appName))
	{
		MacOsUserMessage(OsMessage_FatalError, STR("Failed to set up the application specific paths"));
		return 1;
	}

	// Read config again from the user directory now that the path is initialized
	initCfgFile.prefix = OsPathPrefix_User;
	OsReadInitConfig(&g_MacOs, NULL, NULL, &initCfgFile, &g_Config);

	// Reload app module if the config overrides the name
	if(g_Config.app.len > 0 && !StringEqualCaseInsensitive(appModule.name, g_Config.app))
	{
		appModule.name = g_Config.app;

		if(!ReloadAppModule(&appModule, &app))
		{
			MacOsUserMessage(OsMessage_FatalError, STR("Failed to load app"));
			return 1;
		}

		SetupAppSpecificPaths(app.appName);
	}

	DebugLogf(OsDebugMessage_Info, "Base path: %.*s", EXPAND_STRING(g_BasePath));
	DebugLogf(OsDebugMessage_Info, "User path: %.*s", EXPAND_STRING(g_UserPath));
	DebugLogf(OsDebugMessage_Info, "Save path: %.*s", EXPAND_STRING(g_SavePath));
	DebugLogf(OsDebugMessage_Info, "Temp path: %.*s", EXPAND_STRING(g_TempPath));
	DebugLogf(OsDebugMessage_Info, "Curr path: %.*s", EXPAND_STRING(g_CurrPath));

	// Allocate application memory

	ASSERT(g_MacOs.physicalMemory > 0);
	const usize memorySize = g_Config.memory > 0 ? g_Config.memory : g_MacOs.physicalMemory;
	void*       memory     = mmap(NULL, memorySize, PROT_NONE, MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);

	if(!memory || memory == MAP_FAILED)
	{
		MacOsUserMessage(OsMessage_FatalError, STR("Failed to reserve memory"));
		return 1;
	}

	DebugLogf(OsDebugMessage_Info, "Total reserved memory: %.2f mb", (f32)memorySize / MEGABYTES(1));

	// Initialize application

	String       startupError   = {0};
	AppStartupInfo startupInfo    = {.windowWidth = 800, .windowHeight = 600};
	AppOsInfo    osInfo         = {&g_MacOs, argv, (u32)argc, memory, memorySize};
	b32          appInitialized = app.startup(&app, &osInfo, &startupInfo, &startupError);

	if(startupInfo.appType == App_GUI)
		InitGuiApp(app.appName); // Initialize gui even if app failed to initialize so a message box can be shown

	if(!appInitialized)
	{
		MacOsUserMessage(OsMessage_FatalError, startupError.len > 0 ? startupError : STR("Failed to initialize app"));
		return 1;
	}

	const usize appMemorySize = ALIGN_UP(startupInfo.memoryBudget, g_MacOs.pageSize);

	if(appMemorySize > memorySize)
	{
		MacOsUserMessage(OsMessage_FatalError, STR("Application requested more than the available memory"));
		return 1;
	}

	DebugLogf(OsDebugMessage_Info, "Memory reserved for app: %.2f mb", (f32)appMemorySize / MEGABYTES(1));

	// Run main loop with message pump for GUI apps

	if(startupInfo.appType == App_GUI)
	{
		signal(SIGINT, SignalHandler);
		signal(SIGTERM, SignalHandler);

		RenderInterface renderer    = {0};
		ModuleInfo      renderModule = {.name = g_Config.renderer};

		if(!ReloadRenderModule(&renderModule, &renderer))
		{
			MacOsUserMessage(OsMessage_FatalError, STR("Failed to load renderer"));
			return 1;
		}

		NSWindow* mainWindow = MacOsCreateMainWindow(
			startupInfo.windowTitle.len > 0 ? startupInfo.windowTitle : app.appName,
			startupInfo.windowWidth,
			startupInfo.windowHeight,
			DEBUG,
			&app,
			&renderer);

		const usize rendererMemorySize = memorySize - appMemorySize;
		void*       memoryRenderer     = (u8*)memory + appMemorySize;

		DebugLogf(OsDebugMessage_Info, "Memory available to renderer: %.2f mb", (f32)rendererMemorySize / MEGABYTES(1));

		startupError = (String){0};

		if(!renderer.initialize(&renderer, (__bridge void*)mainWindow, memoryRenderer, rendererMemorySize, &g_MacOs, &startupError))
		{
			MacOsUserMessage(OsMessage_FatalError, startupError.len > 0 ? startupError : STR("Failed to initialize renderer"));
			return 1;
		}

		[NSApp finishLaunching];
		[NSApp activateIgnoringOtherApps:YES];

		DebugLog(OsDebugMessage_Info, STR("Entering main loop"));

		while(app.state == AppState_Running)
		{
#if !defined(STATIC_BUILD) && !defined(SHIPPING_BUILD)
			app.wasReloaded      = ReloadAppModule(&appModule, &app);
			renderer.wasReloaded = ReloadRenderModule(&renderModule, &renderer);
#endif

			@autoreleasepool
			{
				NSEvent* event;
				NSDate*  untilDate = app.waitEvents ? NSDate.distantFuture : nil;

				while((event = [NSApp nextEventMatchingMask:NSEventMaskAny untilDate:untilDate inMode:NSDefaultRunLoopMode dequeue:YES]))
				{
					[NSApp sendEvent:event];
					untilDate = nil;
				}
			}

			if(g_Interrupted)
			{
				DebugLog(OsDebugMessage_Info, STR("Interrupted"));
				app.state     = AppState_ExitRequested;
				g_Interrupted = false;
			}

			// The app is updated and rendered in the drawRect function of the window's content view which is triggered here
			mainWindow.contentView.needsDisplay = YES;
		}

		DebugLog(OsDebugMessage_Info, STR("Exiting main loop"));
		renderer.shutdown(&renderer);
		mainWindow = nil;
	}

	DebugLog(OsDebugMessage_Info, STR("Shutting down"));
	app.shutdown(&app);

	return app.exitCode;
}
