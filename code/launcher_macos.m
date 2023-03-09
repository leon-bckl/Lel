#import "lel/input.h"
#import "lel/memory.h"
#import "lel/render.h"
#import "lel/string.h"
#import "lel/platform.h"
#import "lel/application.h"

#import <time.h>
#import <dlfcn.h>
#import <unistd.h>
#import <dirent.h>
#import <signal.h>
#import <fnmatch.h>
#import <pthread.h>
#import <copyfile.h>
#import <sys/mman.h>
#import <sys/stat.h>
#import <sys/sysctl.h>
#import <AppKit/AppKit.h>
#import <Carbon/Carbon.h>
#import <GameController/GameController.h>

// Globals

static struct platform_interface g_MacOSPlatform;

static char                      g_BaseDirectoryBuffer[MAX_PATH_LENGTH];
struct string                    g_BaseDirectory;
static char                      g_UserDirectoryBuffer[MAX_PATH_LENGTH];
struct string                    g_UserDirectory;
static char                      g_SaveDirectoryBuffer[MAX_PATH_LENGTH];
struct string                    g_SaveDirectory;
static char                      g_TempDirectoryBuffer[MAX_PATH_LENGTH];
struct string                    g_TempDirectory;
static char                      g_CurrDirectoryBuffer[MAX_PATH_LENGTH];
struct string                    g_CurrDirectory;

static volatile sig_atomic_t     g_Interrupted = false;
static b32                       g_ErrorMessageBox = true;

static const struct string g_ModuleTmpPath = STR("Lel/TmpModules/");
static const struct string g_ModuleExt = STR(".dylib");

// Helpers

#if DEBUG || defined(DEBUG_OUTPUT)
	#define DEBUG_NSLOG(...) NSLog(@__VA_ARGS__)
#else
	#define DEBUG_NSLOG(...)
#endif

static b32 AssemblePath(enum_platform_dir_prefix Prefix, struct string Path, char* Buffer, usize BufferSize){
	if(Prefix != PlatformDirPrefix_None && !PlatformIsSafeRelativePath(Path)){
		ASSERT(!"Unsafe relative path");
		DEBUG_NSLOG("AssemblePath: Unsafe relative path - %.*s", EXPAND_STRING(Path));
		return false;
	}

	struct string BasePath;

	switch(Prefix){
	case PlatformDirPrefix_None:
		BasePath = STR("");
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
		break;
	default:
		ASSERT(!"Invalid directory");
	}

	if(BufferSize <= BasePath.Length + Path.Length + 2){
		ASSERT(!"Path too long");
		DEBUG_NSLOG("AssemblePath: Buffer not large enough");
		return false;
	}

	struct string_buffer StringBuffer = MakeStringBuffer(Buffer, BufferSize);
	struct string AssembledPath = ConcatenatePaths(BasePath, Path, &StringBuffer);

	Buffer[AssembledPath.Length] = '\0';

	return true;
}

static b32 IsDebuggerPresent(){
	int mib[4];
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
 * macOS platform interface
 */

static PLATFORM_RESERVE_MEMORY(MacOSReserveMemory){
	void* Result = mmap(NULL, Size, PROT_NONE, MAP_PRIVATE | MAP_ANON, -1, 0);

	if(Result != MAP_FAILED){
		msync(Result, Size, MS_SYNC | MS_INVALIDATE);
	}else{
		ASSERT(!"mmap Failed!"); // TODO: Handle error properly
		Result = NULL;
	}

	return Result;
}

static PLATFORM_COMMIT_MEMORY(MacOSCommitMemory){
	(void)mmap(Ptr, Size, PROT_READ | PROT_WRITE, MAP_FIXED | MAP_SHARED | MAP_ANON, -1, 0);
	msync(Ptr, Size, MS_SYNC | MS_INVALIDATE);
}

static PLATFORM_DECOMMIT_MEMORY(MacOSDecommitMemory){
	(void)mmap(Ptr, Size, PROT_NONE, MAP_FIXED | MAP_PRIVATE | MAP_ANON, -1, 0);
	msync(Ptr, Size, MS_SYNC | MS_INVALIDATE);
}

static PLATFORM_FREE_MEMORY(MacOSFreeMemory){
	msync(Ptr, Size, MS_SYNC);
	munmap(Ptr, Size);
}

static PLATFORM_CREATE_DIRECTORY(MacOSCreateDirectory){
	char PathBuffer[MAX_PATH_LENGTH];

	if(!AssemblePath(Prefix, Path, PathBuffer, ARRAY_COUNT(PathBuffer)))
		return false;

	for(char* c = *PathBuffer == '/' ? PathBuffer + 1 : PathBuffer; *c; ++c){
		while(*c && *c != '/')
			++c;

		char curr = *c;

		*c = '\0';

		if(access(PathBuffer, F_OK) != 0){
			if(mkdir(PathBuffer, S_IRWXU | S_IRWXG | S_IROTH | S_IXOTH))
				return false;
		}

		*c = curr;
	}

	return true;
}

static PLATFORM_FIND_FILE(MacOSFindFile){
	char PathBuffer[MAX_PATH_LENGTH];

	if(!AssemblePath(Prefix, Path, PathBuffer, ARRAY_COUNT(PathBuffer)))
		return false;

	struct stat sb;

	if(stat(PathBuffer, &sb) != 0)
		return false;

	Out->Prefix = Prefix;
	Out->Path = Path;
	Out->Flags = S_ISDIR(sb.st_mode) ? FileInfo_Directory : 0;
	Out->Size = sb.st_size;
	Out->LastModified = sb.st_mtime;

	return true;
}

static PLATFORM_FIND_MATCHING_FILES(MacOSFindMatchingFiles){
	char TempPath[MAX_PATH_LENGTH];

	if(!AssemblePath(Prefix, Path, TempPath, ARRAY_COUNT(TempPath)))
		return;

	usize DirPathLen = CStringLength(TempPath);
	usize RelativePathStart = DirPathLen - Path.Length;

	if(!IsPathSeparator(TempPath[DirPathLen - 1])){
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

	CopyMemory(PatternBuffer, Pattern.Data, Pattern.Length);
	PatternBuffer[Pattern.Length] = '\0';

	for(struct dirent* Entry = readdir(Dir); Entry; Entry = readdir(Dir)){
		if(Entry->d_name[0] == '.'){
			if(Entry->d_name[1] == '\0' || (Entry->d_name[1] == '.' && Entry->d_name[2] == '\0'))
				continue;
		}

		if(fnmatch(PatternBuffer, Entry->d_name, FNM_CASEFOLD) != 0)
			continue;

		struct string FileName = StringFromCString(Entry->d_name);

		if(DirPathLen + FileName.Length + 1 >= ARRAY_COUNT(TempPath))
			continue;

		CopyMemory(TempPath + DirPathLen, FileName.Data, FileName.Length);
		TempPath[DirPathLen + FileName.Length] = '\0';

		struct stat sb;

		if(stat(TempPath, &sb) != 0)
			continue;

		struct platform_file_info FileInfo;
		FileInfo.Prefix = Prefix;
		FileInfo.Path = MakeString((u8*)TempPath + RelativePathStart, DirPathLen - RelativePathStart + FileName.Length);
		FileInfo.Flags = S_ISDIR(sb.st_mode) ? FileInfo_Directory : 0;
		FileInfo.Size = sb.st_size;
		FileInfo.LastModified = sb.st_mtime;

		if(!Callback(&FileInfo, UserData))
			break;
	}

	closedir(Dir);
}

static PLATFORM_REAL_PATH(MacOSRealPath){
	char TempPath[MAX_PATH_LENGTH];
	struct string Result = {0};

	if(AssemblePath(Prefix, Path, TempPath, sizeof(TempPath))){
		char* RealPath = realpath(TempPath, NULL);

		if(RealPath){
			usize Len = CStringLength(RealPath);

			if(Len <= Buffer->Size - Buffer->Used)
				Result = StringBufferPush(Buffer, StringFromCString(RealPath));

			free(RealPath);
		}
	}

	return Result;
}

static PLATFORM_OPEN_FILE(MacOSOpenFile){
	char TempPath[MAX_PATH_LENGTH];
	struct platform_file_handle File = {0};

	if(AssemblePath(Prefix, Path, TempPath, ARRAY_COUNT(TempPath))){
		int Flags = Mode == PlatformFile_Read ? O_RDONLY : (O_WRONLY | O_CREAT);

		if(Mode == PlatformFile_WriteTruncate)
			Flags |= O_TRUNC;

		int FileHandle = open(TempPath, Flags, S_IRWXU | S_IRWXG | S_IROTH | S_IXOTH);

		if(FileHandle >= 0){
			File.PlatformHandle = (void*)(iptr)FileHandle;
			File.IsValid = true;

			if(Mode == PlatformFile_WriteAppend)
				lseek(FileHandle, 0, SEEK_END);
		}
	}

	return File;
}

static PLATFORM_CLOSE_FILE(MacOSCloseFile){
	if(File->IsValid){
		close((int)(iptr)File->PlatformHandle);
		File->IsValid = false;
	}
}

static PLATFORM_READ_FILE(MacOSReadFile){
	if(!File->IsValid)
		return false;

	return read((int)(iptr)File->PlatformHandle, Buffer, Size) == (ssize_t)Size;
}

static PLATFORM_WRITE_FILE(MacOSWriteFile){
	if(!File->IsValid)
		return false;

	return write((int)(iptr)File->PlatformHandle, Data, Size) == (ssize_t)Size;
}

static PLATFORM_FILE_POS(MacOSFilePos){
	if(!File->IsValid)
		return false;

	return lseek((int)(iptr)File->PlatformHandle, 0, SEEK_CUR);
}

static PLATFORM_SET_FILE_POS(MacOSSetFilePos){
	if(!File->IsValid)
		return false;

	return lseek((int)(iptr)File->PlatformHandle, (off_t)Pos, SEEK_SET) >= 0;
}

static PLATFORM_COPY_FILE(MacOSCopyFile){
	char SrcPathBuffer[MAX_PATH_LENGTH];
	char DstPathBuffer[MAX_PATH_LENGTH];

	if(!AssemblePath(SrcPrefix, SrcPath, SrcPathBuffer, ARRAY_COUNT(SrcPathBuffer)))
		return false;

	if(!AssemblePath(DstPrefix, DstPath, DstPathBuffer, ARRAY_COUNT(DstPathBuffer)))
		return false;

	return copyfile(SrcPathBuffer, DstPathBuffer, NULL, COPYFILE_ALL) == 0;
}

static PLATFORM_DELETE_FILE(MacOSDeleteFile){
	char PathBuffer[MAX_PATH_LENGTH];

	if(!AssemblePath(Prefix, Path, PathBuffer, ARRAY_COUNT(PathBuffer)))
		return false;

	return remove(PathBuffer) == 0;
}

static PLATFORM_NANOSECONDS(MacOSNanoseconds){
	return clock_gettime_nsec_np(CLOCK_MONOTONIC_RAW);
}

static PLATFORM_CONSOLE_MESSAGE(MacOSConsoleMessage){
	fwrite(Message.Data, sizeof(Message.Data[0]), Message.Length, Type == PlatformConsole_Stdout ? stdout : stderr);
}

static PLATFORM_USER_MESSAGE(MacOSUserMessage){
	@autoreleasepool{
		NSString* MsgStr = [[NSString alloc] initWithBytes:Message.Data length:Message.Length encoding:NSUTF8StringEncoding];
		const char* MsgTypeStr[] = {
			"Info",
			"Warning",
			"Error",
			"Fatal Error"
		};

		DEBUG_NSLOG("%s: %@", MsgTypeStr[Type], MsgStr);

		if(g_ErrorMessageBox){
			NSAlert* Alert = [NSAlert new];

			switch(Type){
			case PlatformMessage_Warning:
				Alert.alertStyle = NSAlertStyleWarning;
				break;
			case PlatformMessage_Error:
			case PlatformMessage_FatalError:
				Alert.alertStyle = NSAlertStyleCritical;
				break;
			default:
				Alert.alertStyle = NSAlertStyleInformational;
			}

			Alert.messageText = [[NSString alloc] initWithUTF8String:MsgTypeStr[Type]];
			Alert.informativeText = MsgStr;
			[Alert addButtonWithTitle:@"OK"];
			[NSApp activateIgnoringOtherApps:YES];
			[Alert runModal];
		}
	}

	if(Type == PlatformMessage_FatalError)
		abort();
}

static PLATFORM_SLEEP(MacOSSleep){
	long Nanoseconds = Milliseconds * 1000000l;
	struct timespec TimeSpec;

	TimeSpec.tv_nsec = Nanoseconds % 1000000000l;
	TimeSpec.tv_sec = (Nanoseconds - TimeSpec.tv_nsec) / 1000000000l;

	if(nanosleep(&TimeSpec, 0) == -1 && !IsDebuggerPresent())
		g_Interrupted = true;
}

static PLATFORM_GET_TIME(MacOSGetLocalTime){
	struct timespec TimeSpec;

	clock_gettime(CLOCK_REALTIME, &TimeSpec);

	// Round nanoseconds to milliseconds
	if(TimeSpec.tv_nsec >= 999500000){
		TimeSpec.tv_sec++;
		DateTime->Millisecond = 0;
	}else{
		DateTime->Millisecond = (u16)((TimeSpec.tv_nsec + 500000) / 1000000);
	}

	struct tm* LocalTime = localtime(&TimeSpec.tv_sec);
	ASSERT(LocalTime);

	DateTime->DayOfWeek = (u16)LocalTime->tm_wday;
	DateTime->Year      = (u16)LocalTime->tm_year + 1900;
	DateTime->Month     = (u16)LocalTime->tm_mon + 1;
	DateTime->Day       = (u16)LocalTime->tm_mday;
	DateTime->Hour      = (u16)LocalTime->tm_hour;
	DateTime->Minute    = (u16)LocalTime->tm_min;
	DateTime->Second    = (u16)LocalTime->tm_sec;
}

struct macos_thread_data{
	platform_thread_proc* Proc;
	void*                 Data;
};

static void* PThreadProc(void* Data){
	struct macos_thread_data* ThreadData = Data;
	ThreadData->Proc(ThreadData->Data);
	free(Data);
	return NULL;
}

STATIC_ASSERT(sizeof(pthread_t) <= sizeof(platform_thread_handle), ThreadHandleSize);

static PLATFORM_CREATE_THREAD(MacOSCreateThread){
	struct macos_thread_data* ThreadData = malloc(sizeof(struct macos_thread_data));

	ThreadData->Proc = Proc;
	ThreadData->Data = Data;

	if(pthread_create((pthread_t*)Handle, NULL, PThreadProc, ThreadData) != 0){
		free(ThreadData);
		return false;
	}

	return true;
}

static PLATFORM_CREATE_MUTEX(MacOSCreateMutex){
	pthread_mutex_t* Mutex = malloc(sizeof(pthread_mutex_t));

	if(pthread_mutex_init(Mutex, NULL) != 0){
		free(Mutex);
		return false;
	}

	*Handle = (platform_mutex_handle)Mutex;

	return true;
}

static PLATFORM_DESTROY_MUTEX(MacOSDestroyMutex){
	pthread_mutex_destroy((pthread_mutex_t*)Mutex);
	free(Mutex);
}

static PLATFORM_LOCK_MUTEX(MacOSLockMutex){
	pthread_mutex_lock((pthread_mutex_t*)Mutex);
}

static PLATFORM_UNLOCK_MUTEX(MacOSUnlockMutex){
	pthread_mutex_unlock((pthread_mutex_t*)Mutex);
}

static PLATFORM_QUERY_INTERFACE(MacOSQueryInterface){
	UNUSED(Id);

	return NULL;
}

// Windowing

@interface MacOSWindow : NSWindow<NSWindowDelegate>{
	@public struct application_interface* Application;
	@public struct input_state*           InputState;
}
@end

@implementation MacOSWindow : NSWindow

- (id)initWithApp:(struct application_interface*)App input:(struct input_state*)Input width:(u32)Width height:(u32)Height {
	if(Width == 0 || Height == 0){
		Width = 800;
		Height = 600;
	}

	self = [super initWithContentRect:NSMakeRect(0, 0, Width, Height)
		            styleMask:NSWindowStyleMaskTitled |
		                      NSWindowStyleMaskClosable |
		                      NSWindowStyleMaskMiniaturizable |
		                      NSWindowStyleMaskResizable
		            backing:NSBackingStoreBuffered
		            defer:NO];

	if(!self){
		NSLog(@"Failed to create NSWindow");
		ASSERT(false);
		return nil;
	}

	self->Application = App;
	self->InputState = Input;
	self.delegate = self;

	if(self->InputState){
		NSNotificationCenter* nc = [NSNotificationCenter defaultCenter];

		[nc addObserver:self selector:@selector(controllerDidConnect:) name:GCControllerDidConnectNotification object:nil];
		[nc addObserver:self selector:@selector(controllerDidDisconnect:) name:GCControllerDidDisconnectNotification object:nil];

		// TODO: Figure out where/if to call the remove observer function
		/* NSNotificationCenter* nc = [NSNotificationCenter defaultCenter];

		[nc removeObserver:self name:GCControllerDidConnectNotification object:nil];
		[nc removeObserver:self name:GCControllerDidDisconnectNotification object:nil]; */
	}

	return self;
}

- (void)controllerDidConnect:(NSNotification*)notification  {
	GCController* Controller = notification.object;
	DEBUG_NSLOG("Controller connected: %@", Controller.vendorName);
	GCExtendedGamepad* Gamepad = Controller.extendedGamepad;
	Controller.playerIndex = GCControllerPlayerIndex1;

	if(Gamepad){
		Gamepad.valueChangedHandler = ^(GCExtendedGamepad * _Nonnull gamepad, GCControllerElement * _Nonnull element){
			UNUSED(gamepad);
			UNUSED(element);
			NSLog(@"TEST");
		};
	}
}

- (void)controllerDidDisconnect:(NSNotification*)notification {
	GCController* Controller = notification.object;
	UNUSED(Controller);
	DEBUG_NSLOG("Controller disconnected %@", Controller.vendorName);
}

- (void)windowDidResize:(NSNotification*)notification {
	UNUSED(notification);
}

- (BOOL)windowShouldClose:(NSWindow*)sender {
	UNUSED(sender);

	Application->State = AppState_ExitRequested;

	return false;
}

- (void)handleQuitEvent:(NSAppleEventDescriptor*)event withReplyEvent:(NSAppleEventDescriptor*)replyEvent {
	UNUSED(event);
	UNUSED(replyEvent);

	Application->State = AppState_ExitRequested;
}

// It is necessary to implement this function to avoid getting a system sound when a key is pressed
- (void)keyDown:(NSEvent*)event {
	UNUSED(event);
}
@end

/*
 * Input processing
 */

static const enum_keyboard_key KeyCodeMap[] = { // Mapping between carbon key codes and enum_keyboard_key
	[kVK_Escape] = Key_Escape,
	[kVK_Delete] = Key_Backspace,
	[kVK_Tab] = Key_Tab,
	[kVK_ANSI_Grave] = Key_Grave,
	[kVK_ANSI_Minus] = Key_Minus,
	[kVK_ANSI_Equal] = Key_Plus,
	[kVK_ANSI_LeftBracket] = Key_LeftBracket,
	[kVK_ANSI_RightBracket] = Key_RightBracket,
	[kVK_ANSI_Backslash] = Key_Backslash,
	[kVK_ANSI_Semicolon] = Key_Semicolon,
	[kVK_ANSI_Quote] = Key_Apostrophe,
	[kVK_ANSI_Period] = Key_Period,
	[kVK_ANSI_Comma] = Key_Comma,
	[kVK_ANSI_Slash] = Key_Slash,
	[kVK_ISO_Section] = Key_NonUsBackslash,
	[kVK_Return] = Key_Enter,
	[kVK_Space] = Key_Space,
	[kVK_ANSI_A] = Key_A,
	[kVK_ANSI_B] = Key_B,
	[kVK_ANSI_C] = Key_C,
	[kVK_ANSI_D] = Key_D,
	[kVK_ANSI_E] = Key_E,
	[kVK_ANSI_F] = Key_F,
	[kVK_ANSI_G] = Key_G,
	[kVK_ANSI_H] = Key_H,
	[kVK_ANSI_I] = Key_I,
	[kVK_ANSI_J] = Key_J,
	[kVK_ANSI_K] = Key_K,
	[kVK_ANSI_L] = Key_L,
	[kVK_ANSI_M] = Key_M,
	[kVK_ANSI_N] = Key_N,
	[kVK_ANSI_O] = Key_O,
	[kVK_ANSI_P] = Key_P,
	[kVK_ANSI_Q] = Key_Q,
	[kVK_ANSI_R] = Key_R,
	[kVK_ANSI_S] = Key_S,
	[kVK_ANSI_T] = Key_T,
	[kVK_ANSI_U] = Key_U,
	[kVK_ANSI_V] = Key_V,
	[kVK_ANSI_W] = Key_W,
	[kVK_ANSI_X] = Key_X,
	[kVK_ANSI_Y] = Key_Y,
	[kVK_ANSI_Z] = Key_Z,
	[kVK_ANSI_1] = Key_1,
	[kVK_ANSI_2] = Key_2,
	[kVK_ANSI_3] = Key_3,
	[kVK_ANSI_4] = Key_4,
	[kVK_ANSI_5] = Key_5,
	[kVK_ANSI_6] = Key_6,
	[kVK_ANSI_7] = Key_7,
	[kVK_ANSI_8] = Key_8,
	[kVK_ANSI_9] = Key_9,
	[kVK_ANSI_0] = Key_0,
	[kVK_LeftArrow] = Key_Left,
	[kVK_RightArrow] = Key_Right,
	[kVK_UpArrow] = Key_Up,
	[kVK_DownArrow] = Key_Down,
	[kVK_CapsLock] = Key_CapsLock,
	[kVK_Shift] = Key_LeftShift,
	[kVK_RightShift] = Key_RightShift,
	[kVK_Control] = Key_LeftControl,
	[kVK_RightControl] = Key_RightControl,
	[kVK_Command] = Key_LeftCommand,
	[kVK_RightCommand] = Key_RightCommand,
	[kVK_Option] = Key_LeftAlt,
	[kVK_RightOption] = Key_RightAlt,
	[0x6e] = Key_Menu,
	[kVK_F1] = Key_F1,
	[kVK_F2] = Key_F2,
	[kVK_F3] = Key_F3,
	[kVK_F4] = Key_F4,
	[kVK_F5] = Key_F5,
	[kVK_F6] = Key_F6,
	[kVK_F7] = Key_F7,
	[kVK_F8] = Key_F8,
	[kVK_F9] = Key_F9,
	[kVK_F10] = Key_F10,
	[kVK_F11] = Key_F11,
	[kVK_F12] = Key_F12,
	[kVK_F13] = Key_F13,
	[kVK_F14] = Key_F14,
	[kVK_F15] = Key_F15,
	[kVK_F16] = Key_F16,
	[kVK_F17] = Key_F17,
	[kVK_F18] = Key_F18,
	[kVK_F19] = Key_F19,
	[kVK_F20] = Key_F20,
	[kVK_Help] = Key_Insert,
	[kVK_ForwardDelete] = Key_Delete,
	[kVK_Home] = Key_Home,
	[kVK_End] = Key_End,
	[kVK_PageUp] = Key_PageUp,
	[kVK_PageDown] = Key_PageDown,
	[kVK_ANSI_KeypadClear] = Key_NumLock,
	[kVK_ANSI_KeypadEquals] = Key_NumEquals,
	[kVK_ANSI_KeypadDivide] = Key_NumDivide,
	[kVK_ANSI_KeypadMultiply] = Key_NumMultiply,
	[kVK_ANSI_KeypadMinus] = Key_NumSubtract,
	[kVK_ANSI_KeypadPlus] = Key_NumAdd,
	[kVK_ANSI_KeypadEnter] = Key_NumEnter,
	[kVK_ANSI_KeypadDecimal] = Key_NumDecimal,
	[kVK_ANSI_Keypad0] = Key_Num0,
	[kVK_ANSI_Keypad1] = Key_Num1,
	[kVK_ANSI_Keypad2] = Key_Num2,
	[kVK_ANSI_Keypad3] = Key_Num3,
	[kVK_ANSI_Keypad4] = Key_Num4,
	[kVK_ANSI_Keypad5] = Key_Num5,
	[kVK_ANSI_Keypad6] = Key_Num6,
	[kVK_ANSI_Keypad7] = Key_Num7,
	[kVK_ANSI_Keypad8] = Key_Num8,
	[kVK_ANSI_Keypad9] = Key_Num9
};

static void ProcessEvent(NSEvent* Event, struct input_state* Input){
	NSEventType EventType = [Event type];

	switch(EventType){
	case NSEventTypeKeyDown:
		{
			Input->Keys[KeyCodeMap[[Event keyCode]]] = true;

			const char* Chars = [[Event characters] UTF8String];

			while(*Chars){
				u32 CharSize = Utf8CharSize(*Chars);

				if(Input->CharCount + CharSize >= ARRAY_COUNT(Input->Chars))
					break;

				u32 CodePoint = Utf8ToCodePoint((u8*)Chars);

				if(CodePoint < 0xF700 || CodePoint > 0xF8FF){ // Ignore code points reserved for function keys
					for(u32 i = 0; i < CharSize; ++i)
						Input->Chars[Input->CharCount + i] = Chars[i];

					Input->CharCount += CharSize;
				}

				Chars += CharSize;
			}

			break;
		}
	case NSEventTypeKeyUp:
		Input->Keys[KeyCodeMap[[Event keyCode]]] = false;
		break;
	case NSEventTypeFlagsChanged:
		{
			enum_keyboard_key Key = KeyCodeMap[[Event keyCode]];
			NSEventModifierFlags ModFlags = [Event modifierFlags];

			// The flags used to check the left/right modifier key state can be found in IOKit/hidsystem/IOLLEvent.h
			switch(Key){
			case Key_LeftShift:
				Input->Keys[Key_LeftShift] = (ModFlags & NX_DEVICELSHIFTKEYMASK) != 0;
				break;
			case Key_RightShift:
				Input->Keys[Key_RightShift] = (ModFlags & NX_DEVICERSHIFTKEYMASK) != 0;
				break;
			case Key_LeftControl:
				Input->Keys[Key_LeftControl] = (ModFlags & NX_DEVICELCTLKEYMASK) != 0;
				break;
			case Key_RightControl:
				Input->Keys[Key_RightControl] = (ModFlags & NX_DEVICERCTLKEYMASK) != 0;
				break;
			case Key_LeftAlt:
				Input->Keys[Key_LeftAlt] = (ModFlags & NX_DEVICELALTKEYMASK) != 0;
				break;
			case Key_RightAlt:
				Input->Keys[Key_RightAlt] = (ModFlags & NX_DEVICERALTKEYMASK) != 0;
				break;
			case Key_LeftCommand:
				Input->Keys[Key_LeftCommand] = (ModFlags & NX_DEVICELCMDKEYMASK) != 0;
				break;
			case Key_RightCommand:
				Input->Keys[Key_RightCommand] = (ModFlags & NX_DEVICERCMDKEYMASK) != 0;
				break;
			case Key_CapsLock:
				// NOTE: CapsLock works like a toggle key here
				Input->Keys[Key_CapsLock] = (ModFlags & NX_ALPHASHIFTMASK) != 0;
				break;
			default:
				break;
			}

			break;
		}
	case NSEventTypeLeftMouseDown:
		Input->Buttons[MouseButton_Left] = true;
		break;
	case NSEventTypeLeftMouseUp:
		Input->Buttons[MouseButton_Left] = false;
		break;
	case NSEventTypeRightMouseDown:
		Input->Buttons[MouseButton_Right] = true;
		break;
	case NSEventTypeRightMouseUp:
		Input->Buttons[MouseButton_Right] = false;
		break;
	case NSEventTypeOtherMouseDown:
		switch([Event buttonNumber]){
		case 2:
			Input->Buttons[MouseButton_Middle] = true;
			break;
		case 3:
			Input->Buttons[MouseButton_Extra1] = true;
			break;
		case 4:
			Input->Buttons[MouseButton_Extra2] = true;
		}

		break;
	case NSEventTypeOtherMouseUp:
		switch([Event buttonNumber]){
		case 2:
			Input->Buttons[MouseButton_Middle] = false;
			break;
		case 3:
			Input->Buttons[MouseButton_Extra1] = false;
			break;
		case 4:
			Input->Buttons[MouseButton_Extra2] = false;
		}

		break;
	case NSEventTypeScrollWheel:
		if([Event hasPreciseScrollingDeltas])
			Input->VerticalScroll = (f32)[Event scrollingDeltaY] * 0.1f; // From glfw. The multiplication with 0.1 gives somewhat consistent values
		else
			Input->VerticalScroll = (f32)[Event scrollingDeltaY];

		break;
	case NSEventTypeMouseMoved:
		{
			static f32 PrevX = -1.0f;
			static f32 PrevY = -1.0f;

			NSPoint Location = [NSEvent mouseLocation];

			if(PrevX >= 0.0f){ // Prevent initial high relative movement
				Input->RelMouseX = (f32)Location.x - PrevX;
				Input->RelMouseY = (f32)Location.y - PrevY;
			}

			PrevX = (f32)Location.x;
			PrevY = (f32)Location.y;

			NSWindow* Window = [Event window];

			if(Window){
				NSPoint LocationInWindow = [Event locationInWindow];

				Input->MouseX = MAX((i32)LocationInWindow.x, 0);
				Input->MouseY = MAX((i32)([[Window contentView] frame].size.height - LocationInWindow.y), 0);
			}

			break;
		}
	default:
		break;
	}
}

static MacOSWindow* MacOSCreateMainWindow(struct string Title, u32 Width, u32 Height, b32 Maximize, b32 AlwaysOnTop, struct application_interface* App, struct input_state* Input){
	@autoreleasepool{
		DEBUG_NSLOG("Creating window - Title: '%.*s', Dimensions: %ix%i", EXPAND_STRING(Title), Width, Height);

		MacOSWindow* Window = [[MacOSWindow alloc] initWithApp:App input:Input width:Width height:Height];

		[Window cascadeTopLeftFromPoint:NSMakePoint(20, 20)];
		[Window setTitle:[[NSString alloc] initWithBytes:Title.Data length:Title.Length encoding:NSUTF8StringEncoding]];
		[NSApp setActivationPolicy:NSApplicationActivationPolicyRegular];
		[NSApp activateIgnoringOtherApps:YES]; // Cause window to appear in foreground
		[Window makeKeyAndOrderFront:nil];
		[Window setCollectionBehavior:NSWindowCollectionBehaviorFullScreenPrimary]; // Enable full screen button

		if(AlwaysOnTop)
			[Window setLevel:NSFloatingWindowLevel];

		if(Maximize)
			[Window setFrame:[[NSScreen mainScreen] visibleFrame] display:YES];

		// Catching case when user quits app by right-clicking the dock icon
		[[NSAppleEventManager sharedAppleEventManager] setEventHandler:Window
		                                               andSelector:@selector(handleQuitEvent:withReplyEvent:)
		                                               forEventClass:kCoreEventClass
		                                               andEventID:kAEQuitApplication];

		return Window;
	}
}

/*
 * Initialization
 */

static b32 InitializeMacOSPlatformLayer(){
	// Initialize platform interface

	@autoreleasepool{
		g_ErrorMessageBox = [NSBundle mainBundle] && [[NSBundle mainBundle] bundleIdentifier];

		NSProcessInfo* ProcessInfo = [NSProcessInfo processInfo];

		g_MacOSPlatform.ProcessorCount    = ProcessInfo.activeProcessorCount;
		g_MacOSPlatform.PhysicalMemory    = ProcessInfo.physicalMemory;
		g_MacOSPlatform.PageSize          = getpagesize();
		g_MacOSPlatform.ReserveMemory     = MacOSReserveMemory;
		g_MacOSPlatform.CommitMemory      = MacOSCommitMemory;
		g_MacOSPlatform.DecommitMemory    = MacOSDecommitMemory;
		g_MacOSPlatform.FreeMemory        = MacOSFreeMemory;
		g_MacOSPlatform.CreateDirectory   = MacOSCreateDirectory;
		g_MacOSPlatform.FindFile          = MacOSFindFile;
		g_MacOSPlatform.FindMatchingFiles = MacOSFindMatchingFiles;
		g_MacOSPlatform.RealPath          = MacOSRealPath;
		g_MacOSPlatform.OpenFile          = MacOSOpenFile;
		g_MacOSPlatform.CloseFile         = MacOSCloseFile;
		g_MacOSPlatform.ReadFile          = MacOSReadFile;
		g_MacOSPlatform.WriteFile         = MacOSWriteFile;
		g_MacOSPlatform.FilePos           = MacOSFilePos;
		g_MacOSPlatform.SetFilePos        = MacOSSetFilePos;
		g_MacOSPlatform.CopyFile          = MacOSCopyFile;
		g_MacOSPlatform.DeleteFile        = MacOSDeleteFile;
		g_MacOSPlatform.Nanoseconds       = MacOSNanoseconds;
		g_MacOSPlatform.ConsoleMessage    = MacOSConsoleMessage;
		g_MacOSPlatform.UserMessage       = MacOSUserMessage;
		g_MacOSPlatform.Sleep             = MacOSSleep;
		g_MacOSPlatform.GetLocalTime      = MacOSGetLocalTime;
		g_MacOSPlatform.CreateThread      = MacOSCreateThread;
		g_MacOSPlatform.CreateMutex       = MacOSCreateMutex;
		g_MacOSPlatform.DestroyMutex      = MacOSDestroyMutex;
		g_MacOSPlatform.LockMutex         = MacOSLockMutex;
		g_MacOSPlatform.UnlockMutex       = MacOSUnlockMutex;
		g_MacOSPlatform.QueryInterface    = MacOSQueryInterface;

		// Initialize data and current working directory

		NSBundle* Bundle = [NSBundle mainBundle];
		struct string  ResourcesDir;

		if(Bundle && [Bundle bundleIdentifier])
			ResourcesDir = StringFromCString([[[NSBundle mainBundle] resourcePath] UTF8String]);
		else
			ResourcesDir = PathWithoutFileName(StringFromCString([[ProcessInfo arguments][0] UTF8String]));

		if(ResourcesDir.Length >= ARRAY_COUNT(g_BaseDirectoryBuffer) - 2)
			return false;

		CopyMemory(g_BaseDirectoryBuffer, ResourcesDir.Data, ResourcesDir.Length);
		g_BaseDirectory = StringFromCString(g_BaseDirectoryBuffer);

		if(g_BaseDirectory.Data[g_BaseDirectory.Length - 1] != '/')
			g_BaseDirectoryBuffer[g_BaseDirectory.Length++] = '/';

		NSString* ApplicationSupportNSString = [NSSearchPathForDirectoriesInDomains(NSApplicationSupportDirectory, NSUserDomainMask, YES) lastObject];
		struct string ApplicationSupportDir = StringFromCString([ApplicationSupportNSString UTF8String]);

		if(ApplicationSupportDir.Length >= ARRAY_COUNT(g_UserDirectoryBuffer) - 1)
			return false;

		CopyMemory(g_UserDirectoryBuffer, ApplicationSupportDir.Data, ApplicationSupportDir.Length);
		g_UserDirectory = StringFromCString(g_UserDirectoryBuffer);

		if(g_UserDirectory.Data[g_UserDirectory.Length - 1] != '/')
			g_UserDirectoryBuffer[g_UserDirectory.Length++] = '/';

		CopyMemory(g_SaveDirectoryBuffer, g_UserDirectoryBuffer, ARRAY_COUNT(g_UserDirectoryBuffer));
		g_SaveDirectory = StringFromCString(g_SaveDirectoryBuffer);

		NSString* TempDirNSString = NSTemporaryDirectory();
		struct string TempDir = StringFromCString([TempDirNSString UTF8String]);

		if(TempDir.Length >= ARRAY_COUNT(g_UserDirectoryBuffer) - 1)
			return false;

		CopyMemory(g_TempDirectoryBuffer, TempDir.Data, TempDir.Length);
		g_TempDirectory = StringFromCString(g_TempDirectoryBuffer);

		if(g_TempDirectory.Data[g_TempDirectory.Length - 1] != '/')
			g_TempDirectoryBuffer[g_TempDirectory.Length++] = '/';

		if(!getcwd(g_CurrDirectoryBuffer, ARRAY_COUNT(g_CurrDirectoryBuffer) - 1))
			return false;

		g_CurrDirectory = StringFromCString(g_CurrDirectoryBuffer);

		if(g_CurrDirectory.Data[g_CurrDirectory.Length - 1] != '/')
			g_CurrDirectoryBuffer[g_CurrDirectory.Length++] = '/';

		DEBUG_NSLOG("Base directory: %.*s", EXPAND_STRING(g_BaseDirectory));
		DEBUG_NSLOG("User directory: %.*s", EXPAND_STRING(g_UserDirectory));
		DEBUG_NSLOG("Save directory: %.*s", EXPAND_STRING(g_SaveDirectory));
		DEBUG_NSLOG("Temp directory: %.*s", EXPAND_STRING(g_TempDirectory));
		DEBUG_NSLOG("Curr directory: %.*s", EXPAND_STRING(g_CurrDirectory));
	}

	return true;
}

struct module_info{
	struct string Name;
	u64           LastModified;
	void*         Handle;
};

#ifndef STATIC_BUILD
// TODO: Rewrite this mess
static b32 ReloadModule(struct module_info* Module, struct string ModuleNamePrefix){
	@autoreleasepool{
		b32 Result = false;
		u8 ModulePathBufferData[MAX_PATH_LENGTH * 2];
		struct string_buffer ModulePathBuffer = STR_BUFFER(ModulePathBufferData);
		NSBundle* Bundle = [NSBundle mainBundle];
		struct string ModulePath;

		if(Bundle && [Bundle bundleIdentifier])
			ModulePath = StringFromCString([[[NSBundle mainBundle] builtInPlugInsPath] UTF8String]);
		else
			ModulePath = PathWithoutFileName(StringFromCString([[[NSProcessInfo processInfo] arguments][0] UTF8String]));

		ModulePath = ConcatenatePaths(ModulePath, STR("Modules"), &ModulePathBuffer);

		if(ModuleNamePrefix.Length > 0 && !StringStartsWithCaseInsensitive(Module->Name, ModuleNamePrefix)){
			ModulePath = ConcatenatePaths(ModulePath, ModuleNamePrefix, &ModulePathBuffer);
			ModulePath = ConcatenateStrings(ModulePath, Module->Name, &ModulePathBuffer);
		}else{
			ModulePath = ConcatenatePaths(ModulePath, Module->Name, &ModulePathBuffer);
		}

		if(!StringEndsWithCaseInsensitive(ModulePath, g_ModuleExt))
			ModulePath = ConcatenateStrings(ModulePath, g_ModuleExt, &ModulePathBuffer);

		struct platform_file_info FileInfo;

		if(MacOSFindFile(PlatformDirPrefix_None, ModulePath, &FileInfo)){
			if(Module->LastModified != FileInfo.LastModified || !Module->Handle){
				u8 TempFileNameBufferData[64];
				struct string_buffer TempFileNameBuffer = STR_BUFFER(TempFileNameBufferData);
				struct string TempFileNameBase = U64ToString(MacOSNanoseconds(), 10, &TempFileNameBuffer);
				struct string TempFileName = ConcatenateStrings(TempFileNameBase, g_ModuleExt, &TempFileNameBuffer);
				struct string TempModulePath = ConcatenatePaths(g_ModuleTmpPath, TempFileName, &ModulePathBuffer);

				if(MacOSCreateDirectory(PlatformDirPrefix_Temp, g_ModuleTmpPath) && MacOSCopyFile(FileInfo.Prefix, FileInfo.Path, PlatformDirPrefix_Temp, TempModulePath)){
					// NOTE: We don't actually call dlclose(Module->Handle) because there might still be active pointers to strings or functions

					char Buffer[MAX_PATH_LENGTH];

					if(AssemblePath(PlatformDirPrefix_Temp, TempModulePath, Buffer, ARRAY_COUNT(Buffer))){
						Module->Handle = dlopen(Buffer, RTLD_LAZY);
						DEBUG_NSLOG("Loaded module %.*s (%p) - error: %s", EXPAND_STRING(ModulePath), Module->Handle, dlerror());
						Module->LastModified = FileInfo.LastModified;
						Result = Module->Handle != NULL;
					}
				}else{
					DEBUG_NSLOG("Failed to copy module file to temporary location (%.*s -> %.*s)", EXPAND_STRING(FileInfo.Path), EXPAND_STRING(TempFileName));
				}
			}
		}else{
			DEBUG_NSLOG("Unable to find module '%.*s' at %.*s", EXPAND_STRING(FileNameWithoutExtension(Module->Name)), EXPAND_STRING(ModulePath));
		}

		return Result;
	}
}
#endif

#ifdef STATIC_BUILD
void InitializeApplicationInterface(struct application_interface* Interface);
#endif

static b32 ReloadAppModule(struct module_info* Module, struct application_interface* Interface){
#ifndef STATIC_BUILD
	if(ReloadModule(Module, STR("app_"))){
		initialize_application_interface* InitInterface = (initialize_application_interface*)dlsym(Module->Handle, "InitializeApplicationInterface");

		if(!InitInterface)
			MacOSUserMessage(PlatformMessage_FatalError, STR("InitializeApplicationInterface not found in app module"));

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

static b32 ReloadRenderModule(struct module_info* Module, struct render_interface* Renderer){
#ifndef STATIC_BUILD
	if(ReloadModule(Module, STR("render_"))){
		initialize_render_interface* InitInterface = (initialize_render_interface*)dlsym(Module->Handle, "InitializeRenderInterface");

		if(!InitInterface)
			MacOSUserMessage(PlatformMessage_FatalError, STR("InitializeRenderInterface not found in app module"));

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

static void SignalHandler(int Signal){
	UNUSED(Signal);
	g_Interrupted = true;
}

int main(int argc, char** argv){
	if(!InitializeMacOSPlatformLayer()){
		MacOSUserMessage(PlatformMessage_FatalError, STR("Failed to initialize application"));

		return 1;
	}

#ifndef APP_MODULE_NAME
	#define APP_MODULE_NAME default
#endif
	struct string AppModuleName = STR(STRINGIFY(APP_MODULE_NAME));

#ifndef RENDERER_MODULE_NAME
	#define RENDERER_MODULE_NAME metal
#endif
	struct string RendererModuleName = STR(STRINGIFY(RENDERER_MODULE_NAME));

	for(int i = 1; i < argc; ++i){
		struct string Arg = StringFromCString(argv[i]);
		struct string AppArg = STR("--app=");
		struct string RendererArg = STR("--renderer=");
		b32 FoundArg = false;

		if(StringStartsWithCaseInsensitive(Arg, AppArg)){
			AppModuleName = Substring(Arg, AppArg.Length, Arg.Length - AppArg.Length);
			FoundArg = true;
		}

		if(StringStartsWithCaseInsensitive(Arg, RendererArg)){
			RendererModuleName = Substring(Arg, RendererArg.Length, Arg.Length - RendererArg.Length);
			FoundArg = true;
		}

		if(FoundArg){
			argv[i] = argv[0];
			--i;
			--argc;
			++argv;
		}else{
			break;
		}
	}

	struct app_platform_info PlatformInfo = {&g_MacOSPlatform, (u32)argc, argv, 1, {STR("metal")}};
	struct app_startup_info StartupInfo = {.WindowWidth = 800, .WindowHeight = 600, .MaximizeWindow = false};
	struct application_interface App = {0};
	struct module_info AppModule = {.Name = AppModuleName};

	if(!ReloadAppModule(&AppModule, &App)){
		MacOSUserMessage(PlatformMessage_FatalError, STR("Failed to load app"));

		return 1;
	}

	struct string StartupError;

	if(!App.Startup(&App, &PlatformInfo, &StartupInfo, &StartupError)){
		MacOSUserMessage(PlatformMessage_FatalError, StartupError.Length > 0 ? StartupError: STR("Failed to initialize app"));

		return 1;
	}

	g_ErrorMessageBox = StartupInfo.AppType == App_GUI;

	if(StartupInfo.AppType == App_GUI){
		signal(SIGINT, SignalHandler);
		signal(SIGTERM, SignalHandler);

		struct input_state Input = {0};
		struct render_interface Renderer = {0};
		struct module_info RenderModule = {.Name = RendererModuleName};

		if(!ReloadRenderModule(&RenderModule, &Renderer)){
			MacOSUserMessage(PlatformMessage_FatalError, STR("Failed to load renderer"));

			return 1;
		}

		NSWindow* MainWindow = MacOSCreateMainWindow(StartupInfo.WindowTitle, StartupInfo.WindowWidth, StartupInfo.WindowHeight, StartupInfo.MaximizeWindow, DEBUG, &App, &Input);

		if(!RendererStartup(&Renderer, (__bridge void*)MainWindow, StartupInfo.RendererMemory, &StartupError)){
			MacOSUserMessage(PlatformMessage_FatalError, StartupError.Length > 0 ? StartupError : STR("Failed to initialize renderer"));

			return 1;
		}

		while(App.State == AppState_Running){
			b32 AppWasReloaded = false;

#ifndef STATIC_BUILD
			AppWasReloaded = ReloadAppModule(&AppModule, &App);
			ReloadRenderModule(&RenderModule, &Renderer);
#endif

			@autoreleasepool{
				NSEvent* Event;

				while((Event = [NSApp nextEventMatchingMask:NSEventMaskAny untilDate:nil inMode:NSDefaultRunLoopMode dequeue:YES])){
					[NSApp sendEvent:Event];

					ProcessEvent(Event, &Input);
				}
			}

			if(g_Interrupted){
				DEBUG_NSLOG("Interrupted");
				App.State = AppState_ExitRequested;
				g_Interrupted = false;
			}

			App.UpdateAndRender(&App, &Input, &Renderer, AppWasReloaded);
			Input.CharCount = 0;
		}

		RendererShutdown(&Renderer);
		MainWindow = nil;
	}

	PlatformDeleteFileOrDirectory(&g_MacOSPlatform, PlatformDirPrefix_Temp, g_ModuleTmpPath);
}
