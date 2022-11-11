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
#import <Cocoa/Cocoa.h>
#import <Carbon/Carbon.h>

// Globals

static struct platform_interface MacOSPlatform;

static char                      BaseDirectoryBuffer[MAX_PATH_LENGTH];
struct string                    BaseDirectory;
static char                      UserDirectoryBuffer[MAX_PATH_LENGTH];
struct string                    UserDirectory;
static char                      SaveDirectoryBuffer[MAX_PATH_LENGTH];
struct string                    SaveDirectory;
static char                      TempDirectoryBuffer[MAX_PATH_LENGTH];
struct string                    TempDirectory;
static char                      CurrDirectoryBuffer[MAX_PATH_LENGTH];
struct string                    CurrDirectory;

static volatile sig_atomic_t     Interrupted;
static b32                       ErrorMessageBox = true;

// Helpers

#if DEBUG || defined(DEBUG_OUTPUT)
	#define DEBUG_NSLOG(...) NSLog(__VA_ARGS__)
#else
	#define DEBUG_NSLOG(...)
#endif

static b32 AssemblePath(enum_platform_directory Directory, struct string Prefix, struct string FileName, char* Buffer, usize BufferSize, usize* OutPrefixOffset){
	struct string BasePath;

	switch(Directory){
	case PlatformDirectory_None:
		BasePath = STR("");
		break;
	case PlatformDirectory_Base:
		BasePath = BaseDirectory;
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
	default:
		ASSERT(!"Invalid directory");
	}

	if(BufferSize <= BasePath.Length + Prefix.Length + FileName.Length + 2){
		DEBUG_NSLOG(@"AssemblePath: Buffer not large enough");
		return false;
	}

	if(OutPrefixOffset)
		*OutPrefixOffset = BasePath.Length;

	struct string_buffer StringBuffer = MakeStringBuffer(Buffer, BufferSize);
	struct string Path = ConcatenatePaths(BasePath, Prefix, &StringBuffer);

	Path = ConcatenatePaths(Path, FileName, &StringBuffer);
	Buffer[Path.Length] = '\0';

	return true;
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
	char Path[MAX_PATH_LENGTH];

	if(!AssemblePath(Parent, RelativePath, STR(""), Path, ARRAY_COUNT(Path), NULL))
		return false;

	for(char* c = *Path == '/' ? Path + 1 : Path; *c; ++c){
		while(*c && *c != '/')
			++c;

		char curr = *c;

		*c = '\0';

		if(access(Path, F_OK) != 0){
			if(mkdir(Path, S_IRWXU | S_IRWXG | S_IROTH | S_IXOTH))
				return false;
		}

		*c = curr;
	}

	return true;
}

static PLATFORM_FIND_FILE(MacOSFindFile){
	char                      Path[MAX_PATH_LENGTH];
	struct platform_file_info FileInfo;

	FileInfo.Directory = Directory;
	FileInfo.Prefix = RelativePath;
	FileInfo.Name = STR("");

	if(!PlatformPathIsAccessible(&FileInfo) || !AssemblePath(Directory, STR(""), RelativePath, Path, ARRAY_COUNT(Path), NULL))
		return false;

	struct stat sb;

	if(stat(Path, &sb) == 0){
		Out->Directory = Directory;
		Out->Prefix = PathWithoutFileName(RelativePath);
		Out->Name = FileNameFromPath(RelativePath);
		Out->IsDirectory = S_ISDIR(sb.st_mode);
		Out->Size = sb.st_size;
		Out->LastModified = sb.st_mtime;

		return true;
	}

	return false;
}

static PLATFORM_FIND_MATCHING_FILES(MacOSFindMatchingFiles){
	char   TempPath[MAX_PATH_LENGTH];
	struct platform_file_info FileInfo;

	FileInfo.Directory = Directory;
	FileInfo.Prefix = Prefix;
	FileInfo.Name = Pattern;

	usize PrefixOffset;

	if(!PlatformPathIsAccessible(&FileInfo) || !AssemblePath(Directory, Prefix, PathWithoutFileName(Pattern), TempPath, ARRAY_COUNT(TempPath), &PrefixOffset))
		return;

	usize DirPathLen = CStringLength(TempPath);

	struct string FileNamePattern = FileNameFromPath(Pattern);
	char          PatternBuffer[128];

	if(FileNamePattern.Length >= ARRAY_COUNT(PatternBuffer) - 1)
		return;

	CopyMemory(PatternBuffer, FileNamePattern.Data, FileNamePattern.Length);
	PatternBuffer[FileNamePattern.Length] = '\0';

	DIR* Dir = opendir(TempPath);

	if(!Dir)
		return;

	FileInfo.Prefix = MakeString((u8*)TempPath + PrefixOffset, DirPathLen - PrefixOffset - PathWithoutFileName(Pattern).Length);

	for(struct dirent* Entry = readdir(Dir); Entry; Entry = readdir(Dir)){
		if((Entry->d_name[0] == '.' && Entry->d_name[1] == '\0') || (Entry->d_name[0] == '.' && Entry->d_name[1] == '.' && Entry->d_name[2] == '\0'))
			continue;

		if(fnmatch(PatternBuffer, Entry->d_name, FNM_CASEFOLD) != 0)
			continue;

		TempPath[DirPathLen] = '\0';

		struct string EntryName = StringFromCString(Entry->d_name);

		if(DirPathLen + EntryName.Length >= ARRAY_COUNT(TempPath))
			continue;

		CopyMemory(TempPath + DirPathLen, EntryName.Data, EntryName.Length);
		TempPath[DirPathLen + EntryName.Length] = '\0';

		struct stat sb;

		if(stat(TempPath, &sb) != 0)
			continue;

		FileInfo.Directory = Directory;
		FileInfo.Name = EntryName;
		FileInfo.IsDirectory = S_ISDIR(sb.st_mode);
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

	if(AssemblePath(FileInfo->Directory, FileInfo->Prefix, FileInfo->Name, TempPath, sizeof(TempPath), NULL)){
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
	char Path[MAX_PATH_LENGTH];

	if(!PlatformPathIsAccessible(Info))
		return false;

	b32 Success = false;

	if(AssemblePath(Info->Directory, Info->Prefix, Info->Name, Path, ARRAY_COUNT(Path), NULL)){
		int Flags = Mode == PlatformFile_Read ? O_RDONLY : (O_WRONLY | O_CREAT);

		if(Mode == PlatformFile_WriteTruncate)
			Flags |= O_TRUNC;

		int FileHandle = open(Path, Flags, S_IRWXU | S_IRWXG | S_IROTH | S_IXOTH);

		if(FileHandle >= 0){
			*Handle = (platform_file_handle)(iptr)FileHandle;
			Success = true;

			if(Mode == PlatformFile_WriteAppend){
				lseek(FileHandle, 0, SEEK_END);
			}else if(Mode == PlatformFile_Read){
				struct stat sb;

				if(fstat(FileHandle, &sb) == 0){
					Info->Size = sb.st_size;
				}else{
					close(FileHandle);
					Success = false;
				}
			}
		}
	}

	return Success;
}

static PLATFORM_CLOSE_FILE(MacOSCloseFile){
	close((int)(iptr)File);
}

static PLATFORM_READ_FILE(MacOSReadFile){
	return read((int)(iptr)File, Buffer, Size) == (ssize_t)Size;
}

static PLATFORM_WRITE_FILE(MacOSWriteFile){
	return write((int)(iptr)File, Data, Size) == (ssize_t)Size;
}

static PLATFORM_FILE_POS(MacOSFilePos){
	return lseek((int)(iptr)File, 0, SEEK_CUR);
}

static PLATFORM_SET_FILE_POS(MacOSSetFilePos){
	return lseek((int)(iptr)File, (off_t)Pos, SEEK_SET) >= 0;
}

static PLATFORM_COPY_FILE(MacOSCopyFile){
	char SrcPath[MAX_PATH_LENGTH];
	char DstPath[MAX_PATH_LENGTH];

	if(!AssemblePath(Info->Directory, Info->Prefix, Info->Name, SrcPath, ARRAY_COUNT(SrcPath), NULL))
		return false;

	if(!AssemblePath(DestDir, DestPrefix, DestName, DstPath, ARRAY_COUNT(DstPath), NULL))
		return false;

	return copyfile(SrcPath, DstPath, NULL, COPYFILE_ALL) == 0;
}

static PLATFORM_DELETE_FILE(MacOSDeleteFile){
	char Path[MAX_PATH_LENGTH];

	if(!AssemblePath(Info->Directory, Info->Prefix, Info->Name, Path, ARRAY_COUNT(Path), NULL))
		return false;

	return remove(Path) == 0;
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

		DEBUG_NSLOG(@"%s: %@", MsgTypeStr[Type], MsgStr);

		if(ErrorMessageBox){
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

	if(nanosleep(&TimeSpec, 0) == -1)
		Interrupted = true;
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

static PLATFORM_SWITCH_RENDERER(MacOSSwitchRenderer){
	UNUSED(Renderer);
	UNUSED(NewRendererName);

	return false;
}

// Custom view

@interface RenderView : NSView{
	@public struct render_interface* Renderer;
}
@end

@implementation RenderView : NSView
- (id)initWithWindow:(NSWindow*)Window andRenderer:(struct render_interface*)InRenderer {
	NSRect WindowContentRect = [[Window contentView] frame];

	self = [super initWithFrame:WindowContentRect];

	if(self){
		self->Renderer = InRenderer;
		Window.contentView = self;
	}

	return self;
}

- (void)drawRect:(NSRect)dirtyRect {
	UNUSED(dirtyRect);
	u32 Width;
	u32 Height;

	Renderer->Resolution(Renderer, &Width, &Height);

	if(Width > 0 && Height > 0)
		Renderer->Present(Renderer);
}
@end

// Windowing

@interface MacOSWindow : NSWindow<NSWindowDelegate>{
	@public struct application_interface* Application;
	@public struct render_interface*      Renderer;
}
@end

@implementation MacOSWindow : NSWindow

- (id)initWithApp:(struct application_interface*)App width:(u32)Width height:(u32)Height {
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
	}

	self->Application = App;
	self.delegate = self;

	return self;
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
				Input->Keys[Key_LeftShift] = (ModFlags & 0x2) != 0;
				break;
			case Key_RightShift:
				Input->Keys[Key_RightShift] = (ModFlags & 0x4) != 0;
				break;
			case Key_LeftControl:
				Input->Keys[Key_LeftControl] = (ModFlags & 0x1) != 0;
				break;
			case Key_RightControl:
				Input->Keys[Key_RightControl] = (ModFlags & (1 << 13)) != 0;
				break;
			case Key_LeftAlt:
				Input->Keys[Key_LeftAlt] = (ModFlags & (1 << 5)) != 0;
				break;
			case Key_RightAlt:
				Input->Keys[Key_RightAlt] = (ModFlags & (1 << 6)) != 0;
				break;
			case Key_LeftCommand:
				Input->Keys[Key_LeftCommand] = (ModFlags & (1 << 3)) != 0;
				break;
			case Key_RightCommand:
				Input->Keys[Key_RightCommand] = (ModFlags & (1 << 4)) != 0;
				break;
			case Key_CapsLock:
				// NOTE: CapsLock works like a toggle key here
				Input->Keys[Key_CapsLock] = (ModFlags & (1 << 16)) != 0;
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

static MacOSWindow* MacOSCreateMainWindow(struct string Title, u32 Width, u32 Height, b32 Maximize, b32 AlwaysOnTop, struct application_interface* App, struct render_interface* Renderer){
	@autoreleasepool{
		DEBUG_NSLOG(@"Creating window - Title: '%.*s', Dimensions: %ix%i", EXPAND_STRING(Title), Width, Height);

		MacOSWindow* Window = [[MacOSWindow alloc] initWithApp:App width:Width height:Height];

		[Window cascadeTopLeftFromPoint:NSMakePoint(20, 20)];
		[Window setTitle:[[NSString alloc] initWithBytes:Title.Data length:Title.Length encoding:NSUTF8StringEncoding]];
		[NSApp activateIgnoringOtherApps:YES]; // Cause window to appear in foreground
		[Window makeKeyAndOrderFront:nil];
		[Window setCollectionBehavior:NSWindowCollectionBehaviorFullScreenPrimary]; // Enable full screen button

		if(AlwaysOnTop)
			[Window setLevel:NSFloatingWindowLevel];

		if(Maximize)
			[Window setFrame:[[NSScreen mainScreen] visibleFrame] display:YES];

		if(Renderer)
			Window.contentView = [[RenderView alloc] initWithWindow:Window andRenderer:Renderer];

		// Catching case when user quits app by right-clicking the dock icon
		[[NSAppleEventManager sharedAppleEventManager] setEventHandler:Window
													   andSelector:@selector(handleQuitEvent:withReplyEvent:)
													   forEventClass:kCoreEventClass
													   andEventID:kAEQuitApplication];

		return Window;
	}
}

static void MacOSDestroyWindow(NSWindow* Window){
	@autoreleasepool{
		[Window close];
	}
}

/*
 * Initialization
 */

static b32 InitializeMacOSPlatformLayer(){
	// Initialize platform interface

	@autoreleasepool{
		NSProcessInfo* ProcessInfo = [NSProcessInfo processInfo];

		MacOSPlatform.ProcessorCount = ProcessInfo.activeProcessorCount;
		MacOSPlatform.PhysicalMemory = ProcessInfo.physicalMemory;
	}

	MacOSPlatform.PageSize          = getpagesize();
	MacOSPlatform.ReserveMemory     = MacOSReserveMemory;
	MacOSPlatform.CommitMemory      = MacOSCommitMemory;
	MacOSPlatform.DecommitMemory    = MacOSDecommitMemory;
	MacOSPlatform.FreeMemory        = MacOSFreeMemory;
	MacOSPlatform.CreateDirectory   = MacOSCreateDirectory;
	MacOSPlatform.FindFile          = MacOSFindFile;
	MacOSPlatform.FindMatchingFiles = MacOSFindMatchingFiles;
	MacOSPlatform.RealPath          = MacOSRealPath;
	MacOSPlatform.OpenFile          = MacOSOpenFile;
	MacOSPlatform.CloseFile         = MacOSCloseFile;
	MacOSPlatform.ReadFile          = MacOSReadFile;
	MacOSPlatform.WriteFile         = MacOSWriteFile;
	MacOSPlatform.FilePos           = MacOSFilePos;
	MacOSPlatform.SetFilePos        = MacOSSetFilePos;
	MacOSPlatform.CopyFile          = MacOSCopyFile;
	MacOSPlatform.DeleteFile        = MacOSDeleteFile;
	MacOSPlatform.Nanoseconds       = MacOSNanoseconds;
	MacOSPlatform.ConsoleMessage    = MacOSConsoleMessage;
	MacOSPlatform.UserMessage       = MacOSUserMessage;
	MacOSPlatform.Sleep             = MacOSSleep;
	MacOSPlatform.GetLocalTime      = MacOSGetLocalTime;
	MacOSPlatform.CreateThread      = MacOSCreateThread;
	MacOSPlatform.CreateMutex       = MacOSCreateMutex;
	MacOSPlatform.DestroyMutex      = MacOSDestroyMutex;
	MacOSPlatform.LockMutex         = MacOSLockMutex;
	MacOSPlatform.UnlockMutex       = MacOSUnlockMutex;
	MacOSPlatform.SwitchRenderer    = MacOSSwitchRenderer;

	// Initialize directories

	@autoreleasepool{
		// Initialize data and current working directory

		struct string ResourcesDir = StringFromCString([[[NSBundle mainBundle] resourcePath] UTF8String]);

		if(ResourcesDir.Length >= ARRAY_COUNT(BaseDirectoryBuffer) - 2)
			return false;

		CopyMemory(BaseDirectoryBuffer, ResourcesDir.Data, ResourcesDir.Length);
		BaseDirectory = StringFromCString(BaseDirectoryBuffer);

		if(BaseDirectory.Data[BaseDirectory.Length - 1] != '/')
			BaseDirectoryBuffer[BaseDirectory.Length++] = '/';

		NSString* ApplicationSupportNSString = [NSSearchPathForDirectoriesInDomains(NSApplicationSupportDirectory, NSUserDomainMask, YES) lastObject];
		struct string ApplicationSupportDir = StringFromCString([ApplicationSupportNSString UTF8String]);

		if(ApplicationSupportDir.Length >= ARRAY_COUNT(UserDirectoryBuffer) - 1)
			return false;

		CopyMemory(UserDirectoryBuffer, ApplicationSupportDir.Data, ApplicationSupportDir.Length);
		UserDirectory = StringFromCString(UserDirectoryBuffer);

		if(UserDirectory.Data[UserDirectory.Length - 1] != '/')
			UserDirectoryBuffer[UserDirectory.Length++] = '/';

		CopyMemory(SaveDirectoryBuffer, UserDirectoryBuffer, ARRAY_COUNT(UserDirectoryBuffer));
		SaveDirectory = StringFromCString(SaveDirectoryBuffer);

		NSString* TempDirNSString = NSTemporaryDirectory();
		struct string TempDir = StringFromCString([TempDirNSString UTF8String]);

		if(TempDir.Length >= ARRAY_COUNT(UserDirectoryBuffer) - 1)
			return false;

		CopyMemory(TempDirectoryBuffer, TempDir.Data, TempDir.Length);
		TempDirectory = StringFromCString(TempDirectoryBuffer);

		if(TempDirectory.Data[TempDirectory.Length - 1] != '/')
			TempDirectoryBuffer[TempDirectory.Length++] = '/';

		if(!getcwd(CurrDirectoryBuffer, ARRAY_COUNT(CurrDirectoryBuffer) - 1))
			return false;

		CurrDirectory = StringFromCString(CurrDirectoryBuffer);

		if(CurrDirectory.Data[CurrDirectory.Length - 1] != '/')
			CurrDirectoryBuffer[CurrDirectory.Length++] = '/';

		DEBUG_NSLOG(@"Base directory: %.*s", EXPAND_STRING(BaseDirectory));
		DEBUG_NSLOG(@"User directory: %.*s", EXPAND_STRING(UserDirectory));
		DEBUG_NSLOG(@"Save directory: %.*s", EXPAND_STRING(SaveDirectory));
		DEBUG_NSLOG(@"Temp directory: %.*s", EXPAND_STRING(TempDirectory));
		DEBUG_NSLOG(@"Curr directory: %.*s", EXPAND_STRING(CurrDirectory));
	}

	return true;
}

struct module_info{
	struct string Name;
	u64           LastModified;
	void*         Handle;
};

#ifndef STATIC_BUILD
static b32 ReloadModule(struct module_info* Module){
	@autoreleasepool{
		b32 Result = false;
		u8 ModulePathBufferData[MAX_PATH_LENGTH];
		struct string_buffer ModulePathBuffer = STR_BUFFER(ModulePathBufferData);
		struct platform_file_info FileInfo;
		struct string ModulePath = ConcatenatePaths(StringFromCString([[[NSBundle mainBundle] builtInPlugInsPath] UTF8String]), STR("Modules"), &ModulePathBuffer);

		ModulePath = ConcatenatePaths(ModulePath, Module->Name, &ModulePathBuffer);

		if(MacOSFindFile(PlatformDirectory_None, ModulePath, &FileInfo)){
			if(Module->LastModified != FileInfo.LastModified || !Module->Handle){
				u8 TempFileNameBufferData[64];
				struct string_buffer TempFileNameBuffer = STR_BUFFER(TempFileNameBufferData);
				struct string TempFileNameBase = U64ToString(MacOSNanoseconds(), 10, &TempFileNameBuffer);
				struct string TempFileName = ConcatenateStrings(TempFileNameBase, STR(".dylib"), &TempFileNameBuffer);
				struct string DestPath = STR("Lel/TmpModules/");

				if(MacOSCreateDirectory(PlatformDirectory_Temp, DestPath) && MacOSCopyFile(&FileInfo, PlatformDirectory_Temp, DestPath, TempFileName)){
					// NOTE: We don't actually call dlclose(Module->Handle) because there might still be active pointers to strings or functions

					char ModulePath[MAX_PATH_LENGTH];

					if(AssemblePath(PlatformDirectory_Temp, DestPath, TempFileName, ModulePath, ARRAY_COUNT(ModulePath), NULL)){
					//if(AssemblePath(PlatformDirectory_None, FileInfo.Prefix, FileInfo.Name, ModulePath, ARRAY_COUNT(ModulePath), NULL)){
						Module->Handle = dlopen(ModulePath, RTLD_LAZY);
						DEBUG_NSLOG(@"Loaded module %.*s (%p) - error: %s", EXPAND_STRING(Module->Name), Module->Handle, dlerror());
						Module->LastModified = FileInfo.LastModified;
						Result = Module->Handle != NULL;
					}
				}else{
					DEBUG_NSLOG(@"Failed to copy module file to temporary location (%.*s -> %.*s)", EXPAND_STRING(FileInfo.Name), EXPAND_STRING(TempFileName));
				}
			}
		}else{
			DEBUG_NSLOG(@"Unable to find module '%.*s' at %.*s", EXPAND_STRING(FileNameWithoutExtension(Module->Name)), EXPAND_STRING(ModulePath));
		}

		return Result;
	}
}
#endif

#ifdef STATIC_BUILD
void InitializeApplicationInterface(struct application_interface* Interface);
#endif

static void ReloadAppModule(struct module_info* Module, struct application_interface* Interface){
#ifndef STATIC_BUILD
	if(ReloadModule(Module)){
		initialize_application_interface* InitInterface = (initialize_application_interface*)dlsym(Module->Handle, "InitializeApplicationInterface");

		if(!InitInterface)
			MacOSUserMessage(PlatformMessage_FatalError, STR("InitializeApplicationInterface not found in app module"));

		InitInterface(Interface);
	}
#else
	UNUSED(Module);
	InitializeApplicationInterface(Interface);
#endif
}

#ifdef STATIC_BUILD
void InitializeRenderInterface(struct render_interface* Renderer);
#endif

static void ReloadRenderModule(struct module_info* Module, struct render_interface* Renderer){
#ifndef STATIC_BUILD
	if(ReloadModule(Module)){
		initialize_render_interface* InitInterface = (initialize_render_interface*)dlsym(Module->Handle, "InitializeRenderInterface");

		if(!InitInterface)
			MacOSUserMessage(PlatformMessage_FatalError, STR("InitializeRenderInterface not found in app module"));

		InitInterface(Renderer);
	}
#else
	UNUSED(Module);
	InitializeRenderInterface(Interface);
#endif
}

static PLATFORM_FILE_INFO_CALLBACK(CleanModulesCallback){
	UNUSED(UserData);
	MacOSDeleteFile(FileInfo);

	return true;
}

// Entry point

static void SignalHandler(int Signal){
	UNUSED(Signal);
	Interrupted = true;
}

int main(int argc, char** argv){
	if(!InitializeMacOSPlatformLayer()){
		MacOSUserMessage(PlatformMessage_FatalError, STR("Failed to initialize application"));

		return 1;
	}

	struct app_platform_info PlatformInfo = {&MacOSPlatform, (u32)argc, argv, 1, {STR("lelgfx")}};
	struct app_startup_info StartupInfo = {.WindowWidth = 800, .WindowHeight = 600, .MaximizeWindow = false};
	struct application_interface App = {0};
	struct module_info AppModule = {.Name = STR("app.dylib")};

	ReloadAppModule(&AppModule, &App);

	b32 AppStartedUp = App.Startup(&App, &PlatformInfo, &StartupInfo);

	ErrorMessageBox = StartupInfo.AppType == App_GUI;

	if(!AppStartedUp)
		MacOSUserMessage(PlatformMessage_FatalError, STR("Failed to initialize app"));

	if(StartupInfo.AppType == App_GUI){
		signal(SIGINT, SignalHandler);
		signal(SIGTERM, SignalHandler);

		struct input_state Input = {0};
		struct render_interface Renderer = {0};
		struct module_info RenderModule = {.Name = STR("render_lelgfx.dylib")};
		NSWindow* MainWindow = MacOSCreateMainWindow(StartupInfo.WindowTitle, StartupInfo.WindowWidth, StartupInfo.WindowHeight, StartupInfo.MaximizeWindow, DEBUG, &App, &Renderer);

		ReloadRenderModule(&RenderModule, &Renderer);

		if(!Renderer.Startup(&Renderer, (__bridge void*)MainWindow, &MacOSPlatform)){
			MacOSUserMessage(PlatformMessage_FatalError, STR("Failed to initialize renderer"));

			return 1;
		}

		while(App.State == AppState_Running){
#ifndef STATIC_BUILD
			ReloadAppModule(&AppModule, &App);
			ReloadRenderModule(&RenderModule, &Renderer);
#endif

			@autoreleasepool{
				NSEvent* Event;

				while((Event = [NSApp nextEventMatchingMask:NSEventMaskAny untilDate:nil inMode:NSDefaultRunLoopMode dequeue:YES])){
					[NSApp sendEvent:Event];

					ProcessEvent(Event, &Input);
				}
			}

			b32 Render = Renderer.BeginFrame(&Renderer);

			if(Interrupted){
				DEBUG_NSLOG(@"Interrupted");
				App.State = AppState_ExitRequested;
				Interrupted = false;
			}

			App.UpdateAndRender(&App, &Input, Render ? &Renderer : NULL);

			Input.CharCount = 0;

			if(Render){
				Renderer.Present(&Renderer);
				Renderer.EndFrame(&Renderer);
			}
		}

		Renderer.Shutdown(&Renderer);
		MacOSDestroyWindow(MainWindow);
		MainWindow = nil;
	}

	App.Shutdown(&App);
	MacOSFindMatchingFiles(PlatformDirectory_Temp, STR("Lel/TmpModules/"), STR("*.dylib"), CleanModulesCallback, NULL);
}

#ifdef STATIC_BUILD
#include "lel/build.c"
#else
#include "lel/string.c"
#include "lel/platform.c"
#endif
