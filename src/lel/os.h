#ifndef LEL_OS_H
#define LEL_OS_H

#include "global.h"

BEGIN_API

typedef struct StrBuf StrBuf;
typedef struct GfxInterface GfxInterface;

/*
 * Os interface
 */

#define OS_MEM_COMMIT(name) b32 CALL name(void* memory, usize size)
typedef OS_MEM_COMMIT(OsMemCommit);

#define OS_MEM_DECOMMIT(name) void CALL name(void* memory, usize size)
typedef OS_MEM_DECOMMIT(OsMemDecommit);

ENUM(OsConsoleOut, u32){
	OsConsole_Stdout,
	OsConsole_Stderr
};

#define OS_MSG_CONSOLE(name) void CALL name(OsConsoleOut type, Str message)
typedef OS_MSG_CONSOLE(OsMsgConsole);

ENUM(OsMsgType, u32){
	OsMsg_Info,
	OsMsg_Warning,
	OsMsg_Error,
	OsMsg_Fatal /* Os layer will terminate the application if it receives a message of this type */
};

#define OS_MSG_USER(name) void CALL name(OsMsgType type, Str message)
typedef OS_MSG_USER(OsMsgUser);

ENUM(OsDbgMsgType, u32){
	OsDbgMsg_Info,
	OsDbgMsg_Warning,
	OsDbgMsg_Error
};

#define OS_MSG_DEBUG(name) void CALL name(OsDbgMsgType type, Str message)
typedef OS_MSG_DEBUG(OsMsgDebug);

#define OS_SLEEP(name) void CALL name(u32 milliseconds)
typedef OS_SLEEP(OsSleep);

#define OS_TIME_NANOSEC(name) u64 CALL name(void)
typedef OS_TIME_NANOSEC(OsTimeNanosec);

typedef struct OsDateTime{
	u16 year;
	u16 millisec;
	u8  sec;
	u8  min;
	u8  hour;
	u8  day;
	u8  month;
	u8  weekday; /* 0 = not set */
} OsDateTime;

#define OS_TIME_LOCAL(name) void CALL name(OsDateTime* dateTime)
typedef OS_TIME_LOCAL(OsTimeLocal);

ENUM(OsPath, u32){
	OsPath_Curr, /* Current working directory */
	OsPath_Base, /* Usually the directory of the executable. Should be considered read-only */
	OsPath_User, /* e.g. AppData/Local on Windows or Library/Application Support on macOS */
	OsPath_Save, /* %USERPROFILE%/Saved Games on Windows. For other platforms probably a subdirectory of User */
	OsPath_Temp, /* A location where for temporary files. It should not be assumed that they are deleted automatically */
	OsPath_None  /* No directory prefix. Used for os specific full paths (e.g. C:\... or /usr/... */
};

#define OS_MKDIR(name) b32 CALL name(OsPath prefix, Str path)
typedef OS_MKDIR(OsMkdir);

ENUM(OsFileInfoFlags, u32){
	OsFileInfo_Directory = 0x1
};

typedef u64 OsFileTime;

typedef struct OsFileInfo{
	Str        path;
	OsPath     prefix;
	u32        flags;
	u64        size;
	OsFileTime lastModified;
} OsFileInfo;

#define OS_FILE_FIND(name) b32 CALL name(OsPath prefix, Str path, OsFileInfo* out)
typedef OS_FILE_FIND(OsFileFind);

#define OS_FILE_INFO_CALLBACK(name) b32 CALL name(const OsFileInfo* fileInfo, void* userData)
typedef OS_FILE_INFO_CALLBACK(OsFileInfoCallback);

#define OS_FILE_FIND_MATCHING(name) void CALL name(OsPath prefix, Str path, Str pattern, OsFileInfoCallback callback, void* userData)
typedef OS_FILE_FIND_MATCHING(OsFileFindMatching);

#define OS_PATH_RESOLVE(name) Str CALL name(OsPath prefix, Str path, StrBuf* buffer)
typedef OS_PATH_RESOLVE(OsPathResolve);

ENUM(OsFileOpenMode, u32){
	OsFile_Read,
	OsFile_WriteTruncate,
	OsFile_WriteAppend
};

typedef struct OsFileHandle{
	void* osHandle;
	b32   isValid;
} OsFileHandle;

#define OS_FILE_OPEN(name) OsFileHandle CALL name(OsPath prefix, Str path, OsFileOpenMode mode)
typedef OS_FILE_OPEN(OsFileOpen);

#define OS_FILE_CLOSE(name) void CALL name(OsFileHandle* file)
typedef OS_FILE_CLOSE(OsFileClose);

#define OS_FILE_READ(name) b32 CALL name(OsFileHandle* file, void* buffer, u64 size)
typedef OS_FILE_READ(OsFileRead);

#define OS_FILE_WRITE(name) b32 CALL name(OsFileHandle* file, const void* data, u64 size)
typedef OS_FILE_WRITE(OsFileWrite);

#define OS_FILE_POS(name) u64 CALL name(OsFileHandle* file)
typedef OS_FILE_POS(OsFilePos);

#define OS_FILE_SEEK(name) b32 CALL name(OsFileHandle* file, u64 pos)
typedef OS_FILE_SEEK(OsFileSeek);

#define OS_FILE_COPY(name) b32 CALL name(OsPath srcPrefix, Str srcPath, OsPath dstPrefix, Str dstPath)
typedef OS_FILE_COPY(OsFileCopy);

#define OS_FILE_DELETE(name) b32 CALL name(OsPath prefix, Str path) /* Must also be able to delete empty directories */
typedef OS_FILE_DELETE(OsFileDelete);

#define OS_QUERY_INTERFACE(name) void* CALL name(u64 id)
typedef OS_QUERY_INTERFACE(OsQueryInterface);

typedef struct OsInterface{
	u32                  cpuCount;
	u64                  physMem;
	usize                pageSize;
	OsMemCommit*         memCommit;
	OsMemDecommit*       memDecommit;
	OsTimeNanosec*       timeNanosec;
	OsTimeLocal*         timeLocal;
	OsSleep*             sleep;
	OsMsgConsole*        msgConsole;
	OsMsgUser*           msgUser;
	OsMsgDebug*          msgDebug;
	OsMkdir*             mkdir;
	OsFileFind*          fileFind;
	OsFileFindMatching*  fileFindMatching;
	OsPathResolve*       pathResolve;
	OsFileOpen*          fileOpen;
	OsFileClose*         fileClose;
	OsFileRead*          fileRead;
	OsFileWrite*         fileWrite;
	OsFilePos*           filePos;
	OsFileSeek*          fileSeek;
	OsFileCopy*          fileCopy;
	OsFileDelete*        fileDelete;
	OsQueryInterface*    queryInterface;
} OsInterface;

/*
 * Convenience macros for calling interface functions
 */

#define os_mem_commit(os, mem, size)                                     ((os)->memCommit((mem), (size)))
#define os_mem_decommit(os, mem, size)                                   ((os)->memDecommit((mem), (size)))
#define os_time_nanosec(os)                                              ((os)->timeNanosec())
#define os_time_local(os, dateTime)                                      ((os)->timeLocal((dateTime)))
#define os_sleep(os, milliseconds)                                       ((os)->sleep((milliseconds)))
#define os_msg_console(os, type, message)                                ((os)->msgConsole((type), (message)))
#define os_msg_user(os, type, message)                                   ((os)->msgUser((type), (message)))
#define os_msg_debug(os, type, message)                                  ((os)->msgDebug((type), (message)))
#define os_mkdir(os, prefix, path)                                       ((os)->mkdir((prefix), (path)))
#define os_file_find(os, prefix, path, out)                              ((os)->fileFind((prefix), (path), (out)))
#define os_file_find_matching(os, prefix, path, pattern, callback, data) ((os)->fileFindMatching((prefix), (path), (pattern), (callback), (data)))
#define os_path_resolve(os, prefix, path, buffer)                        ((os)->pathResolve((prefix), (path), (buffer)))
#define os_file_open(os, prefix, path, mode)                             ((os)->fileOpen((prefix), (path), (mode)))
#define os_file_close(os, file)                                          ((os)->fileClose((file)))
#define os_file_read(os, file, buffer, size)                             ((os)->fileRead((file), (buffer), (size)))
#define os_file_write(os, file, data, size)                              ((os)->fileWrite((file), (data), (size)))
#define os_file_pos(os, file)                                            ((os)->filePos((file)))
#define os_file_seek(os, file, pos)                                      ((os)->fileSeek((file), (pos)))
#define os_file_copy(os, srcPrefix, srcPath, dstPrefix, dstPath)         ((os)->fileCopy((srcPrefix), (srcPath), (dstPrefix), (dstPath)))
#define os_file_delete(os, prefix, path)                                 ((os)->fileDelete((prefix), (path)))
#define os_query_interface(os, id)                                       ((os)->queryInterface((id)))

/*
 * Helper functions
 */

API i32 CALL os_date_time_cmp(const OsDateTime* a, const OsDateTime* b);
API b32 CALL os_path_is_abs(Str path);
API b32 CALL os_path_is_safe_rel(Str path); /* Returns false if the path contains enough '..' to navigate back into the parent directory */
API b32 CALL os_file_delete_recursive(const OsInterface* os, OsPath prefix, Str path);
/* If dstPath ends with a path separator, the file or directory at srcPath will be copied into the destination. Otherwise it will be renamed */
API b32 CALL os_file_copy_recursive(const OsInterface* os, OsPath srcPrefix, Str srcPath, OsPath dstPrefix, Str dstPath);
API Str CALL os_filename_make_valid(Str name, b32 allowSpaces, StrBuf* buffer);

/*
 * Basic os layer initialization options can be controlled by the command line and a config file.
 * The os layer should call os_cfg_read at startup to get the initialization options.
 * All settings should be considered suggestions as the os implementation is free to ignore them.
 * Only values found in the file or the command line are updated by os_cfg_read. The others are left untouched so defaults can be specified.
 * Applications are allowed to override values specified in the default config by another file called 'init.cfg' in the user directory.
 * The os layer should read it after the defaults are initialized.
 */
typedef struct OsCfg{
	u64 memory; /* 0 means no limit */
	Str app;
	Str renderer;
	u8  appNameBuffer[64];
	u8  rendererNameBuffer[64];
} OsCfg;

/*
 * Config is initialized with the values read from a file or the command line.
 * Command line arguments override values read from the file if argc and argv are not NULL. Os specific arguments are removed from argv.
 */
API void CALL os_cfg_read(const OsInterface* os, int* argc, char*** argv, const OsFileInfo* configFile, OsCfg* config);

/*
 * Writes an override init.cfg file to the user directory
 */
API b32 CALL os_cfg_write(const OsInterface* os, const OsCfg* config);

/*
 * Dll loading interface
 */

#define MAKE_INTERFACE_ID(name8chars) \
	((u64)#name8chars[0] | \
	((u64)#name8chars[1] << 8) | \
	((u64)#name8chars[2] << 16) | \
	((u64)#name8chars[3] << 24) | \
	((u64)#name8chars[4] << 32) | \
	((u64)#name8chars[5] << 40) | \
	((u64)#name8chars[6] << 48) | \
	((u64)#name8chars[7] << 56))

#define OS_INTERFACE_ID_LOAD_DLL MAKE_INTERFACE_ID(LOAD_DLL)

typedef struct OsDllHandle OsDllHandle;

#define OS_DLL_LOAD(name) OsDllHandle* CALL name(Str dllName)
typedef OS_DLL_LOAD(OsDllLoad);

#define OS_DLL_UNLOAD(name) void CALL name(OsDllHandle* dll)
typedef OS_DLL_UNLOAD(OsDllUnload);

#define OS_DLL_SYMBOL(name) void* CALL name(OsDllHandle* dll, Str sym)
typedef OS_DLL_SYMBOL(OsDllSymbol);

typedef struct OsInterfaceLoadDll{
	OsDllLoad*   load;
	OsDllUnload* unload;
	OsDllSymbol* getSymbol;
} OsInterfaceLoadDll;

END_API

#endif /* LEL_OS_H */
