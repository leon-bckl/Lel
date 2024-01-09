#ifndef LEL_PLATFORM_INCLUDED
#define LEL_PLATFORM_INCLUDED

#include "global.h"

BEGIN_API

struct string_buffer;
struct render_interface;

/*
 * Platform interface
 */

#define PLATFORM_COMMIT_MEMORY(name) b32 CALL name(void* Memory, usize Size)
typedef PLATFORM_COMMIT_MEMORY(platform_commit_memory);

#define PLATFORM_DECOMMIT_MEMORY(name) void CALL name(void* Memory, usize Size)
typedef PLATFORM_DECOMMIT_MEMORY(platform_decommit_memory);

ENUM(platform_console_out, u32){
	PlatformConsole_Stdout,
	PlatformConsole_Stderr
};

#define PLATFORM_CONSOLE_MESSAGE(name) void CALL name(enum_platform_console_out Type, struct string Message)
typedef PLATFORM_CONSOLE_MESSAGE(platform_console_message);

ENUM(platform_message_type, u32){
	PlatformMessage_Info,
	PlatformMessage_Warning,
	PlatformMessage_Error,
	PlatformMessage_FatalError /* Platform layer will terminate the application if it receives a message of this type */
};

#define PLATFORM_USER_MESSAGE(name) void CALL name(enum_platform_message_type Type, struct string Message)
typedef PLATFORM_USER_MESSAGE(platform_user_message);

#define PLATFORM_SLEEP(name) void CALL name(u32 Milliseconds)
typedef PLATFORM_SLEEP(platform_sleep);

#define PLATFORM_NANOSECONDS(name) u64 CALL name(void)
typedef PLATFORM_NANOSECONDS(platform_nanoseconds);

struct platform_date_time{
	u16 DayOfWeek; /* Sunday = 0 */
	u16 Year;
	u16 Month;
	u16 Day;
	u16 Hour;
	u16 Minute;
	u16 Second;
	u16 Millisecond;
};

#define PLATFORM_GET_TIME(name) void CALL name(struct platform_date_time* DateTime)
typedef PLATFORM_GET_TIME(platform_get_time);


ENUM(platform_dir_prefix, u32){
	PlatformDirPrefix_Curr, /* Current working directory */
	PlatformDirPrefix_Base, /* Usually the directory of the main executable. Should be considered read-only */
	PlatformDirPrefix_User, /* e.g. AppData/Local on Windows or Library/Application Support on macOS */
	PlatformDirPrefix_Save, /* %USERPROFILE%/Saved Games on Windows. For other platforms probably a subdirectory of User */
	PlatformDirPrefix_Temp, /* A location where to put temporary files */
	PlatformDirPrefix_None  /* No directory prefix. Used for platform specific full paths (e.g. C:\... or /usr/... */
};

#define PLATFORM_CREATE_DIRECTORY(name) b32 CALL name(enum_platform_dir_prefix Prefix, struct string Path)
typedef PLATFORM_CREATE_DIRECTORY(platform_create_directory);

ENUM(platform_file_info_flags, u32){
	FileInfo_Directory = 0x1
};

struct platform_file_info{
	enum_platform_dir_prefix Prefix;
	u32                      Flags;
	struct string            Path;
	u64                      Size;
	u64                      LastModified; /* The actual value doesn't matter, only that it changes when the file is modified */
};

#define PLATFORM_FIND_FILE(name) b32 CALL name(enum_platform_dir_prefix Prefix, struct string Path, struct platform_file_info* Out)
typedef PLATFORM_FIND_FILE(platform_find_file);

#define PLATFORM_FILE_INFO_CALLBACK(name) b32 CALL name(const struct platform_file_info* FileInfo, void* UserData)
typedef PLATFORM_FILE_INFO_CALLBACK(platform_file_info_callback);

#define PLATFORM_FIND_MATCHING_FILES(name) void CALL name(enum_platform_dir_prefix Prefix, struct string Path, struct string Pattern, platform_file_info_callback Callback, void* UserData)
typedef PLATFORM_FIND_MATCHING_FILES(platform_find_matching_files);

#define PLATFORM_REAL_PATH(name) struct string CALL name(enum_platform_dir_prefix Prefix, struct string Path, struct string_buffer* Buffer)
typedef PLATFORM_REAL_PATH(platform_real_path);

ENUM(platform_file_open_mode, u32){
	PlatformFile_Read,
	PlatformFile_WriteTruncate,
	PlatformFile_WriteAppend
};

struct platform_file_handle{
	void* PlatformHandle;
	b32   IsValid;
};

#define PLATFORM_OPEN_FILE(name) struct platform_file_handle CALL name(enum_platform_dir_prefix Prefix, struct string Path, enum_platform_file_open_mode Mode)
typedef PLATFORM_OPEN_FILE(platform_open_file);

#define PLATFORM_CLOSE_FILE(name) void CALL name(struct platform_file_handle* File)
typedef PLATFORM_CLOSE_FILE(platform_close_file);

#define PLATFORM_READ_FILE(name) b32 CALL name(struct platform_file_handle* File, void* Buffer, u64 Size)
typedef PLATFORM_READ_FILE(platform_read_file);

#define PLATFORM_WRITE_FILE(name) b32 CALL name(struct platform_file_handle* File, const void* Data, u64 Size)
typedef PLATFORM_WRITE_FILE(platform_write_file);

#define PLATFORM_FILE_POS(name) u64 CALL name(struct platform_file_handle* File)
typedef PLATFORM_FILE_POS(platform_file_pos);

#define PLATFORM_SET_FILE_POS(name) b32 CALL name(struct platform_file_handle* File, u64 Pos)
typedef PLATFORM_SET_FILE_POS(platform_set_file_pos);

#define PLATFORM_COPY_FILE(name) b32 CALL name(enum_platform_dir_prefix SrcPrefix, struct string SrcPath, enum_platform_dir_prefix DstPrefix, struct string DstPath)
typedef PLATFORM_COPY_FILE(platform_copy_file);

#define PLATFORM_DELETE_FILE(name) b32 CALL name(enum_platform_dir_prefix Prefix, struct string Path) /* Must also be able to delete empty directories */
typedef PLATFORM_DELETE_FILE(platform_delete_file);

#define PLATFORM_QUERY_INTERFACE(name) void* CALL name(u64 Id)
typedef PLATFORM_QUERY_INTERFACE(platform_query_interface);

struct platform_interface{
	u32                           ProcessorCount;
	u64                           PhysicalMemory;
	usize                         PageSize;
	platform_commit_memory*       CommitMemory;
	platform_decommit_memory*     DecommitMemory;
	platform_nanoseconds*         Nanoseconds;
	platform_get_time*            GetLocalTime;
	platform_sleep*               Sleep;
	platform_console_message*     ConsoleMessage;
	platform_user_message*        UserMessage;
	platform_create_directory*    CreateDirectory;
	platform_find_file*           FindFile;
	platform_find_matching_files* FindMatchingFiles;
	platform_real_path*           RealPath;
	platform_open_file*           OpenFile;
	platform_close_file*          CloseFile;
	platform_read_file*           ReadFile;
	platform_write_file*          WriteFile;
	platform_file_pos*            FilePos;
	platform_set_file_pos*        SetFilePos;
	platform_copy_file*           CopyFile;
	platform_delete_file*         DeleteFile;
	platform_query_interface*     QueryInterface;
};

/*
 * Helper functions
 */

API b32 CALL PlatformIsAbsolutePath(struct string Path);
API b32 CALL PlatformIsSafeRelativePath(struct string Path); /* Returns false if the path contains enough '..' to navigate back into the parent directory */
API b32 CALL PlatformDeleteFileOrDirectory(const struct platform_interface* Platform,
                                           enum_platform_dir_prefix Prefix,
                                           struct string Path);
/* If DstPath ends with a path separator, the file or directory at SrcPath will be copied into the destination. Otherwise it will be renamed */
API b32 CALL PlatformCopyFileOrDirectory(const struct platform_interface* Platform,
                                         enum_platform_dir_prefix SrcPrefix,
                                         struct string SrcPath,
                                         enum_platform_dir_prefix DstPrefix,
                                         struct string DstPath);

/*
 * PlatformConfig allows basic platform layer options to be controlled by the command line and a config file.
 * The platform layer should call PlatformInitConfig right after it has initialized the platform interface.
 * All settings should be considered suggestions as the platform implementation is free to ignore them.
 * Only values found in the file are updated. The others are left untouched so defaults can be specified.
 */

struct platform_config{
	b32           ConsoleLog;
	usize         MaxMemory; /* 0 means no limit */
	struct string App;
	struct string Renderer;
	u8            AppNameBuffer[64];
	u8            RendererNameBuffer[64];
};

/*
 * Config is initialized with the values read from a file or the command line.
 * Command line arguments override values read from the file. Platform specific arguments are removed from argv.
 * ConfigFile is optional and must be NULL if not used. It lets the platform layer chose a specific file to read from.
 * If it is not set or doesn't exist a file called 'platform.cfg' in the executable directory is used.
 * This means at least PlatformDirPrefix_Base must be usable when the function is called.
 */
API void CALL PlatformInitConfig(const struct platform_interface* Platform,
                                 struct platform_config* Config,
                                 int* argc,
                                 char*** argv,
                                 const struct platform_file_info* ConfigFile);

END_API

#endif /* LEL_PLATFORM_INCLUDED */
