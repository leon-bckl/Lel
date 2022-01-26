#ifndef LEL_PLATFORM_LAYER_INCLUDED
#define LEL_PLATFORM_LAYER_INCLUDED

#include "global.h"

BEGIN_API

struct memory_arena;

/*
 * Basic platform functionality
 */

ENUM(platform_file_open_mode, u32){
	PlatformFile_Read,
	PlatformFile_WriteTruncate,
	PlatformFile_WriteAppend
};

ENUM(platform_directory, u32){
	PlatformDirectory_None, // No directory prefix, but instead a platform specific absolute path
	PlatformDirectory_Curr, // Current working directory
	PlatformDirectory_Base, // Usually the directory of the main executable
	PlatformDirectory_User, // e.g. AppData/Local on Windows or Library/Application Support on macOS
	PlatformDirectory_Save, // %USERPROFILE%/Saved Games on Windows. For other platforms probably a subdirectory of User
	PlatformDirectory_Temp  // A location where to put temporary files
};

struct platform_file_info{
	platform_directory Directory;
	b32                IsDirectory;
	struct string      Prefix;
	struct string      Name;
	u64                Size;
	u64                LastModified; // We don't care about the meaning of the value here, just that it changes when the file is modified
};

struct platform_file{
	void* Handle;
	b32   IsValid; // Needed since NULL might be a valid value for the handle
};

#define PLATFORM_RESERVE_MEMORY(name) void* CALL name(mem_size Size)
typedef PLATFORM_RESERVE_MEMORY(platform_reserve_memory);

#define PLATFORM_COMMIT_MEMORY(name) void CALL name(void* Ptr, mem_size Size)
typedef PLATFORM_COMMIT_MEMORY(platform_commit_memory);

#define PLATFORM_DECOMMIT_MEMORY(name) void CALL name(void* Ptr, mem_size Size)
typedef PLATFORM_DECOMMIT_MEMORY(platform_decommit_memory);

#define PLATFORM_FREE_MEMORY(name) void CALL name(void* Ptr, mem_size Size)
typedef PLATFORM_FREE_MEMORY(platform_free_memory);

#define PLATFORM_CREATE_DIRECTORY(name) b8 CALL name(platform_directory Parent, struct string RelativePath)
typedef PLATFORM_CREATE_DIRECTORY(platform_create_directory);

#define PLATFORM_FIND_FILE(name) b8 CALL name(platform_directory Directory, struct string RelativePath, struct platform_file_info* Out)
typedef PLATFORM_FIND_FILE(platform_find_file);

#define PLATFORM_FILE_INFO_CALLBACK(name) b8 CALL name(const struct platform_file_info* FileInfo, void* UserData)
typedef PLATFORM_FILE_INFO_CALLBACK(platform_file_info_callback);

#define PLATFORM_FIND_MATCHING_FILES(name) void CALL name(platform_directory Directory, struct string Prefix, struct string Pattern, platform_file_info_callback Callback, void* UserData)
typedef PLATFORM_FIND_MATCHING_FILES(platform_find_matching_files);

#define PLATFORM_REAL_PATH(name) b8 CALL name(struct platform_file_info* FileInfo, char Buffer[MAX_PATH_LENGTH], mem_size* Size)
typedef PLATFORM_REAL_PATH(platform_real_path);

#define PLATFORM_OPEN_FILE(name) void CALL name(struct platform_file_info* Info, platform_file_open_mode Mode, struct platform_file* Out) // Must set size of file info when mode == Read
typedef PLATFORM_OPEN_FILE(platform_open_file);

#define PLATFORM_CLOSE_FILE(name) void CALL name(struct platform_file* File)
typedef PLATFORM_CLOSE_FILE(platform_close_file);

#define PLATFORM_READ_FILE(name) b8 CALL name(struct platform_file* File, void* Buffer, u64 Size)
typedef PLATFORM_READ_FILE(platform_read_file);

#define PLATFORM_WRITE_FILE(name) b8 CALL name(struct platform_file* File, const void* Data, u64 Size)
typedef PLATFORM_WRITE_FILE(platform_write_file);

#define PLATFORM_FILE_POS(name) u64 CALL name(struct platform_file* File)
typedef PLATFORM_FILE_POS(platform_file_pos);

#define PLATFORM_SET_FILE_POS(name) b8 CALL name(struct platform_file* File, u64 Pos)
typedef PLATFORM_SET_FILE_POS(platform_set_file_pos);

#define PLATFORM_COPY_FILE(name) b8 CALL name(const struct platform_file_info* Info, platform_directory DestDir, struct string DestPrefix, struct string DestName)
typedef PLATFORM_COPY_FILE(platform_copy_file);

#define PLATFORM_DELETE_FILE(name) b8 CALL name(const struct platform_file_info* Info)
typedef PLATFORM_DELETE_FILE(platform_delete_file);

#define PLATFORM_NANOSECONDS(name) u64 CALL name(void)
typedef PLATFORM_NANOSECONDS(platform_nanoseconds);

ENUM(platform_error, u32){
	Platform_Error_NonFatal,
	Platform_Error_Fatal
};

#define PLATFORM_REPORT_ERROR(name) void CALL name(platform_error Error, const char* Msg)
typedef PLATFORM_REPORT_ERROR(platform_report_error);

typedef void* platform_mutex;

#define PLATFORM_CREATE_MUTEX(name) platform_mutex CALL name(void)
typedef PLATFORM_CREATE_MUTEX(platform_create_mutex);

#define PLATFORM_DESTROY_MUTEX(name) void CALL name(platform_mutex Mutex)
typedef PLATFORM_DESTROY_MUTEX(platform_destroy_mutex);

#define PLATFORM_LOCK_MUTEX(name) void CALL name(platform_mutex Mutex)
typedef PLATFORM_LOCK_MUTEX(platform_lock_mutex);

#define PLATFORM_UNLOCK_MUTEX(name) void CALL name(platform_mutex Mutex)
typedef PLATFORM_UNLOCK_MUTEX(platform_unlock_mutex);

#define PLATFORM_SLEEP(name) void CALL name(u32 Milliseconds)
typedef PLATFORM_SLEEP(platform_sleep);

struct platform_interface{
	mem_size                      AllocationGranularity;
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
	platform_report_error*        ReportError;
	platform_sleep*               Sleep;
};

b8   PlatformIsAbsolutePath(struct string Path);
b8   PlatformPathIsAccessible(const struct platform_file_info* FileInfo);
void PlatformInitFileInfo(struct platform_file_info* FileInfo, platform_directory Directory, struct string RelativePath);

END_API

#endif // LEL_PLATFORM_LAYER_INCLUDED
