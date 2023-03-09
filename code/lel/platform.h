#ifndef LEL_PLATFORM_LAYER_INCLUDED
#define LEL_PLATFORM_LAYER_INCLUDED

#include "global.h"

BEGIN_API

struct string_buffer;
struct render_interface;

/*
 * Platform interface
 */

#define PLATFORM_RESERVE_MEMORY(name) void* CALL name(usize Size)
typedef PLATFORM_RESERVE_MEMORY(platform_reserve_memory);

#define PLATFORM_COMMIT_MEMORY(name) void CALL name(void* Ptr, usize Size)
typedef PLATFORM_COMMIT_MEMORY(platform_commit_memory);

#define PLATFORM_DECOMMIT_MEMORY(name) void CALL name(void* Ptr, usize Size)
typedef PLATFORM_DECOMMIT_MEMORY(platform_decommit_memory);

#define PLATFORM_FREE_MEMORY(name) void CALL name(void* Ptr, usize Size)
typedef PLATFORM_FREE_MEMORY(platform_free_memory);

ENUM(platform_dir_prefix, u32){
	PlatformDirPrefix_Curr, /* Current working directory */
	PlatformDirPrefix_Base, /* Usually the directory of the main executable */
	PlatformDirPrefix_User, /* e.g. AppData/Local on Windows or Library/Application Support on macOS */
	PlatformDirPrefix_Save, /* %USERPROFILE%/Saved Games on Windows. For other platforms probably a subdirectory of User */
	PlatformDirPrefix_Temp, /* A location where to put temporary files */
	PlatformDirPrefix_None  /* No directory prefix but instead a platform specific full path (e.g. C:\... or /usr/... */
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

#define PLATFORM_NANOSECONDS(name) u64 CALL name(void)
typedef PLATFORM_NANOSECONDS(platform_nanoseconds);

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

typedef void* platform_thread_handle;

#define PLATFORM_THREAD_PROC(name) void CALL name(void* Data)
typedef PLATFORM_THREAD_PROC(platform_thread_proc);

#define PLATFORM_CREATE_THREAD(name) b32 CALL name(platform_thread_handle* Handle, platform_thread_proc* Proc, void* Data)
typedef PLATFORM_CREATE_THREAD(platform_create_thread);

typedef void* platform_mutex_handle;

#define PLATFORM_CREATE_MUTEX(name) b32 CALL name(platform_mutex_handle* Handle)
typedef PLATFORM_CREATE_MUTEX(platform_create_mutex);

#define PLATFORM_DESTROY_MUTEX(name) void CALL name(platform_mutex_handle Mutex)
typedef PLATFORM_DESTROY_MUTEX(platform_destroy_mutex);

#define PLATFORM_LOCK_MUTEX(name) void CALL name(platform_mutex_handle Mutex)
typedef PLATFORM_LOCK_MUTEX(platform_lock_mutex);

#define PLATFORM_UNLOCK_MUTEX(name) void CALL name(platform_mutex_handle Mutex)
typedef PLATFORM_UNLOCK_MUTEX(platform_unlock_mutex);

#define PLATFORM_QUERY_INTERFACE(name) void* CALL name(u64 Id)
typedef PLATFORM_QUERY_INTERFACE(platform_query_interface);

struct platform_interface{
	usize                         PageSize;
	u64                           PhysicalMemory;
	u32                           ProcessorCount;
	platform_reserve_memory*      ReserveMemory;
	platform_commit_memory*       CommitMemory;
	platform_decommit_memory*     DecommitMemory;
	platform_free_memory*         FreeMemory;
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
	platform_nanoseconds*         Nanoseconds;
	platform_console_message*     ConsoleMessage;
	platform_user_message*        UserMessage;
	platform_sleep*               Sleep;
	platform_get_time*            GetLocalTime;
	platform_create_thread*       CreateThread;
	platform_create_mutex*        CreateMutex;
	platform_destroy_mutex*       DestroyMutex;
	platform_lock_mutex*          LockMutex;
	platform_unlock_mutex*        UnlockMutex;
	platform_query_interface*     QueryInterface;
};

/*
 * Helper functions
 */

API b32  CALL PlatformIsAbsolutePath(struct string Path);
API b32  CALL PlatformIsSafeRelativePath(struct string Path); /* Returns false if the path contains enough '..' to navigate back into the parent directory */
API b32  CALL PlatformDeleteFileOrDirectory(const struct platform_interface* Platform,
                                            enum_platform_dir_prefix Prefix,
                                            struct string Path);
/* If DstPath ends with a path separator, the file or directory at SrcPath will be copied into the destination. Otherwise it will be renamed */
API b32  CALL PlatformCopyFileOrDirectory(const struct platform_interface* Platform,
                                          enum_platform_dir_prefix SrcPrefix,
                                          struct string SrcPath,
                                          enum_platform_dir_prefix DstPrefix,
                                          struct string DstPath);

END_API

#endif /* LEL_PLATFORM_LAYER_INCLUDED */
