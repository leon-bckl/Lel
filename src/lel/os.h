#ifndef LEL_OS_H
#define LEL_OS_H

#include "global.h"

BEGIN_API

struct string_buffer;
struct render_interface;

/*
 * Os interface
 */

#define OS_COMMIT_MEMORY(name) b32 CALL name(void* Memory, usize Size)
typedef OS_COMMIT_MEMORY(os_commit_memory);

#define OS_DECOMMIT_MEMORY(name) void CALL name(void* Memory, usize Size)
typedef OS_DECOMMIT_MEMORY(os_decommit_memory);

ENUM(os_console_out, u32){
	OsConsole_Stdout,
	OsConsole_Stderr
};

#define OS_CONSOLE_MESSAGE(name) void CALL name(enum_os_console_out Type, struct string Message)
typedef OS_CONSOLE_MESSAGE(os_console_message);

ENUM(os_message_type, u32){
	OsMessage_Info,
	OsMessage_Warning,
	OsMessage_Error,
	OsMessage_FatalError /* Os layer will terminate the application if it receives a message of this type */
};

#define OS_USER_MESSAGE(name) void CALL name(enum_os_message_type Type, struct string Message)
typedef OS_USER_MESSAGE(os_user_message);

ENUM(os_debug_message_type, u32){
	OsDebugMessage_Info,
	OsDebugMessage_Warning,
	OsDebugMessage_Error
};

#define OS_DEBUG_MESSAGE(name) void CALL name(enum_os_debug_message_type Type, struct string Message)
typedef OS_DEBUG_MESSAGE(os_debug_message);

#define OS_SLEEP(name) void CALL name(u32 Milliseconds)
typedef OS_SLEEP(os_sleep);

#define OS_NANOSECONDS(name) u64 CALL name(void)
typedef OS_NANOSECONDS(os_nanoseconds);

struct os_date_time{
	u16 Year;
	u16 Millisecond;
	u8  Second;
	u8  Minute;
	u8  Hour;
	u8  Day;
	u8  Month;
	u8  DayOfWeek; /* 0 = not set */
};

#define OS_TIME(name) void CALL name(struct os_date_time* DateTime)
typedef OS_TIME(os_time);

ENUM(os_path_prefix, u32){
	OsPathPrefix_Curr, /* Current working directory */
	OsPathPrefix_Base, /* Usually the directory of the executable. Should be considered read-only */
	OsPathPrefix_User, /* e.g. AppData/Local on Windows or Library/Application Support on macOS */
	OsPathPrefix_Save, /* %USERPROFILE%/Saved Games on Windows. For other platforms probably a subdirectory of User */
	OsPathPrefix_Temp, /* A location where for temporary files. It should not be assumed that they are deleted automatically */
	OsPathPrefix_None  /* No directory prefix. Used for os specific full paths (e.g. C:\... or /usr/... */
};

#define OS_MAKE_DIRECTORY(name) b32 CALL name(enum_os_path_prefix Prefix, struct string Path)
typedef OS_MAKE_DIRECTORY(os_make_directory);

ENUM(os_file_info_flags, u32){
	FileInfo_Directory = 0x1
};

typedef u64 os_file_time;

struct os_file_info{
	struct string       Path;
	enum_os_path_prefix Prefix;
	u32                 Flags;
	u64                 Size;
	os_file_time        LastModified;
};

#define OS_FIND_FILE(name) b32 CALL name(enum_os_path_prefix Prefix, struct string Path, struct os_file_info* Out)
typedef OS_FIND_FILE(os_find_file);

#define OS_FILE_INFO_CALLBACK(name) b32 CALL name(const struct os_file_info* FileInfo, void* UserData)
typedef OS_FILE_INFO_CALLBACK(os_file_info_callback);

#define OS_FIND_MATCHING_FILES(name) void CALL name(enum_os_path_prefix Prefix, struct string Path, struct string Pattern, os_file_info_callback Callback, void* UserData)
typedef OS_FIND_MATCHING_FILES(os_find_matching_files);

#define OS_REAL_PATH(name) struct string CALL name(enum_os_path_prefix Prefix, struct string Path, struct string_buffer* Buffer)
typedef OS_REAL_PATH(os_real_path);

ENUM(os_file_open_mode, u32){
	OsFile_Read,
	OsFile_WriteTruncate,
	OsFile_WriteAppend
};

struct os_file_handle{
	void* OsHandle;
	b32   IsValid;
};

#define OS_OPEN_FILE(name) struct os_file_handle CALL name(enum_os_path_prefix Prefix, struct string Path, enum_os_file_open_mode Mode)
typedef OS_OPEN_FILE(os_open_file);

#define OS_CLOSE_FILE(name) void CALL name(struct os_file_handle* File)
typedef OS_CLOSE_FILE(os_close_file);

#define OS_READ_FILE(name) b32 CALL name(struct os_file_handle* File, void* Buffer, u64 Size)
typedef OS_READ_FILE(os_read_file);

#define OS_WRITE_FILE(name) b32 CALL name(struct os_file_handle* File, const void* Data, u64 Size)
typedef OS_WRITE_FILE(os_write_file);

#define OS_FILE_POS(name) u64 CALL name(struct os_file_handle* File)
typedef OS_FILE_POS(os_file_pos);

#define OS_SET_FILE_POS(name) b32 CALL name(struct os_file_handle* File, u64 Pos)
typedef OS_SET_FILE_POS(os_set_file_pos);

#define OS_COPY_FILE(name) b32 CALL name(enum_os_path_prefix SrcPrefix, struct string SrcPath, enum_os_path_prefix DstPrefix, struct string DstPath)
typedef OS_COPY_FILE(os_copy_file);

#define OS_DELETE_FILE(name) b32 CALL name(enum_os_path_prefix Prefix, struct string Path) /* Must also be able to delete empty directories */
typedef OS_DELETE_FILE(os_delete_file);

#define OS_QUERY_INTERFACE(name) void* CALL name(u64 Id)
typedef OS_QUERY_INTERFACE(os_query_interface);

struct os_interface{
	u32                     ProcessorCount;
	u64                     PhysicalMemory;
	usize                   PageSize;
	os_commit_memory*       CommitMemory;
	os_decommit_memory*     DecommitMemory;
	os_nanoseconds*         Nanoseconds;
	os_time*                LocalTime;
	os_sleep*               Sleep;
	os_console_message*     ConsoleMessage;
	os_user_message*        UserMessage;
	os_debug_message*       DebugMessage;
	os_make_directory*      MakeDirectory;
	os_find_file*           FindFile;
	os_find_matching_files* FindMatchingFiles;
	os_real_path*           RealPath;
	os_open_file*           OpenFile;
	os_close_file*          CloseFile;
	os_read_file*           ReadFile;
	os_write_file*          WriteFile;
	os_file_pos*            FilePos;
	os_set_file_pos*        SetFilePos;
	os_copy_file*           CopyFile;
	os_delete_file*         DeleteFile;
	os_query_interface*     QueryInterface;
};

/*
 * Helper functions
 */

API i32 CALL OsCompareDateTime(const struct os_date_time* A, const struct os_date_time* B);
API b32 CALL OsIsAbsolutePath(struct string Path);
API b32 CALL OsIsSafeRelativePath(struct string Path); /* Returns false if the path contains enough '..' to navigate back into the parent directory */
API b32 CALL OsDeleteFileOrDirectory(const struct os_interface* Os,
                                     enum_os_path_prefix        Prefix,
                                     struct string              Path);
/* If DstPath ends with a path separator, the file or directory at SrcPath will be copied into the destination. Otherwise it will be renamed */
API b32 CALL OsCopyFileOrDirectory(const struct os_interface* Os,
                                   enum_os_path_prefix        SrcPrefix,
                                   struct string              SrcPath,
                                   enum_os_path_prefix        DstPrefix,
                                   struct string              DstPath);

API struct string CALL OsMakeValidDirectoryOrFileName(struct string Name,
                                                      b32 AllowSpaces,
                                                      struct string_buffer* Buffer);

/*
 * Basic os layer initialization options can be controlled by the command line and a config file.
 * The os layer should call OsReadInitConfig at startup to get the initialization options.
 * All settings should be considered suggestions as the os implementation is free to ignore them.
 * Only values found in the file or the command line are updated by OsReadInitConfig. The others are left untouched so defaults can be specified.
 * Applications are allowed to override values specified in the default config by another file called 'init.cfg' in the user directory.
 * The os layer should read it after the defaults are initialized.
 */
struct os_init_config{
	u64           Memory; /* 0 means no limit */
	struct string App;
	struct string Renderer;
	u8            AppNameBuffer[64];
	u8            RendererNameBuffer[64];
};

/*
 * Config is initialized with the values read from a file or the command line.
 * Command line arguments override values read from the file if argc and argv are not NULL. Os specific arguments are removed from argv.
 */
API void CALL OsReadInitConfig(const struct os_interface* Os,
                               int*                       argc,
                               char***                    argv,
                               const struct os_file_info* ConfigFile,
                               struct os_init_config*     Config);

/*
 * Writes an override init.cfg file to the user directory
 */
API b32 CALL OsWriteInitConfig(const struct os_interface* Os, const struct os_init_config* Config);

END_API

#endif /* LEL_OS_H */
