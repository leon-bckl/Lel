#import "../input.h"
#import "../memory.h"
#import "../render.h"
#import "../string.h"
#import "../platform.h"
#import "../application.h"

#import <time.h>
#import <dlfcn.h>
#import <unistd.h>
#import <dirent.h>
#import <signal.h>
#import <fnmatch.h>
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

static b32                       ExitRequested;
static volatile sig_atomic_t     Interrupted;

static b32                       ErrorMessageBox = true;
static b32                       AllowHotReload = true;

// Helpers

#if DEBUG || defined(DEBUG_OUTPUT)
	#define DEBUG_NSLOG(...) NSLog(__VA_ARGS__)
#else
	#define DEBUG_NSLOG(...)
#endif

static b8 AssemblePath(platform_directory Directory, struct string Prefix, struct string FileName, char* Buffer, mem_size BufferSize, mem_size* OutPrefixOffset){
	struct string BasePath;

	switch(Directory){
	case PlatformDirectory_None:
		BasePath = STR_LIT("");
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
	}

	if(BufferSize <= BasePath.Length + Prefix.Length + FileName.Length + 2){
		DEBUG_NSLOG(@"AssemblePath: Buffer not large enough");
		return false;
	}

	if(OutPrefixOffset)
		*OutPrefixOffset = BasePath.Length;

	CopyMemory(Buffer, BasePath.Data, BasePath.Length);
	CopyMemory(Buffer + BasePath.Length, Prefix.Data, Prefix.Length);

	struct string Path = MakeString(Buffer, BasePath.Length + Prefix.Length);

	if((Path.Length == 0 || Path.Data[Path.Length - 1] != '/') && (FileName.Length == 0 || FileName.Data[FileName.Length - 1] != '/')){
		Buffer[Path.Length] = '/';
		++Path.Length;
	}

	CopyMemory(Buffer + Path.Length, FileName.Data, FileName.Length);
	Path.Length += FileName.Length;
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

	if(!AssemblePath(Parent, RelativePath, STR_LIT(""), Path, ARRAY_COUNT(Path), NULL))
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
	FileInfo.Name = STR_LIT("");

	if(!PlatformPathIsAccessible(&FileInfo) || !AssemblePath(Directory, STR_LIT(""), RelativePath, Path, ARRAY_COUNT(Path), NULL))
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

	mem_size PrefixOffset;

	if(!PlatformPathIsAccessible(&FileInfo) || !AssemblePath(Directory, Prefix, PathWithoutFileName(Pattern), TempPath, ARRAY_COUNT(TempPath), &PrefixOffset))
		return;

	mem_size DirPathLen = CStringLength(TempPath);

	struct string FileNamePattern = FileNameFromPath(Pattern);
	char          PatternBuffer[128];

	if(FileNamePattern.Length >= ARRAY_COUNT(PatternBuffer) - 1)
		return;

	CopyMemory(PatternBuffer, FileNamePattern.Data, FileNamePattern.Length);
	PatternBuffer[FileNamePattern.Length] = '\0';

	DIR* Dir = opendir(TempPath);

	if(!Dir)
		return;

	FileInfo.Prefix = MakeString(TempPath + PrefixOffset, DirPathLen - PrefixOffset - PathWithoutFileName(Pattern).Length);

	for(struct dirent* Entry = readdir(Dir); Entry; Entry = readdir(Dir)){
		if((Entry->d_name[0] == '.' && Entry->d_name[1] == '\0') || (Entry->d_name[0] == '.' && Entry->d_name[1] == '.' && Entry->d_name[2] == '\0'))
			continue;

		if(fnmatch(PatternBuffer, Entry->d_name, FNM_CASEFOLD) != 0)
			continue;

		TempPath[DirPathLen] = '\0';

		struct string EntryName = C_STR(Entry->d_name);

		if(DirPathLen + EntryName.Length >= ARRAY_COUNT(TempPath))
			continue;

		CopyMemory(TempPath + DirPathLen, EntryName.Data, EntryName.Length);
		TempPath[DirPathLen + EntryName.Length] = '\0';

		struct stat sb;

		if(stat(TempPath, &sb) != 0)
			continue;

		FileInfo.Directory = Directory;
		FileInfo.Name = C_STR(Entry->d_name);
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

	if(!AssemblePath(FileInfo->Directory, FileInfo->Prefix, FileInfo->Name, TempPath, sizeof(TempPath), NULL))
		return false;

	char* RealPath = realpath(TempPath, NULL);

	if(!RealPath)
		return false;

	mem_size Len = CStringLength(RealPath);

	if(Len > MAX_PATH_LENGTH){
		free(RealPath);

		return false;
	}

	*Size = Len;
	CopyMemory(Buffer, RealPath, Len);
	free(RealPath);

	return true;
}

static PLATFORM_OPEN_FILE(MacOSOpenFile){
	char Path[MAX_PATH_LENGTH];

	Out->IsValid = false;

	if(!PlatformPathIsAccessible(Info))
		return;

	if(AssemblePath(Info->Directory, Info->Prefix, Info->Name, Path, ARRAY_COUNT(Path), NULL)){
		int Flags = Mode == PlatformFile_Read ? O_RDONLY : (O_WRONLY | O_CREAT);

		if(Mode == PlatformFile_WriteTruncate)
			Flags |= O_TRUNC;

		int FileHandle = open(Path, Flags, S_IRWXU | S_IRWXG | S_IROTH | S_IXOTH);

		if(FileHandle >= 0){
			Out->IsValid = true;
			Out->Handle = (void*)(int_ptr)FileHandle;

			if(Mode == PlatformFile_WriteAppend){
				lseek(FileHandle, 0, SEEK_END);
			}else if(Mode == PlatformFile_Read){
				struct stat sb;

				if(fstat(FileHandle, &sb) == 0){
					Info->Size = sb.st_size;
				}else{
					close(FileHandle);
					Out->IsValid = false;
					Out->Handle = NULL;
				}
			}
		}
	}
}

static PLATFORM_CLOSE_FILE(MacOSCloseFile){
	if(File->IsValid){
		close(*(int*)&File->Handle);
		File->IsValid = false;
		File->Handle = NULL;
	}
}

static PLATFORM_READ_FILE(MacOSReadFile){
	return read((int)(int_ptr)File->Handle, Buffer, Size) == (ssize_t)Size;
}

static PLATFORM_WRITE_FILE(MacOSWriteFile){
	return write((int)(int_ptr)File->Handle, Data, Size) == (ssize_t)Size;
}

static PLATFORM_FILE_POS(MacOSFilePos){
	return lseek((int)(int_ptr)File->Handle, 0, SEEK_CUR);
}

static PLATFORM_SET_FILE_POS(MacOSSetFilePos){
	return lseek((int)(int_ptr)File->Handle, Pos, SEEK_SET) >= 0;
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

static PLATFORM_USER_MESSAGE(MacOSUserMessage){
	@autoreleasepool{
		NSString* MsgTypeStr[] = {
			@"Info",
			@"Warning",
			@"Error",
			@"Fatal Error"
		};
		NSString* MsgStr = [[NSString alloc] initWithBytes:Msg.Data length:Msg.Length encoding:NSUTF8StringEncoding];

		DEBUG_NSLOG(@"%@: %@", MsgTypeStr[Type], MsgStr);

		if(ErrorMessageBox){
			NSAlert* Alert = [NSAlert new];

			switch(Type){
			case PlatformUserMessage_Warning:
				Alert.alertStyle = NSAlertStyleWarning;
				break;
			case PlatformUserMessage_Error:
			case PlatformUserMessage_FatalError:
				Alert.alertStyle = NSAlertStyleCritical;
				break;
			default:
				Alert.alertStyle = NSAlertStyleInformational;
			}

			Alert.messageText = MsgTypeStr[Type];
			Alert.informativeText = MsgStr;
			[Alert addButtonWithTitle:@"OK"];
			[NSApp activateIgnoringOtherApps:YES];
			[Alert runModal];
		}
	}

	if(Type == PlatformUserMessage_FatalError)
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

// Custom view

@interface RenderView : NSView{
	@public struct renderer_data* Renderer;
}
@end

@implementation RenderView : NSView
- (id)initWithWindow:(NSWindow*)Window andRenderer:(struct renderer_data*)InRenderer {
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

	Renderer->Impl.Resolution(Renderer, &Width, &Height);

	if(Width > 0 && Height > 0)
		Renderer->Impl.Present(Renderer);
}
@end

// Windowing

@interface MacOSWindow : NSWindow<NSWindowDelegate>{
	@public struct application_data* Application;
	@public struct renderer_data*    Renderer;
}
@end

@implementation MacOSWindow : NSWindow

- (id)initWithApp:(struct application_data*)App width:(u32)Width height:(u32)Height {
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

	ExitRequested = true;

	return false;
}

- (void)handleQuitEvent:(NSAppleEventDescriptor*)event withReplyEvent:(NSAppleEventDescriptor*)replyEvent {
	UNUSED(event);
	UNUSED(replyEvent);

	ExitRequested = true;
}

// It is necessary to implement this function to avoid getting a system sound when a key is pressed
- (void)keyDown:(NSEvent*)event {
	UNUSED(event);
}
@end

/*
 * Input processing
 */

static const keyboard_key KeyCodeMap[] = { // Mapping between carbon key codes and keyboard_key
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

				u32 CodePoint = CodePointFromUtf8(Chars);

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
			keyboard_key Key = KeyCodeMap[[Event keyCode]];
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
			Input->VerticalScroll = (float)[Event scrollingDeltaY] * 0.1f; // From glfw. The multiplication with 0.1 gives somewhat consistent values
		else
			Input->VerticalScroll = (float)[Event scrollingDeltaY];

		break;
	case NSEventTypeMouseMoved:
		{
			static float PrevX = -1.0f;
			static float PrevY = -1.0f;

			NSPoint Location = [NSEvent mouseLocation];

			if(PrevX >= 0.0f){ // Prevent initial high relative movement
				Input->RelMouseX = Location.x - PrevX;
				Input->RelMouseY = Location.y - PrevY;
			}

			PrevX = Location.x;
			PrevY = Location.y;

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

static MacOSWindow* MacOSCreateMainWindow(struct string Title, u32 Width, u32 Height, b8 Maximize, b8 AlwaysOnTop, struct application_data* App, struct renderer_data* Renderer){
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

static b8 InitializeMacOSPlatformLayer(){
	// Initialize platform interface

	MacOSPlatform.AllocationGranularity = getpagesize();
	MacOSPlatform.ReserveMemory         = MacOSReserveMemory;
	MacOSPlatform.CommitMemory          = MacOSCommitMemory;
	MacOSPlatform.DecommitMemory        = MacOSDecommitMemory;
	MacOSPlatform.FreeMemory            = MacOSFreeMemory;
	MacOSPlatform.CreateDirectory       = MacOSCreateDirectory;
	MacOSPlatform.FindFile              = MacOSFindFile;
	MacOSPlatform.FindMatchingFiles     = MacOSFindMatchingFiles;
	MacOSPlatform.RealPath              = MacOSRealPath;
	MacOSPlatform.OpenFile              = MacOSOpenFile;
	MacOSPlatform.CloseFile             = MacOSCloseFile;
	MacOSPlatform.ReadFile              = MacOSReadFile;
	MacOSPlatform.WriteFile             = MacOSWriteFile;
	MacOSPlatform.FilePos               = MacOSFilePos;
	MacOSPlatform.SetFilePos            = MacOSSetFilePos;
	MacOSPlatform.CopyFile              = MacOSCopyFile;
	MacOSPlatform.DeleteFile            = MacOSDeleteFile;
	MacOSPlatform.Nanoseconds           = MacOSNanoseconds;
	MacOSPlatform.UserMessage           = MacOSUserMessage;
	MacOSPlatform.Sleep                 = MacOSSleep;

	// Initialize directories

	@autoreleasepool{
		// Initialize data and current working directory

		struct string ResourcesDir = C_STR([[[[NSBundle mainBundle] resourceURL] path] UTF8String]);

		if(ResourcesDir.Length >= ARRAY_COUNT(BaseDirectoryBuffer) - 2)
			return false;

		CopyMemory(BaseDirectoryBuffer, ResourcesDir.Data, ResourcesDir.Length);
		BaseDirectory = C_STR(BaseDirectoryBuffer);

		if(BaseDirectory.Data[BaseDirectory.Length - 1] != '/')
			BaseDirectoryBuffer[BaseDirectory.Length++] = '/';

		NSString* ApplicationSupportNSString = [NSSearchPathForDirectoriesInDomains(NSApplicationSupportDirectory, NSUserDomainMask, YES) lastObject];
		struct string ApplicationSupportDir = C_STR([ApplicationSupportNSString UTF8String]);

		if(ApplicationSupportDir.Length >= ARRAY_COUNT(UserDirectoryBuffer) - 1)
			return false;

		CopyMemory(UserDirectoryBuffer, ApplicationSupportDir.Data, ApplicationSupportDir.Length);
		UserDirectory = C_STR(UserDirectoryBuffer);

		if(UserDirectory.Data[UserDirectory.Length - 1] != '/')
			UserDirectoryBuffer[UserDirectory.Length++] = '/';

		CopyMemory(SaveDirectoryBuffer, UserDirectoryBuffer, ARRAY_COUNT(UserDirectoryBuffer));
		SaveDirectory = C_STR(SaveDirectoryBuffer);

		NSString* TempDirNSString = NSTemporaryDirectory();
		struct string TempDir = C_STR([TempDirNSString UTF8String]);

		if(TempDir.Length >= ARRAY_COUNT(UserDirectoryBuffer) - 1)
			return false;

		CopyMemory(TempDirectoryBuffer, TempDir.Data, TempDir.Length);
		TempDirectory = C_STR(TempDirectoryBuffer);

		if(TempDirectory.Data[TempDirectory.Length - 1] != '/')
			TempDirectoryBuffer[TempDirectory.Length++] = '/';

		if(!getcwd(CurrDirectoryBuffer, ARRAY_COUNT(CurrDirectoryBuffer) - 1))
			return false;

		CurrDirectory = C_STR(CurrDirectoryBuffer);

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
static b8 ReloadModule(struct module_info* Module){
	b8 Result = false;
	struct platform_file_info FileInfo;
	char ModuleSearchPathBuffer[MAX_PATH_LENGTH] = "Modules/";
	struct string ModuleSearchPath = C_STR(ModuleSearchPathBuffer);

	CopyMemory(ModuleSearchPathBuffer + ModuleSearchPath.Length, Module->Name.Data, Module->Name.Length);
	ModuleSearchPath.Length += Module->Name.Length;

	if(MacOSFindFile(PlatformDirectory_Base, ModuleSearchPath, &FileInfo)){
		if(Module->LastModified != FileInfo.LastModified || !Module->Handle){
			char TempFileNameBuffer[64];
			struct string TempFileNameBase = U64ToString(MacOSNanoseconds(), TempFileNameBuffer);
			struct string TempFileName = ConcatenateStrings(TempFileNameBuffer, TempFileNameBase, STR_LIT(".so"));
			struct string DestPath = STR_LIT("Lel/TmpModules/");

			if(MacOSCreateDirectory(PlatformDirectory_Temp, DestPath) && MacOSCopyFile(&FileInfo, PlatformDirectory_Temp, DestPath, TempFileName)){
				// NOTE: We don't actually call dlclose(Module->Handle) because there might still be active pointers to strings or functions

				char ModulePath[MAX_PATH_LENGTH];

				//if(AssemblePath(PlatformDirectory_Temp, DestPath, TempFileName, ModulePath, ARRAY_COUNT(ModulePath), NULL)){
				if(AssemblePath(PlatformDirectory_Base, FileInfo.Prefix, FileInfo.Name, ModulePath, ARRAY_COUNT(ModulePath), NULL)){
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
		DEBUG_NSLOG(@"Unable to find module '%.*s'", EXPAND_STRING(Module->Name));
	}

	return Result;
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
			MacOSUserMessage(PlatformUserMessage_FatalError, STR_LIT("InitializeApplicationInterface not found in app module"));

		InitInterface(Interface);
	}
#else
	UNUSED(Module);
	InitializeApplicationInterface(Interface);
#endif
}

#ifdef STATIC_BUILD
void InitializeRenderInterface(struct render_interface* Interface);
#endif

static void ReloadRenderModule(struct module_info* Module, struct render_interface* Interface){
#ifndef STATIC_BUILD
	if(ReloadModule(Module)){
		initialize_render_interface* InitInterface = (initialize_render_interface*)dlsym(Module->Handle, "InitializeRenderInterface");

		if(!InitInterface)
			MacOSUserMessage(PlatformUserMessage_FatalError, STR_LIT("InitializeRenderInterface not found in app module"));

		InitInterface(Interface);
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
	signal(SIGINT, SignalHandler);
	signal(SIGTERM, SignalHandler);

	if(!InitializeMacOSPlatformLayer()){
		MacOSUserMessage(PlatformUserMessage_FatalError, STR_LIT("Failed to initialize application"));

		return 1;
	}

	struct app_platform_info     PlatformInfo = {&MacOSPlatform, (u32)argc, argv, 1, {STR_LIT("lelgfx")}};
	struct app_startup_info      StartupInfo = {.WindowWidth = 800, .WindowHeight = 600, .MaximizeWindow = false};
	struct application_interface AppInterface = {0};
	struct application_data      App = {0};
	struct module_info           AppModule = {.Name = STR_LIT("App.so")};

	ReloadAppModule(&AppModule, &AppInterface);

	if(!AppInterface.Startup(&App, &PlatformInfo, &StartupInfo))
		MacOSUserMessage(PlatformUserMessage_FatalError, STR_LIT("Failed to initialize app"));

	if(StartupInfo.AppType == App_GUI){
		struct renderer_data Renderer = {0};
		struct module_info   RenderModule = {.Name = STR_LIT("render_lelgfx.so")};
		NSWindow* MainWindow = MacOSCreateMainWindow(StartupInfo.AppDisplayName, StartupInfo.WindowWidth, StartupInfo.WindowHeight, StartupInfo.MaximizeWindow, DEBUG, &App, &Renderer);

		ReloadRenderModule(&RenderModule, &Renderer.Impl);

		if(!Renderer.Impl.Startup(&Renderer, (__bridge void*)MainWindow, &MacOSPlatform)){
			MacOSUserMessage(PlatformUserMessage_FatalError, STR_LIT("Failed to initialize renderer"));

			return 1;
		}

		while(!ExitRequested){
#ifndef STATIC_BUILD
			if(AllowHotReload){
				ReloadAppModule(&AppModule, &AppInterface);
				ReloadRenderModule(&RenderModule, &Renderer.Impl);
			}
#endif

			@autoreleasepool{
				NSEvent* Event;

				while((Event = [NSApp nextEventMatchingMask:NSEventMaskAny untilDate:nil inMode:NSDefaultRunLoopMode dequeue:YES])){
					[NSApp sendEvent:Event];

					if(App.Input)
						ProcessEvent(Event, App.Input);
				}
			}

			Renderer.Impl.BeginFrame(&Renderer);

			if(Interrupted)
				ExitRequested = true;

			if(ExitRequested)
				App.State = AppState_ExitRequested;

			AppInterface.Update(&App, &Renderer);

			ExitRequested = App.State != AppState_Running;
			Interrupted = false;

			if(App.Input)
				App.Input->CharCount = 0;

			Renderer.Impl.Present(&Renderer);
			Renderer.Impl.EndFrame(&Renderer);
		}

		Renderer.Impl.Shutdown(&Renderer);
		AppInterface.Shutdown(&App);
		MacOSDestroyWindow(MainWindow);
		MainWindow = nil;
	}

	MacOSFindMatchingFiles(PlatformDirectory_Temp, STR_LIT("Lel/TmpModules/"), STR_LIT("*.so"), CleanModulesCallback, NULL);
}

#ifdef STATIC_BUILD
#include "../build.c"
#else
#include "../string.c"
#include "../platform.c"
#endif
