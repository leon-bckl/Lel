#import "lel/input.h"
#import "lel/mem.h"
#import "lel/gfx.h"
#import "lel/str.h"
#import "lel/os.h"
#import "lel/app.h"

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

static OsInterface   g_macOs;
static OsCfg         g_config;

static char          g_basePathBuf[MAX_PATH_LENGTH];
static Str           g_basePath;
static char          g_userPathBuf[MAX_PATH_LENGTH];
static Str           g_userPath;
static char          g_savePathBuf[MAX_PATH_LENGTH];
static Str           g_savePath;
static char          g_tempPathBuf[MAX_PATH_LENGTH];
static Str           g_tempPath;
static char          g_currPathBuf[MAX_PATH_LENGTH];
static Str           g_currPath;

static volatile sig_atomic_t g_interrupted     = false;
static b32                   g_errorMessageBox = true;

static NSWindow*     g_cursorCaptureWindow;
static b32           g_capturingCursor = false;

static os_log_t      g_log = OS_LOG_DEFAULT;

// Helpers

static void debug_log(OsDbgMsgType type, Str message)
{
	os_log_type_t logType;

	switch(type)
	{
	case OsDbgMsg_Warning:
	case OsDbgMsg_Error:
		logType = OS_LOG_TYPE_ERROR;
		break;
	default:
		logType = OS_LOG_TYPE_DEBUG;
	}

	printf("%.*s\n", STR_EXPAND(message));
	os_log_with_type(g_log, logType, "%{public}.*s", STR_EXPAND(message));
}

static void debug_logf(OsDbgMsgType type, const char* fmt, ...)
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

		debug_log(type, make_str((const u8*)buffer, (usize)len));
	}
}

static b32 assemble_path(OsPath prefix, Str path, char* buffer, usize bufferSize)
{
	if(prefix != OsPath_None && !os_path_is_safe_rel(path))
	{
		ASSERT(!"Unsafe relative path");
		debug_logf(OsDbgMsg_Error, "Unsafe relative path: %.*s", STR_EXPAND(path));
		return false;
	}

	Str basePath;

	switch(prefix)
	{
	case OsPath_None:
		basePath = STR("");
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

	if(bufferSize <= basePath.len + path.len + 2)
	{
		ASSERT(!"Path too long");
		debug_log(OsDbgMsg_Error, STR("assemble_path: Buffer not large enough"));
		return false;
	}

	StrBuf    stringBuffer  = make_strbuf(buffer, bufferSize);
	const Str assembledPath = path_join(basePath, path, &stringBuffer);

	buffer[assembledPath.len] = '\0';

	return true;
}

static b32 debugger_is_present(void)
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

static OS_MEM_COMMIT(macos_mem_commit)
{
	void*       memoryPageAligned = (void*)ALIGN_DOWN((uptr)memory, g_macOs.pageSize);
	const usize alignmentOffset   = (uptr)memory - (uptr)memoryPageAligned;
	const usize pageAlignedSize   = ALIGN_UP(size + alignmentOffset, g_macOs.pageSize);
	return mprotect(memoryPageAligned, pageAlignedSize, PROT_READ | PROT_WRITE) != -1;
}

static OS_MEM_DECOMMIT(macos_mem_decommit)
{
	void*       memoryPageAligned = (void*)ALIGN_DOWN((uptr)memory, g_macOs.pageSize);
	const usize alignmentOffset   = (uptr)memory - (uptr)memoryPageAligned;
	const usize pageAlignedSize   = ALIGN_UP(size + alignmentOffset, g_macOs.pageSize);
	mprotect(memoryPageAligned, pageAlignedSize, PROT_NONE);
}

static OS_TIME_NANOSEC(macos_time_nanosec)
{
	return clock_gettime_nsec_np(CLOCK_MONOTONIC_RAW);
}

static OS_TIME_LOCAL(macos_time_local)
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
		dateTime->year     = (u16)localTime->tm_year + 1900;
		dateTime->millisec = milliseconds;
		dateTime->sec      = (u8)localTime->tm_sec;
		dateTime->min      = (u8)localTime->tm_min;
		dateTime->hour     = (u8)localTime->tm_hour;
		dateTime->day      = (u8)localTime->tm_mday;
		dateTime->month    = (u8)localTime->tm_mon + 1;
		dateTime->weekday  = (u8)localTime->tm_wday + 1;
	}
}

static OS_SLEEP(macos_sleep)
{
	const long      nanoseconds = milliseconds * 1000000l;
	struct timespec timeSpec;

	timeSpec.tv_nsec = nanoseconds % 1000000000l;
	timeSpec.tv_sec = (nanoseconds - timeSpec.tv_nsec) / 1000000000l;

	if(nanosleep(&timeSpec, 0) == -1 && !debugger_is_present())
		g_interrupted = true;
}

static OS_MSG_CONSOLE(macos_msg_console)
{
	fwrite(message.data, sizeof(message.data[0]), message.len, type == OsConsole_Stdout ? stdout : stderr);
}

static OS_MSG_USER(macos_msg_user)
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

	@autoreleasepool
	{
		const char* msgTypeStr[] = {
			"Info",
			"Warning",
			"Error",
			"Fatal Error"
		};

		if(g_errorMessageBox)
		{
			NSAlert* alert = [NSAlert new];

			switch(type)
			{
			case OsMsg_Warning:
				alert.alertStyle = NSAlertStyleWarning;
				break;
			case OsMsg_Error:
			case OsMsg_Fatal:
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
			OsConsoleOut out = type >= OsMsg_Warning ? OsConsole_Stderr : OsConsole_Stdout;
			macos_msg_console(out, str_from_cstr(msgTypeStr[type]));
			macos_msg_console(out, STR(": "));
			macos_msg_console(out, message);
			macos_msg_console(out, STR("\n"));
		}
	}

	if(type == OsMsg_Fatal)
		abort();
}

static OS_MSG_DEBUG(macos_msg_debug)
{
	debug_log(type, message);
}

static OS_MKDIR(macos_mkdir)
{
	char pathBuffer[MAX_PATH_LENGTH];

	if(!assemble_path(prefix, path, pathBuffer, ARRAY_COUNT(pathBuffer)))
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

static OS_FILE_FIND(macos_file_find)
{
	char pathBuffer[MAX_PATH_LENGTH];

	if(!assemble_path(prefix, path, pathBuffer, ARRAY_COUNT(pathBuffer)))
		return false;

	struct stat sb;

	if(stat(pathBuffer, &sb) != 0)
		return false;

	out->prefix       = prefix;
	out->path         = path;
	out->flags        = S_ISDIR(sb.st_mode) ? OsFileInfo_Directory : 0;
	out->size         = (u64)sb.st_size;
	out->lastModified = (OsFileTime)sb.st_mtime;

	return true;
}

static OS_FILE_FIND_MATCHING(macos_file_find_matching)
{
	char tempPath[MAX_PATH_LENGTH];

	if(!assemble_path(prefix, path, tempPath, ARRAY_COUNT(tempPath)))
		return;

	usize       dirPathLen        = cstr_len(tempPath);
	const usize relativePathStart = dirPathLen - path.len;

	if(!path_is_sep((u32)tempPath[dirPathLen - 1]))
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

	mem_copy(patternBuffer, pattern.data, pattern.len);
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

		const Str fileName = str_from_cstr(entry->d_name);

		if(dirPathLen + fileName.len + 1 >= ARRAY_COUNT(tempPath))
			continue;

		mem_copy(tempPath + dirPathLen, fileName.data, fileName.len);
		tempPath[dirPathLen + fileName.len] = '\0';

		struct stat sb;

		if(stat(tempPath, &sb) != 0)
			continue;

		OsFileInfo fileInfo;
		fileInfo.prefix       = prefix;
		fileInfo.path         = make_str((u8*)tempPath + relativePathStart, dirPathLen - relativePathStart + fileName.len);
		fileInfo.flags        = S_ISDIR(sb.st_mode) ? OsFileInfo_Directory : 0;
		fileInfo.size         = (u64)sb.st_size;
		fileInfo.lastModified = (OsFileTime)sb.st_mtime;

		if(!callback(&fileInfo, userData))
			break;
	}

	closedir(dir);
}

static OS_PATH_RESOLVE(macos_path_resolve)
{
	char   tempPath[MAX_PATH_LENGTH];
	Str    result = {0};

	if(prefix == OsPath_None || os_path_is_safe_rel(path))
	{
		if(assemble_path(prefix, path, tempPath, sizeof(tempPath)))
		{
			char* realPath = realpath(tempPath, NULL);

			if(realPath)
			{
				usize len = cstr_len(realPath);

				if(len <= buffer->size - buffer->used)
					result = str_push(buffer, str_from_cstr(realPath));

				free(realPath);
			}
		}
	}

	return result;
}

static OS_FILE_OPEN(macos_file_open)
{
	char         tempPath[MAX_PATH_LENGTH];
	OsFileHandle file = {0};

	if(assemble_path(prefix, path, tempPath, ARRAY_COUNT(tempPath)))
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

static OS_FILE_CLOSE(macos_file_close)
{
	if(file->isValid)
	{
		close((int)(iptr)file->osHandle);
		file->isValid = false;
	}
}

static OS_FILE_READ(macos_file_read)
{
	if(!file->isValid)
		return false;

	return read((int)(iptr)file->osHandle, buffer, size) == (ssize_t)size;
}

static OS_FILE_WRITE(macos_file_write)
{
	if(!file->isValid)
		return false;

	return write((int)(iptr)file->osHandle, data, size) == (ssize_t)size;
}

static OS_FILE_POS(macos_file_pos)
{
	if(!file->isValid)
		return false;

	return (u64)lseek((int)(iptr)file->osHandle, 0, SEEK_CUR);
}

static OS_FILE_SEEK(macos_file_seek)
{
	if(!file->isValid)
		return false;

	return lseek((int)(iptr)file->osHandle, (off_t)pos, SEEK_SET) >= 0;
}

static OS_FILE_COPY(macos_file_copy)
{
	char srcPathBuffer[MAX_PATH_LENGTH];
	char dstPathBuffer[MAX_PATH_LENGTH];

	if(!assemble_path(srcPrefix, srcPath, srcPathBuffer, ARRAY_COUNT(srcPathBuffer)))
		return false;

	if(!assemble_path(dstPrefix, dstPath, dstPathBuffer, ARRAY_COUNT(dstPathBuffer)))
		return false;

	return copyfile(srcPathBuffer, dstPathBuffer, NULL, COPYFILE_ALL) == 0;
}

static OS_FILE_DELETE(macos_file_delete)
{
	char pathBuffer[MAX_PATH_LENGTH];

	if(!assemble_path(prefix, path, pathBuffer, ARRAY_COUNT(pathBuffer)))
		return false;

	return remove(pathBuffer) == 0;
}

static OS_DLL_LOAD(macos_dll_load)
{
	char pathBuf[MAX_PATH_LENGTH];

	if(!assemble_path(OsPath_None, dllName, pathBuf, ARRAY_COUNT(pathBuf)))
		return NULL;

	if(path_ext(dllName).len == 0)
	{
		StrBuf strBuf = make_strbuf(pathBuf, ARRAY_COUNT(pathBuf));
		strBuf.used = cstr_len(pathBuf);
		str_cat(str_from_cstr(pathBuf), STR(".dylib"), &strBuf);

		if(strBuf.used >= ARRAY_COUNT(pathBuf))
			return NULL;

		pathBuf[strBuf.used] = '\0';
	}

	return dlopen(pathBuf, RTLD_NOW);
}

static OS_DLL_UNLOAD(macos_dll_unload)
{
	if(dll)
		dlclose(dll);
}

static OS_DLL_SYMBOL(macos_dll_symbol)
{
	if(dll)
	{
		u8     bufferData[128];
		StrBuf buffer = make_strbuf(bufferData, ARRAY_COUNT(bufferData));
		ASSERT(sym.len < buffer.size);
		str_push(&buffer, sym);
		buffer.data[sym.len] = '\0';
		return dlsym(dll, (const char*)buffer.data);
	}

	return NULL;
}

static OS_QUERY_INTERFACE(macos_query_interface)
{
	if(id == OS_INTERFACE_ID_LOAD_DLL)
	{
		static OsInterfaceLoadDll loadDllInterface = {
			macos_dll_load,
			macos_dll_unload,
			macos_dll_symbol,
		};

		return &loadDllInterface;
	}

	return NULL;
}

// Windowing

static void cursor_move_to_window(NSWindow* window)
{
	const NSRect  windowRect  = window.frame;
	const CGPoint screenPoint = CGPointMake(CGRectGetMidX(windowRect), window.screen.frame.size.height - CGRectGetMidY(windowRect));
	NSNumber*     displayId   = window.screen.deviceDescription[@"NSScreenNumber"];
	CGDisplayMoveCursorToPoint(displayId.unsignedIntValue, screenPoint);
}

static void cursor_capture(b32 capture, b32 currentlyHidden)
{
	g_capturingCursor = capture;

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

static void cursor_capture_in_window(b32 capture, b32 currentlyHidden, NSWindow* window)
{
	if(capture)
	{
		[NSApp activateIgnoringOtherApps:YES];
		[window makeKeyAndOrderFront:nil];
		cursor_move_to_window(window);
		g_cursorCaptureWindow = window;
	}
	else
	{
		g_cursorCaptureWindow = nil;
	}

	cursor_capture(capture, currentlyHidden);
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
	AppInterface*         App;
	GfxInterface*         Gfx;
	NSTrackingArea*       TrackingArea;
	b32                   CapturingCursor;
	AppWindowState        WindowState;
	InputState            Input;
	GCExtendedGamepad*    ConnectedGamepads[MAX_GAMEPADS];
}
@end

@implementation MacOsWindowContentView
- (instancetype)initWithApp:(AppInterface*)app andGfx:(GfxInterface*)gfx
{
	self = [super init];

	if(self)
	{
		App = app;
		Gfx = gfx;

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
	                          !gfx_begin_frame(Gfx, display.width, display.height, display.scaleFactor);

	App->updateAndRender(App, &Input, &display, skipRendering ? NULL : Gfx);

	if(!skipRendering)
		gfx_end_frame(Gfx);

	if(App->windowState != WindowState)
	{
		const b32 oldFullscreenState     = (self.window.styleMask & NSWindowStyleMaskFullScreen) != 0;
		const b32 desiredFullscreenState = (App->windowState == AppWindow_Fullscreen);

		if(oldFullscreenState != desiredFullscreenState)
		{
			debug_log(OsDbgMsg_Info, STR("Toggling fullscreen"));
			[self.window toggleFullScreen:nil];

			const b32 newFullscreenState = (self.window.styleMask & NSWindowStyleMaskFullScreen) != 0;

			if(newFullscreenState)
				WindowState = AppWindow_Fullscreen;

			if(newFullscreenState != oldFullscreenState)
				debug_logf(OsDbgMsg_Info, "Switched fullscreen state to %s", desiredFullscreenState ? "true" : "false");
			else
				debug_logf(OsDbgMsg_Warning, "Failed to switch fullscreen state to %s", desiredFullscreenState ? "true" : "false");
		}

		if(App->windowState != AppWindow_Fullscreen)
		{
			if(App->windowState == AppWindow_Normal)
			{
				debug_log(OsDbgMsg_Info, STR("Restoring window"));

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
					debug_log(OsDbgMsg_Info, STR("Maximizing window"));
					[self.window zoom:nil];
					WindowState = AppWindow_Maximized;
				}
			}
			else if(App->windowState == AppWindow_Minimized)
			{
				if(!self.window.isMiniaturized)
				{
					debug_log(OsDbgMsg_Info, STR("Minimizing window"));
					[self.window miniaturize:nil];
					WindowState = AppWindow_Minimized;
				}
			}
		}

		App->windowState = WindowState;
	}

	if(CapturingCursor != App->captureCursor)
	{
		cursor_capture_in_window(App->captureCursor, App->hideCursor, self.window);
		CapturingCursor = App->captureCursor;
	}

	input_new_frame(&Input);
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

		u32 codepoint = utf8_decode((u8*)chars);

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

		chars += utf8_char_size((u8)*chars);
	}

	if(!Input.keyboard.keys[KeyCodeMap[keyCode]].isDown){ // Ignore repeat
		Input.keyboard.keys[KeyCodeMap[keyCode]].isDown = true;
		++Input.keyboard.keys[KeyCodeMap[keyCode]].transitionCount;
	}
}

- (void)keyUp:(NSEvent*)event
{
	const unsigned short keyCode = event.keyCode;

	if(keyCode >= ARRAY_COUNT(KeyCodeMap))
		return;

	if(Input.keyboard.keys[KeyCodeMap[keyCode]].isDown)
	{
		Input.keyboard.keys[KeyCodeMap[keyCode]].isDown = false;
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

	Input.keyboard.keys[key].isDown = pressed;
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

	if(!g_capturingCursor && self.window == g_cursorCaptureWindow && NSPointInRect(event.locationInWindow, self.frame))
		cursor_capture_in_window(true, App->hideCursor, event.window);
}

- (void)mouseDown:(NSEvent*)event
{
	switch(event.type)
	{
	case NSEventTypeLeftMouseDown:
		Input.mouse.buttons[MouseButton_Left].isDown = true;
		++Input.mouse.buttons[MouseButton_Left].transitionCount;
		[self checkCursorCapture:event];
		break;
	case NSEventTypeRightMouseDown:
		Input.mouse.buttons[MouseButton_Right].isDown = true;
		++Input.mouse.buttons[MouseButton_Right].transitionCount;
		[self checkCursorCapture:event];
		break;
	case NSEventTypeOtherMouseDown:
		switch(event.buttonNumber)
		{
		case 2:
			Input.mouse.buttons[MouseButton_Middle].isDown = true;
			++Input.mouse.buttons[MouseButton_Middle].transitionCount;
			break;
		case 3:
			Input.mouse.buttons[MouseButton_Extra1].isDown = true;
			++Input.mouse.buttons[MouseButton_Extra1].transitionCount;
			break;
		case 4:
			Input.mouse.buttons[MouseButton_Extra2].isDown = true;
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
		Input.mouse.buttons[MouseButton_Left].isDown = false;
		++Input.mouse.buttons[MouseButton_Left].transitionCount;
		break;
	case NSEventTypeRightMouseUp:
		Input.mouse.buttons[MouseButton_Right].isDown = false;
		++Input.mouse.buttons[MouseButton_Right].transitionCount;
		break;
	case NSEventTypeOtherMouseUp:
		switch(event.buttonNumber)
		{
		case 2:
			Input.mouse.buttons[MouseButton_Middle].isDown = false;
			++Input.mouse.buttons[MouseButton_Middle].transitionCount;
			break;
		case 3:
			Input.mouse.buttons[MouseButton_Extra1].isDown = false;
			++Input.mouse.buttons[MouseButton_Extra1].transitionCount;
			break;
		case 4:
			Input.mouse.buttons[MouseButton_Extra2].isDown = false;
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
	debug_logf(OsDbgMsg_Info, "Controller connected: %s", controller.vendorName.UTF8String);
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
			debug_logf(OsDbgMsg_Warning, "Cannot use newly connected gamepad because the maximum number (%i) is already connected", MAX_GAMEPADS);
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

				if(upPressed != Input.gamepads[gamepadIndex].buttons[GamepadButton_DpadUp].isDown)
				{
					button  = GamepadButton_DpadUp;
					pressed = upPressed;
				}
				else if(downPressed != Input.gamepads[gamepadIndex].buttons[GamepadButton_DpadDown].isDown)
				{
					button  = GamepadButton_DpadDown;
					pressed = downPressed;
				}
				else if(leftPressed != Input.gamepads[gamepadIndex].buttons[GamepadButton_DpadLeft].isDown)
				{
					button  = GamepadButton_DpadLeft;
					pressed = leftPressed;
				}
				else if(rightPressed != Input.gamepads[gamepadIndex].buttons[GamepadButton_DpadRight].isDown)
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

				if(pressed == Input.gamepads[gamepadIndex].buttons[GamepadButton_LeftTrigger].isDown)
					return;

				button = GamepadButton_LeftTrigger;
			}
			else if(element == gp.rightTrigger)
			{
				Input.gamepads[gamepadIndex].rightTrigger = gp.rightTrigger.value;
				pressed = !!gp.rightTrigger.isPressed;

				if(pressed == Input.gamepads[gamepadIndex].buttons[GamepadButton_RightTrigger].isDown)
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

				if(upPressed != Input.gamepads[gamepadIndex].buttons[GamepadButton_LeftStickUp].isDown)
				{
					button  = GamepadButton_LeftStickUp;
					pressed = upPressed;
				}
				else if(downPressed != Input.gamepads[gamepadIndex].buttons[GamepadButton_LeftStickDown].isDown)
				{
					button  = GamepadButton_LeftStickDown;
					pressed = downPressed;
				}
				else if(leftPressed != Input.gamepads[gamepadIndex].buttons[GamepadButton_LeftStickLeft].isDown)
				{
					button  = GamepadButton_LeftStickLeft;
					pressed = leftPressed;
				}
				else if(rightPressed != Input.gamepads[gamepadIndex].buttons[GamepadButton_LeftStickRight].isDown)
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

				if(upPressed != Input.gamepads[gamepadIndex].buttons[GamepadButton_RightStickUp].isDown)
				{
					button  = GamepadButton_RightStickUp;
					pressed = upPressed;
				}
				else if(downPressed != Input.gamepads[gamepadIndex].buttons[GamepadButton_RightStickDown].isDown)
				{
					button  = GamepadButton_RightStickDown;
					pressed = downPressed;
				}
				else if(leftPressed != Input.gamepads[gamepadIndex].buttons[GamepadButton_RightStickLeft].isDown)
				{
					button  = GamepadButton_RightStickLeft;
					pressed = leftPressed;
				}
				else if(rightPressed != Input.gamepads[gamepadIndex].buttons[GamepadButton_RightStickRight].isDown)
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
				debug_log(OsDbgMsg_Warning, STR("Unknown gamepad input"));
				return;
			}

			Input.gamepads[gamepadIndex].buttons[button].isDown = pressed;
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
			mem_zero(&Input.gamepads[i], sizeof(GamepadState));
			ConnectedGamepads[i] = nil;
			break;
		}
	}

	debug_logf(OsDbgMsg_Info, "Controller disconnected %s", controller.vendorName.UTF8String);
}

// Window delegate

- (BOOL)windowShouldClose:(NSWindow*)sender
{
	UNUSED(sender);
	debug_log(OsDbgMsg_Info, STR("Exit requested by attempting to close window"));
	App->state = AppState_ExitRequested;
	return false;
}

- (void)windowDidBecomeKey:(NSNotification*)notification
{
	UNUSED(notification);

	if(g_cursorCaptureWindow == self.window)
	{
		const NSPoint windowLocation = [self.window convertPointFromScreen:NSEvent.mouseLocation];
		const NSPoint viewLocation   = [self convertPoint:windowLocation fromView:nil];
		const BOOL    inWindow       = NSPointInRect(NSEvent.mouseLocation, self.frame);
		const BOOL    inContentView  = NSPointInRect(viewLocation, self.bounds);

		if(!inWindow || inContentView)
			cursor_capture_in_window(true, App->hideCursor, self.window); // Only capture the cursor again if the mouse is either in the content view or outside of the window but not in the title bar
	}

	App->onEvent(App, AppEvent_GainedFocus);
}

- (void)windowDidResignKey:(NSNotification*)notification
{
	UNUSED(notification);
	App->onEvent(App, AppEvent_LostFocus);

	if(g_cursorCaptureWindow == self.window)
		cursor_capture(false, App->hideCursor);
}

- (void)windowDidResize:(NSNotification*)notification
{
	UNUSED(notification);

	if(g_capturingCursor && g_cursorCaptureWindow == self.window)
		cursor_move_to_window(self.window);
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
		if(Input.keyboard.keys[i].isDown)
		{
			Input.keyboard.keys[i].isDown = false;
			++Input.keyboard.keys[i].transitionCount;
		}
	}

	for(u32 i = 0; i < MouseButton_MAX; ++i)
	{
		if(Input.mouse.buttons[i].isDown)
		{
			Input.mouse.buttons[i].isDown = false;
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

	if(g_capturingCursor && g_cursorCaptureWindow == self.window)
		cursor_move_to_window(self.window);
}

@end

/*
 * Main window class
 */

@interface MacOsWindow : NSWindow
{
	AppInterface* App;
}
@end

@implementation MacOsWindow : NSWindow

- (id)initWithApp:(AppInterface*)app gfx:(GfxInterface*)gfx width:(u32)width height:(u32)height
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
		MacOsWindowContentView* contentView = [[MacOsWindowContentView alloc] initWithApp:app andGfx:gfx];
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
	debug_log(OsDbgMsg_Info, STR("Exit requested via quit event"));
	App->state = AppState_ExitRequested;
}

// It is necessary to implement this function to avoid getting a system sound when a key is pressed
- (void)keyDown:(NSEvent*)event
{
	UNUSED(event);
}
@end

static NSWindow* macos_main_window_create(Str title, u32 width, u32 height, b32 alwaysOnTop, AppInterface* app, GfxInterface* gfx)
{
	@autoreleasepool
	{
		debug_logf(OsDbgMsg_Info, "Creating main window - Title: '%.*s', Dimensions: %ix%i", STR_EXPAND(title), width, height);

		NSWindow* window = [[MacOsWindow alloc] initWithApp:app gfx:gfx width:width height:height];

		if(!window)
			macos_msg_user(OsMsg_Fatal, STR("Failed to create window"));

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

static b32 app_paths_setup(Str appName)
{
	@autoreleasepool
	{
		if(appName.len == 0)
			appName = STR("DefaultApp");

		NSString*    applicationSupportNSString = NSSearchPathForDirectoriesInDomains(NSApplicationSupportDirectory, NSUserDomainMask, YES).lastObject;
		const Str    applicationSupportDir      = str_from_cstr(applicationSupportNSString.UTF8String);

		if(applicationSupportDir.len >= ARRAY_COUNT(g_userPathBuf) - 2)
		{
			debug_logf(OsDbgMsg_Error, "Application Support directory path is too long: %s", applicationSupportNSString.UTF8String);
			return false;
		}

		// User path

		{
			mem_copy(g_userPathBuf, applicationSupportDir.data, applicationSupportDir.len);
			g_userPathBuf[applicationSupportDir.len] = '\0';
			g_userPath = str_from_cstr(g_userPathBuf);

			if(g_userPath.data[g_userPath.len - 1] != '/')
				g_userPathBuf[g_userPath.len++] = '/';

			if(g_userPath.len + appName.len + 2 >= ARRAY_COUNT(g_userPathBuf))
			{
				debug_logf(OsDbgMsg_Error, "User path is too long: %.*s%.*s", STR_EXPAND(g_userPath), STR_EXPAND(appName));
				return false;
			}

			StrBuf tempBuffer = make_strbuf(g_userPathBuf, sizeof(g_userPathBuf));
			tempBuffer.used = g_userPath.len;
			g_userPath.len += os_filename_make_valid(appName, true, &tempBuffer).len;
			g_userPath.len += str_push(&tempBuffer, STR("/")).len;
		}

		// Save path

		{
			mem_copy(g_savePathBuf, g_userPathBuf, ARRAY_COUNT(g_userPathBuf));
			g_savePath = make_str((const u8*)g_savePathBuf, g_userPath.len);

			const Str saveDir = STR("Saves/");

			if(g_savePath.len + saveDir.len + 2 >= ARRAY_COUNT(g_userPathBuf))
			{
				debug_logf(OsDbgMsg_Error, "Save path is too long: %.*s%.*s%.*s", STR_EXPAND(g_userPath), STR_EXPAND(appName), STR_EXPAND(saveDir));
				return false;
			}

			StrBuf tempBuffer = make_strbuf(g_savePathBuf, sizeof(g_savePathBuf));
			tempBuffer.used = g_savePath.len;
			g_savePath.len += str_push(&tempBuffer, saveDir).len;
		}

		// Temp path

		{
			NSString*    tempDirNSString = NSTemporaryDirectory();
			const Str    tempDir         = str_from_cstr(tempDirNSString.UTF8String);

			if(tempDir.len + appName.len + 2 >= ARRAY_COUNT(g_userPathBuf))
			{
				debug_logf(OsDbgMsg_Error, "Temp path is too long: %.*s%.*s", STR_EXPAND(g_tempPath), STR_EXPAND(appName));
				return false;
			}

			mem_copy(g_tempPathBuf, tempDir.data, tempDir.len);
			g_tempPathBuf[tempDir.len] = '\0';
			g_tempPath = str_from_cstr(g_tempPathBuf);

			if(g_tempPath.data[g_tempPath.len - 1] != '/')
				g_tempPathBuf[g_tempPath.len++] = '/';

			StrBuf tempBuffer = make_strbuf(g_tempPathBuf, sizeof(g_tempPathBuf));
			tempBuffer.used = g_tempPath.len;
			g_tempPath.len += os_filename_make_valid(appName, false, &tempBuffer).len;
			g_tempPath.len += str_push(&tempBuffer, STR("/")).len;
		}

		return true;
	}
}

static b32 macos_interface_init(void)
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
					buffer[path_dir(str_from_cstr(buffer)).len] = '\0';
					chdir(buffer);
				}
			}
		}

		g_log = os_log_create("com.lel.macos", "debug_log");

		NSProcessInfo* processInfo = NSProcessInfo.processInfo;

		debug_logf(OsDbgMsg_Info, "macOS %s", processInfo.operatingSystemVersionString.UTF8String);
		debug_logf(OsDbgMsg_Info, "Logical cpu cores: %i", processInfo.activeProcessorCount);
		debug_logf(OsDbgMsg_Info, "Physical memory: %i gb", processInfo.physicalMemory / GIGABYTES(1));

		// Initialize os interface

		// If we're an app bundle, we're a GUI app and display user messages using a message box (might be overridden if the app reports itself as a console app in its Startup function)
		g_errorMessageBox = NSBundle.mainBundle && NSBundle.mainBundle.bundleIdentifier;

		g_macOs.cpuCount          = (u32)processInfo.activeProcessorCount;
		g_macOs.physMem           = processInfo.physicalMemory;
		g_macOs.pageSize          = (usize)getpagesize();
		g_macOs.memCommit         = macos_mem_commit;
		g_macOs.memDecommit       = macos_mem_decommit;
		g_macOs.timeNanosec       = macos_time_nanosec;
		g_macOs.timeLocal         = macos_time_local;
		g_macOs.sleep             = macos_sleep;
		g_macOs.msgConsole        = macos_msg_console;
		g_macOs.msgUser           = macos_msg_user;
		g_macOs.msgDebug          = macos_msg_debug;
		g_macOs.mkdir             = macos_mkdir;
		g_macOs.fileFind          = macos_file_find;
		g_macOs.fileFindMatching  = macos_file_find_matching;
		g_macOs.pathResolve       = macos_path_resolve;
		g_macOs.fileOpen          = macos_file_open;
		g_macOs.fileClose         = macos_file_close;
		g_macOs.fileRead          = macos_file_read;
		g_macOs.fileWrite         = macos_file_write;
		g_macOs.filePos           = macos_file_pos;
		g_macOs.fileSeek          = macos_file_seek;
		g_macOs.fileCopy          = macos_file_copy;
		g_macOs.fileDelete        = macos_file_delete;
		g_macOs.queryInterface    = macos_query_interface;

		// Initialize base and current working directory

		NSBundle* bundle = [NSBundle mainBundle];

		if(bundle && bundle.bundleIdentifier)
		{
			const Str resourcesDir = str_from_cstr(bundle.resourcePath.UTF8String);

			if(resourcesDir.len >= ARRAY_COUNT(g_basePathBuf) - 2)
			{
				debug_logf(OsDbgMsg_Error, "Resource directory path is too long: %.*s", STR_EXPAND(resourcesDir));
				return false;
			}

			mem_copy(g_basePathBuf, resourcesDir.data, resourcesDir.len);
			g_basePathBuf[resourcesDir.len] = '\0';
		}
		else
		{
			uint32_t bufferSize = sizeof(g_basePathBuf);

			if(_NSGetExecutablePath(g_basePathBuf, &bufferSize) < 0)
			{
				debug_log(OsDbgMsg_Error, STR("Path to executable is too long"));
				return false;
			}

			char* realPath = realpath(g_basePathBuf, NULL);

			if(realPath)
			{
				const usize len = cstr_len(realPath);

				if(len >= sizeof(g_basePathBuf) + 2)
				{
					debug_logf(OsDbgMsg_Error, "Path to executable is too long: %s", realPath);
					free(realPath);
					return false;
				}

				const Str executableDir = path_dir(str_from_cstr(realPath));
				mem_copy(g_basePathBuf, executableDir.data, executableDir.len);
				g_basePathBuf[executableDir.len] = '\0';
				free(realPath);
			}
		}

		g_basePath = str_from_cstr(g_basePathBuf);

		if(g_basePath.data[g_basePath.len - 1] != '/')
			g_basePathBuf[g_basePath.len++] = '/';

		if(!getcwd(g_currPathBuf, ARRAY_COUNT(g_currPathBuf) - 2))
		{
			debug_log(OsDbgMsg_Error, STR("Current working directory path is too long"));
			return false;
		}

		g_currPath = str_from_cstr(g_currPathBuf);

		if(g_currPath.data[g_currPath.len - 1] != '/')
			g_currPathBuf[g_currPath.len++] = '/';

		if(!app_paths_setup(STR("DefaultApp")))
			return false;
	}

	return true;
}

typedef struct ModuleInfo{
	Str    name;
	u64    lastModified;
	void*  handle;
} ModuleInfo;

#ifndef STATIC_BUILD
static b32 module_reload(ModuleInfo* module, Str moduleNamePrefix)
{
	@autoreleasepool
	{
		u8        modulePathBufferData[MAX_PATH_LENGTH * 2];
		StrBuf    modulePathBuffer = STR_BUF(modulePathBufferData);
		NSBundle* bundle           = NSBundle.mainBundle;
		Str       modulePath;

		if(bundle && bundle.bundleIdentifier)
		{
			modulePath = str_from_cstr(bundle.builtInPlugInsPath.UTF8String);
		}
		else
		{
			modulePath = g_basePath;
			modulePath = path_join(modulePath, STR("Modules"), &modulePathBuffer);
		}

		if(moduleNamePrefix.len > 0 && !str_iprefix(module->name, moduleNamePrefix))
		{
			modulePath = path_join(modulePath, moduleNamePrefix, &modulePathBuffer);
			modulePath = str_cat(modulePath, module->name, &modulePathBuffer);
		}
		else
		{
			modulePath = path_join(modulePath, module->name, &modulePathBuffer);
		}

		const Str moduleExt = STR(".dylib");

		if(!str_isuffix(modulePath, moduleExt))
			modulePath = str_cat(modulePath, moduleExt, &modulePathBuffer);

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
					debug_logf(OsDbgMsg_Info, "dlclose %.*s (%p)", STR_EXPAND(modulePath), module->handle);
					dlclose(module->handle);
				}

				module->handle = dlopen((const char*)modulePath.data, RTLD_LAZY);
				debug_logf(module->handle ? OsDbgMsg_Info : OsDbgMsg_Error, "dlopen %.*s (%p) - error: %s", STR_EXPAND(modulePath), module->handle, dlerror());

				return module->handle != NULL;
			}
		}
		else
		{
			debug_logf(OsDbgMsg_Error, "Unable to find module '%.*s' at %.*s", STR_EXPAND(module->name), STR_EXPAND(modulePath));
		}
	}

	return false;
}
#endif

#ifdef STATIC_BUILD
void app_interface_init(AppInterface* interface);
#endif

static b32 app_module_reload(ModuleInfo* module, AppInterface* interface)
{
#ifndef STATIC_BUILD
	if(module_reload(module, STR("app_")))
	{
		AppInterfaceInit* initInterface = (AppInterfaceInit*)dlsym(module->handle, "app_interface_init");

		if(!initInterface)
			macos_msg_user(OsMsg_Fatal, STR("app_interface_init not found in app module"));

		initInterface(interface);

		return true;
	}

	return false;
#else
	UNUSED(module);
	app_interface_init(interface);
	return true;
#endif
}

#ifdef STATIC_BUILD
void gfx_interface_init(GfxInterface* gfx);
#endif

static b32 render_module_reload(ModuleInfo* module, GfxInterface* gfx)
{
#ifndef STATIC_BUILD
	if(module_reload(module, STR("render_")))
	{
		GfxInterfaceInit* initInterface = (GfxInterfaceInit*)dlsym(module->handle, "gfx_interface_init");

		if(!initInterface)
			macos_msg_user(OsMsg_Fatal, STR("gfx_interface_init not found in app module"));

		initInterface(gfx);

		return true;
	}

	return false;
#else
	UNUSED(module);
	gfx_interface_init(gfx);
	return true;
#endif
}

// Entry point

static void signal_handler(int signal)
{
	UNUSED(signal);
	g_interrupted = true;
}

static void init_gui_app(Str appName)
{
	[NSApplication sharedApplication];
	[NSApp setActivationPolicy:NSApplicationActivationPolicyRegular];

	// Initialize main menu bar

	NSMenu*     mainMenu = [NSMenu new];
	NSMenuItem* item     = [NSMenuItem new];
	NSString*   quitText = [[NSString alloc] initWithFormat:@"Quit %.*s", STR_EXPAND(appName)];

	item.submenu           = [NSMenu new];
	item.submenu.itemArray = @[[[NSMenuItem alloc] initWithTitle:quitText action:@selector(handleQuitEvent:withReplyEvent:) keyEquivalent:@"q"]];
	mainMenu.itemArray     = @[item];
	NSApp.mainMenu         = mainMenu;

	g_errorMessageBox = true;
}

int main(int argc, char** argv)
{
	if(!macos_interface_init())
	{
		macos_msg_user(OsMsg_Fatal, STR("Failed to initialize platform"));
		return 1;
	}

	OsFileInfo initCfgFile = {0};
	initCfgFile.prefix = OsPath_Base;
	initCfgFile.path   = STR("init.cfg");
	os_cfg_read(&g_macOs, &argc, &argv, &initCfgFile, &g_config);

	AppInterface         app       = {0};
	ModuleInfo           appModule = {.name = g_config.app};

	if(!app_module_reload(&appModule, &app))
	{
		macos_msg_user(OsMsg_Fatal, STR("Failed to load app"));
		return 1;
	}

	if(!app_paths_setup(app.name))
	{
		macos_msg_user(OsMsg_Fatal, STR("Failed to set up the application specific paths"));
		return 1;
	}

	// Read config again from the user directory now that the path is initialized
	initCfgFile.prefix = OsPath_User;
	os_cfg_read(&g_macOs, NULL, NULL, &initCfgFile, &g_config);

	// Reload app module if the config overrides the name
	if(g_config.app.len > 0 && !str_ieq(appModule.name, g_config.app))
	{
		appModule.name = g_config.app;

		if(!app_module_reload(&appModule, &app))
		{
			macos_msg_user(OsMsg_Fatal, STR("Failed to load app"));
			return 1;
		}

		app_paths_setup(app.name);
	}

	debug_logf(OsDbgMsg_Info, "Base path: %.*s", STR_EXPAND(g_basePath));
	debug_logf(OsDbgMsg_Info, "User path: %.*s", STR_EXPAND(g_userPath));
	debug_logf(OsDbgMsg_Info, "Save path: %.*s", STR_EXPAND(g_savePath));
	debug_logf(OsDbgMsg_Info, "Temp path: %.*s", STR_EXPAND(g_tempPath));
	debug_logf(OsDbgMsg_Info, "Curr path: %.*s", STR_EXPAND(g_currPath));

	// Allocate application memory

	ASSERT(g_macOs.physMem > 0);
	const usize memorySize = g_config.memory > 0 ? g_config.memory : g_macOs.physMem;
	void*       memory     = mmap(NULL, memorySize, PROT_NONE, MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);

	if(!memory || memory == MAP_FAILED)
	{
		macos_msg_user(OsMsg_Fatal, STR("Failed to reserve memory"));
		return 1;
	}

	debug_logf(OsDbgMsg_Info, "Total reserved memory: %.2f mb", (f32)memorySize / MEGABYTES(1));

	// Initialize application

	Str       startupError   = {0};
	AppStartupInfo startupInfo    = {.windowWidth = 800, .windowHeight = 600};
	AppOsInfo    osInfo         = {&g_macOs, argv, (u32)argc, memory, memorySize};
	b32          appInitialized = app.startup(&app, &osInfo, &startupInfo, &startupError);

	if(startupInfo.appType == App_GUI)
		init_gui_app(app.name); // Initialize gui even if app failed to initialize so a message box can be shown

	if(!appInitialized)
	{
		macos_msg_user(OsMsg_Fatal, startupError.len > 0 ? startupError : STR("Failed to initialize app"));
		return 1;
	}

	const usize appMemorySize = ALIGN_UP(startupInfo.memoryBudget, g_macOs.pageSize);

	if(appMemorySize > memorySize)
	{
		macos_msg_user(OsMsg_Fatal, STR("Application requested more than the available memory"));
		return 1;
	}

	debug_logf(OsDbgMsg_Info, "Memory reserved for app: %.2f mb", (f32)appMemorySize / MEGABYTES(1));

	// Run main loop with message pump for GUI apps

	if(startupInfo.appType == App_GUI)
	{
		signal(SIGINT, signal_handler);
		signal(SIGTERM, signal_handler);

		GfxInterface    gfx          = {0};
		ModuleInfo      renderModule = {.name = g_config.renderer};

		if(!render_module_reload(&renderModule, &gfx))
		{
			macos_msg_user(OsMsg_Fatal, STR("Failed to load renderer"));
			return 1;
		}

		NSWindow* mainWindow = macos_main_window_create(
			startupInfo.windowTitle.len > 0 ? startupInfo.windowTitle : app.name,
			startupInfo.windowWidth,
			startupInfo.windowHeight,
			DEBUG,
			&app,
			&gfx);

		const usize rendererMemorySize = memorySize - appMemorySize;
		void*       memoryRenderer     = (u8*)memory + appMemorySize;

		debug_logf(OsDbgMsg_Info, "Memory available to renderer: %.2f mb", (f32)rendererMemorySize / MEGABYTES(1));

		startupError = (Str){0};

		if(!gfx_init(&gfx, (__bridge void*)mainWindow, memoryRenderer, rendererMemorySize, &g_macOs, &startupError))
		{
			macos_msg_user(OsMsg_Fatal, startupError.len > 0 ? startupError : STR("Failed to initialize renderer"));
			return 1;
		}

		[NSApp finishLaunching];
		[NSApp activateIgnoringOtherApps:YES];

		debug_log(OsDbgMsg_Info, STR("Entering main loop"));

		while(app.state == AppState_Running)
		{
#if !defined(STATIC_BUILD) && !defined(SHIPPING_BUILD)
			app.wasReloaded = app_module_reload(&appModule, &app);
			gfx.wasReloaded = render_module_reload(&renderModule, &gfx);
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

			if(g_interrupted)
			{
				debug_log(OsDbgMsg_Info, STR("Interrupted"));
				app.state     = AppState_ExitRequested;
				g_interrupted = false;
			}

			// The app is updated and rendered in the drawRect function of the window's content view which is triggered here
			mainWindow.contentView.needsDisplay = YES;
		}

		debug_log(OsDbgMsg_Info, STR("Exiting main loop"));
		gfx_shutdown(&gfx);
		mainWindow = nil;
	}

	debug_log(OsDbgMsg_Info, STR("Shutting down"));
	app.shutdown(&app);

	return app.exitCode;
}
