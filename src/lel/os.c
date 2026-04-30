#include "os.h"
#include "memory.h"
#include "string.h"

i32 CALL OsCompareDateTime(const OsDateTime* a, const OsDateTime* b)
{
	if(a->year != b->year)
	{
		if(a->year < b->year)
			return -1;

		return 1;
	}
	else if(a->month != b->month)
	{
		if(a->month < b->month)
			return -1;

		return 1;
	}
	else if(a->day != b->day)
	{
		if(a->day < b->day)
			return -1;

		return 1;
	}
	else if(a->hour != b->hour)
	{
		if(a->hour < b->hour)
			return -1;

		return 1;
	}
	else if(a->minute != b->minute)
	{
		if(a->minute < b->minute)
			return -1;

		return 1;
	}
	else if(a->second != b->second)
	{
		if(a->second < b->second)
			return -1;

		return 1;
	}
	else if(a->millisecond != b->millisecond)
	{
		if(a->millisecond < b->millisecond)
			return -1;

		return 1;
	}

	return 0;
}

b32 CALL OsIsAbsolutePath(String path)
{
#if OS_WINDOWS
	return path.len >= 2 && ((AsciiIsAlpha(path.data[0]) && path.data[1] == ':') || (path.data[0] == '\\' && path.data[1] == '\\'));
#elif OS_APPLE || OS_LINUX
	return path.len >= 1 && path.data[0] == '/';
#else
	#error "OsIsAbsolutePath needs to be implemented"
	return false;
#endif
}

b32 CALL OsIsSafeRelativePath(String path)
{
	i32 level = 0; // Incremented when path advances (A/B) and decremented when path goes backwards (A/..)

	while(path.len > 0)
	{
		// Skip initial path separators
		while(path.len > 0 && IsPathSeparator(path.data[0]))
		{
			++path.data;
			--path.len;
		}

		String segment = MakeString(path.data, 0);

		// Find next segment
		while(path.len > 0 && !IsPathSeparator(path.data[0]))
		{
			++segment.len;
			++path.data;
			--path.len;
		}

		if(segment.len == 2 && segment.data[0] == '.' && segment.data[1] == '.')
			--level;
		else if(segment.len > 0 && (segment.data[0] != '.' || segment.len > 1))
			++level;

		if(level < 0)
			return false;
	}

	return true;
}

typedef struct DeleteDirectoryContentData{
	const OsInterface* os;
	b32                success;
} DeleteDirectoryContentData;

static OS_FILE_INFO_CALLBACK(OsDeleteDirectoryContent)
{
	DeleteDirectoryContentData* data = userData;

	if(fileInfo->flags & FileInfo_Directory)
		data->os->findMatchingFiles(fileInfo->prefix, fileInfo->path, STR("*"), OsDeleteDirectoryContent, data);

	data->success &= data->os->deleteFile(fileInfo->prefix, fileInfo->path);

	return true;
}

b32 CALL OsDeleteFileOrDirectory(const OsInterface* os, OsPathPrefix prefix, String path)
{
	OsFileInfo fileInfo;

	if(!os->findFile(prefix, path, &fileInfo))
		return true;

	DeleteDirectoryContentData data;
	data.os      = os;
	data.success = true;

	OsDeleteDirectoryContent(&fileInfo, &data);

	return data.success;
}

typedef struct CopyDirectoryContentData{
	const OsInterface* os;
	b32                success;
	b32                createdDir;
	OsPathPrefix       dstPrefix;
	u32                dstPathLength;
	u8                 dstPathBuffer[MAX_PATH_LENGTH];
} CopyDirectoryContentData;

static OS_FILE_INFO_CALLBACK(OsCopyDirectoryContent)
{
	const String fileName = PathFileName(fileInfo->path);
	ASSERT(fileName.len > 0);
	CopyDirectoryContentData* data = userData;
	ASSERT(data->dstPathLength > 0);

	if(data->dstPathLength + fileName.len + 1 >= ARRAY_COUNT(data->dstPathBuffer))
	{
		data->success = false;
		return true;
	}

	const u32 oldDstPathLength = data->dstPathLength;

	// Rename copied file or directory to destination if destination does not end with '/'
	if(IsPathSeparator(data->dstPathBuffer[data->dstPathLength - 1]))
	{
		MemoryCopy(data->dstPathBuffer + data->dstPathLength, fileName.data, fileName.len);
		data->dstPathLength += (u32)fileName.len;
	}

	if(fileInfo->flags & FileInfo_Directory)
	{
		data->dstPathBuffer[data->dstPathLength] = '/';
		++data->dstPathLength;
		data->createdDir = data->os->makeDirectory(data->dstPrefix, MakeString(data->dstPathBuffer, data->dstPathLength));
		data->os->findMatchingFiles(fileInfo->prefix, fileInfo->path, STR("*"), OsCopyDirectoryContent, data);
		data->dstPathLength = oldDstPathLength;
	}
	else
	{
		const String dstPath = MakeString(data->dstPathBuffer, data->dstPathLength);

		if(!data->createdDir)
		{
			data->os->makeDirectory(data->dstPrefix, PathWithoutFileName(dstPath));
			data->createdDir = true;
		}

		data->success &= data->os->copyFile(fileInfo->prefix, fileInfo->path, data->dstPrefix, dstPath);
	}

	data->dstPathLength = oldDstPathLength;

	return true;
}

b32 CALL OsCopyFileOrDirectory(const OsInterface* os,
                               OsPathPrefix       srcPrefix,
                               String             srcPath,
                               OsPathPrefix       dstPrefix,
                               String             dstPath)
{
	OsFileInfo srcFileInfo;
	OsFileInfo dstFileInfo;

	if(!os->findFile(srcPrefix, srcPath, &srcFileInfo))
		return false;

	if(os->findFile(dstPrefix, dstPath, &dstFileInfo) && (dstFileInfo.flags & FileInfo_Directory) == 0)
		return false;

	if(srcFileInfo.flags & FileInfo_Directory)
	{
		CopyDirectoryContentData data;

		if(dstPath.len >= ARRAY_COUNT(data.dstPathBuffer))
			return false;

		data.os            = os;
		data.success       = true;
		data.createdDir    = false;
		data.dstPrefix     = dstPrefix;
		data.dstPathLength = (u32)dstPath.len;
		MemoryCopy(data.dstPathBuffer, dstPath.data, dstPath.len);

		OsCopyDirectoryContent(&srcFileInfo, &data);

		return data.success;
	}

	return os->copyFile(srcFileInfo.prefix, srcFileInfo.path, dstFileInfo.prefix, dstFileInfo.path);
}

String CALL OsMakeValidDirectoryOrFileName(String name, b32 allowSpaces, StringBuffer* buffer)
{
	u8* chars = StringBufferPushRaw(buffer, name.len);

	if(!chars)
		return (String){0};

	for(u32 i = 0; i < name.len; ++i)
	{
		switch(name.data[i])
		{
		case ':':
		case '/':
		case '\\':
		case '?':
		case '\"':
		case '*':
		case '|':
		case '<':
		case '>':
		case '+':
		case ',':
		case ';':
		case '=':
		case '\0':
			chars[i] = '_';
			break;
		default:
			if((name.data[i] <= 0x1F) ||
			   (AsciiIsWhitespace(name.data[i]) && name.data[i] != ' ') ||
			   (!allowSpaces && AsciiIsWhitespace(name.data[i])))
			{
				chars[i] = '_';
			}
			else
			{
				chars[i] = name.data[i];
			}
		}
	}

	// File names should not start or end with whitespace
	if(name.len >= 1)
	{
		if(AsciiIsWhitespace(name.data[0]))
			chars[0] = '_';

		if(AsciiIsWhitespace(name.data[name.len - 1]) || name.data[name.len - 1] == '.')
			chars[name.len - 1] = '_';
	}

	return MakeString(chars, name.len);
}

static void SetConfigMemoryFromString(String value, OsInitConfig* config)
{
	usize factor;

	switch(AsciiToUpper(value.data[value.len - 1]))
	{
	case 'K':
		factor = KILOBYTES(1);
		break;
	case 'M':
		factor = MEGABYTES(1);
		break;
	case 'G':
		factor = GIGABYTES(1);
		break;
	default:
		factor = 1;
	}

	StringToNumberError error;
	const u64           memory = StringToU64(value, 0, &error);

	if(error == StringToNumberError_NoError)
		config->memory = memory * factor;
}

static b32 SetConfigValue(String key, String value, OsInitConfig* config)
{
	if(StringEqualCaseInsensitive(key, STR("Memory")))
	{
		SetConfigMemoryFromString(value, config);
	}
	else if(StringEqualCaseInsensitive(key, STR("App")))
	{
		const usize length = MIN(ARRAY_COUNT(config->appNameBuffer), value.len);
		MemoryCopy(config->appNameBuffer, value.data, length);
		config->app = MakeString(config->appNameBuffer, length);
	}
	else if(StringEqualCaseInsensitive(key, STR("Renderer")))
	{
		const usize length = MIN(ARRAY_COUNT(config->rendererNameBuffer), value.len);
		MemoryCopy(config->rendererNameBuffer, value.data, length);
		config->renderer = MakeString(config->rendererNameBuffer, length);
	}
	else
	{
		return false;
	}

	return true;
}

static void ReadConfigFromFile(const OsInterface* os, const OsFileInfo* fileInfo, OsInitConfig* config)
{
	OsFileHandle file = os->openFile(fileInfo->prefix, fileInfo->path, OsFile_Read);

	if(!file.isValid)
		return;

	u8        fileContentBuffer[512];
	const u64 fileContentSize  = MIN(ARRAY_COUNT(fileContentBuffer), fileInfo->size);
	const b32 readSuccessful   = os->readFile(&file, fileContentBuffer, fileContentSize);
	os->closeFile(&file);

	if(!readSuccessful)
		return;

	String unparsed = MakeString(fileContentBuffer, fileContentSize);

	while(unparsed.len > 0)
	{
		const isize  endOfLinePos = StringFind(unparsed, STR("\n"));
		const String line         = MakeString(unparsed.data, endOfLinePos < 0 ? unparsed.len : (usize)endOfLinePos);
		const isize  eqPos        = StringFind(line, STR("="));

		if(eqPos > 0){
			String k = StringTrim(StringLeft(line, (usize)eqPos));
			String v = StringTrim(StringMid(line, (usize)eqPos + 1, line.len - (usize)eqPos));

			if(k.len > 0 && v.len > 0)
				SetConfigValue(k, v, config);
		}

		unparsed = StringMid(unparsed, line.len + 1, unparsed.len);
	}
}

static void InitConfigFromArgs(int* argc, char*** argv, OsInitConfig* config)
{
	const String argPrefix = STR("--");

	for(int i = 1; i < *argc; ++i)
	{
		String arg = StringTrimLeft(StringFromCString((*argv)[i]));

		if(!StringStartsWith(arg, argPrefix))
			continue;

		arg = StringMid(arg, argPrefix.len, arg.len - argPrefix.len);
		const isize eqPos = StringFind(arg, STR("="));

		if(eqPos < 0)
			continue;

		const String key   = StringTrim(StringMid(arg, 0, (usize)eqPos));
		const String value = StringTrim(StringMid(arg, (usize)eqPos + 1, arg.len - (usize)eqPos - 1));

		if(SetConfigValue(key, value, config))
		{
			(*argv)[i] = (*argv)[0];
			--i;
			--(*argc);
			++(*argv);
		}
		else
		{
			break;
		}
	}
}

void CALL OsReadInitConfig(const OsInterface* os,
                           int*               argc,
                           char***            argv,
                           const OsFileInfo*  configFile,
                           OsInitConfig*      config)
{
	// Read config file if one exists

	OsFileInfo fileInfo;

	if((configFile && os->findFile(configFile->prefix, configFile->path, &fileInfo)))
		ReadConfigFromFile(os, &fileInfo, config);

	// Check command line options

	if(argc && argv)
		InitConfigFromArgs(argc, argv, config);
}

b32 CALL OsWriteInitConfig(const OsInterface* os, const OsInitConfig* config)
{
	os->makeDirectory(OsPathPrefix_User, STR(""));
	OsFileHandle file = os->openFile(OsPathPrefix_User, STR("init.cfg"), OsFile_WriteTruncate);

	if(!file.isValid)
		return false;

	u8           bufferData[512];
	StringBuffer buffer = STR_BUFFER(bufferData);

	if(config->memory > 0)
	{
		StringBufferPush(&buffer, STR("Memory="));

		if(config->memory % GIGABYTES(1) == 0)
		{
			U64ToString(config->memory / GIGABYTES(1), 10, &buffer);
			StringBufferPush(&buffer, STR("G"));
		}
		else if(config->memory % MEGABYTES(1) == 0)
		{
			U64ToString(config->memory / MEGABYTES(1), 10, &buffer);
			StringBufferPush(&buffer, STR("M"));
		}
		else
		{
			usize mem = MAX(os->pageSize, config->memory);
			U64ToString(mem / KILOBYTES(1), 10, &buffer);
			StringBufferPush(&buffer, STR("K"));
		}

		StringBufferPush(&buffer, STR("\n"));
	}

	if(config->app.len > 0)
	{
		StringBufferPush(&buffer, STR("App="));
		StringBufferPush(&buffer, config->app);
		StringBufferPush(&buffer, STR("\n"));
	}

	if(config->renderer.len > 0)
	{
		StringBufferPush(&buffer, STR("Renderer="));
		StringBufferPush(&buffer, config->renderer);
		StringBufferPush(&buffer, STR("\n"));
	}

	const b32 success = os->writeFile(&file, buffer.data, buffer.used);
	os->closeFile(&file);

	return success;
}
