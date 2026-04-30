#ifndef LEL_OS_H
#define LEL_OS_H

#include "global.h"

BEGIN_API

typedef struct StringBuffer StringBuffer;
typedef struct RenderInterface RenderInterface;

/*
 * Os interface
 */

#define OS_COMMIT_MEMORY(name) b32 CALL name(void* memory, usize size)
typedef OS_COMMIT_MEMORY(OsCommitMemory);

#define OS_DECOMMIT_MEMORY(name) void CALL name(void* memory, usize size)
typedef OS_DECOMMIT_MEMORY(OsDecommitMemory);

ENUM(OsConsoleOut, u32){
	OsConsole_Stdout,
	OsConsole_Stderr
};

#define OS_CONSOLE_MESSAGE(name) void CALL name(OsConsoleOut type, String message)
typedef OS_CONSOLE_MESSAGE(OsConsoleMessage);

ENUM(OsMessageType, u32){
	OsMessage_Info,
	OsMessage_Warning,
	OsMessage_Error,
	OsMessage_FatalError /* Os layer will terminate the application if it receives a message of this type */
};

#define OS_USER_MESSAGE(name) void CALL name(OsMessageType type, String message)
typedef OS_USER_MESSAGE(OsUserMessage);

ENUM(OsDebugMessageType, u32){
	OsDebugMessage_Info,
	OsDebugMessage_Warning,
	OsDebugMessage_Error
};

#define OS_DEBUG_MESSAGE(name) void CALL name(OsDebugMessageType type, String message)
typedef OS_DEBUG_MESSAGE(OsDebugMessage);

#define OS_SLEEP(name) void CALL name(u32 milliseconds)
typedef OS_SLEEP(OsSleep);

#define OS_NANOSECONDS(name) u64 CALL name(void)
typedef OS_NANOSECONDS(OsNanoseconds);

typedef struct OsDateTime{
	u16 year;
	u16 millisecond;
	u8  second;
	u8  minute;
	u8  hour;
	u8  day;
	u8  month;
	u8  dayOfWeek; /* 0 = not set */
} OsDateTime;

#define OS_TIME(name) void CALL name(OsDateTime* dateTime)
typedef OS_TIME(OsTime);

ENUM(OsPathPrefix, u32){
	OsPathPrefix_Curr, /* Current working directory */
	OsPathPrefix_Base, /* Usually the directory of the executable. Should be considered read-only */
	OsPathPrefix_User, /* e.g. AppData/Local on Windows or Library/Application Support on macOS */
	OsPathPrefix_Save, /* %USERPROFILE%/Saved Games on Windows. For other platforms probably a subdirectory of User */
	OsPathPrefix_Temp, /* A location where for temporary files. It should not be assumed that they are deleted automatically */
	OsPathPrefix_None  /* No directory prefix. Used for os specific full paths (e.g. C:\... or /usr/... */
};

#define OS_MAKE_DIRECTORY(name) b32 CALL name(OsPathPrefix prefix, String path)
typedef OS_MAKE_DIRECTORY(OsMakeDirectory);

ENUM(OsFileInfoFlags, u32){
	FileInfo_Directory = 0x1
};

typedef u64 OsFileTime;

typedef struct OsFileInfo{
	String        path;
	OsPathPrefix  prefix;
	u32           flags;
	u64           size;
	OsFileTime    lastModified;
} OsFileInfo;

#define OS_FIND_FILE(name) b32 CALL name(OsPathPrefix prefix, String path, OsFileInfo* out)
typedef OS_FIND_FILE(OsFindFile);

#define OS_FILE_INFO_CALLBACK(name) b32 CALL name(const OsFileInfo* fileInfo, void* userData)
typedef OS_FILE_INFO_CALLBACK(OsFileInfoCallback);

#define OS_FIND_MATCHING_FILES(name) void CALL name(OsPathPrefix prefix, String path, String pattern, OsFileInfoCallback callback, void* userData)
typedef OS_FIND_MATCHING_FILES(OsFindMatchingFiles);

#define OS_REAL_PATH(name) String CALL name(OsPathPrefix prefix, String path, StringBuffer* buffer)
typedef OS_REAL_PATH(OsRealPath);

ENUM(OsFileOpenMode, u32){
	OsFile_Read,
	OsFile_WriteTruncate,
	OsFile_WriteAppend
};

typedef struct OsFileHandle{
	void* osHandle;
	b32   isValid;
} OsFileHandle;

#define OS_OPEN_FILE(name) OsFileHandle CALL name(OsPathPrefix prefix, String path, OsFileOpenMode mode)
typedef OS_OPEN_FILE(OsOpenFile);

#define OS_CLOSE_FILE(name) void CALL name(OsFileHandle* file)
typedef OS_CLOSE_FILE(OsCloseFile);

#define OS_READ_FILE(name) b32 CALL name(OsFileHandle* file, void* buffer, u64 size)
typedef OS_READ_FILE(OsReadFile);

#define OS_WRITE_FILE(name) b32 CALL name(OsFileHandle* file, const void* data, u64 size)
typedef OS_WRITE_FILE(OsWriteFile);

#define OS_FILE_POS(name) u64 CALL name(OsFileHandle* file)
typedef OS_FILE_POS(OsFilePos);

#define OS_SET_FILE_POS(name) b32 CALL name(OsFileHandle* file, u64 pos)
typedef OS_SET_FILE_POS(OsSetFilePos);

#define OS_COPY_FILE(name) b32 CALL name(OsPathPrefix srcPrefix, String srcPath, OsPathPrefix dstPrefix, String dstPath)
typedef OS_COPY_FILE(OsCopyFile);

#define OS_DELETE_FILE(name) b32 CALL name(OsPathPrefix prefix, String path) /* Must also be able to delete empty directories */
typedef OS_DELETE_FILE(OsDeleteFile);

#define OS_QUERY_INTERFACE(name) void* CALL name(u64 id)
typedef OS_QUERY_INTERFACE(OsQueryInterface);

typedef struct OsInterface{
	u32                   processorCount;
	u64                   physicalMemory;
	usize                 pageSize;
	OsCommitMemory*       commitMemory;
	OsDecommitMemory*     decommitMemory;
	OsNanoseconds*        nanoseconds;
	OsTime*               localTime;
	OsSleep*              sleep;
	OsConsoleMessage*     consoleMessage;
	OsUserMessage*        userMessage;
	OsDebugMessage*       debugMessage;
	OsMakeDirectory*      makeDirectory;
	OsFindFile*           findFile;
	OsFindMatchingFiles*  findMatchingFiles;
	OsRealPath*           realPath;
	OsOpenFile*           openFile;
	OsCloseFile*          closeFile;
	OsReadFile*           readFile;
	OsWriteFile*          writeFile;
	OsFilePos*            filePos;
	OsSetFilePos*         setFilePos;
	OsCopyFile*           copyFile;
	OsDeleteFile*         deleteFile;
	OsQueryInterface*     queryInterface;
} OsInterface;

/*
 * Helper functions
 */

API i32    CALL OsCompareDateTime(const OsDateTime* a, const OsDateTime* b);
API b32    CALL OsIsAbsolutePath(String path);
API b32    CALL OsIsSafeRelativePath(String path); /* Returns false if the path contains enough '..' to navigate back into the parent directory */
API b32    CALL OsDeleteFileOrDirectory(const OsInterface* os,
                                        OsPathPrefix       prefix,
                                        String             path);
/* If dstPath ends with a path separator, the file or directory at srcPath will be copied into the destination. Otherwise it will be renamed */
API b32    CALL OsCopyFileOrDirectory(const OsInterface* os,
                                      OsPathPrefix       srcPrefix,
                                      String             srcPath,
                                      OsPathPrefix       dstPrefix,
                                      String             dstPath);

API String CALL OsMakeValidDirectoryOrFileName(String name, b32 allowSpaces, StringBuffer* buffer);

/*
 * Basic os layer initialization options can be controlled by the command line and a config file.
 * The os layer should call OsReadInitConfig at startup to get the initialization options.
 * All settings should be considered suggestions as the os implementation is free to ignore them.
 * Only values found in the file or the command line are updated by OsReadInitConfig. The others are left untouched so defaults can be specified.
 * Applications are allowed to override values specified in the default config by another file called 'init.cfg' in the user directory.
 * The os layer should read it after the defaults are initialized.
 */
typedef struct OsInitConfig{
	u64    memory; /* 0 means no limit */
	String app;
	String renderer;
	u8     appNameBuffer[64];
	u8     rendererNameBuffer[64];
} OsInitConfig;

/*
 * Config is initialized with the values read from a file or the command line.
 * Command line arguments override values read from the file if argc and argv are not NULL. Os specific arguments are removed from argv.
 */
API void CALL OsReadInitConfig(const OsInterface*  os,
                               int*                argc,
                               char***             argv,
                               const OsFileInfo*   configFile,
                               OsInitConfig*       config);

/*
 * Writes an override init.cfg file to the user directory
 */
API b32 CALL OsWriteInitConfig(const OsInterface* os, const OsInitConfig* config);

END_API

#endif /* LEL_OS_H */
