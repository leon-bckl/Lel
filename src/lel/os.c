#include "os.h"
#include "mem.h"
#include "str.h"

i32 CALL os_date_time_cmp(const OsDateTime* a, const OsDateTime* b)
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
	else if(a->min != b->min)
	{
		if(a->min < b->min)
			return -1;

		return 1;
	}
	else if(a->sec != b->sec)
	{
		if(a->sec < b->sec)
			return -1;

		return 1;
	}
	else if(a->millisec != b->millisec)
	{
		if(a->millisec < b->millisec)
			return -1;

		return 1;
	}

	return 0;
}

b32 CALL os_path_is_abs(Str path)
{
#ifdef OS_WINDOWS
	return path.len >= 2 && ((ascii_is_alpha(path.data[0]) && path.data[1] == ':') || (path.data[0] == '\\' && path.data[1] == '\\'));
#elif defined(OS_APPLE) || defined(OS_LINUX)
	return path.len >= 1 && path.data[0] == '/';
#else
	#error "os_path_is_abs needs to be implemented"
	return false;
#endif
}

b32 CALL os_path_is_safe_rel(Str path)
{
	i32 level = 0; // Incremented when path advances (A/B) and decremented when path goes backwards (A/..)

	while(path.len > 0)
	{
		// Skip initial path separators
		while(path.len > 0 && path_is_sep(path.data[0]))
		{
			++path.data;
			--path.len;
		}

		Str segment = make_str(path.data, 0);

		// Find next segment
		while(path.len > 0 && !path_is_sep(path.data[0]))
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

static OS_FILE_INFO_CALLBACK(delete_dir_content)
{
	DeleteDirectoryContentData* data = userData;

	if(fileInfo->flags & OsFileInfo_Directory)
		os_file_find_matching(data->os, fileInfo->prefix, fileInfo->path, STR("*"), delete_dir_content, data);

	data->success &= os_file_delete(data->os, fileInfo->prefix, fileInfo->path);

	return true;
}

b32 CALL os_file_delete_recursive(const OsInterface* os, OsPath prefix, Str path)
{
	OsFileInfo fileInfo;

	if(!os_file_find(os, prefix, path, &fileInfo))
		return true;

	DeleteDirectoryContentData data;
	data.os      = os;
	data.success = true;

	delete_dir_content(&fileInfo, &data);

	return data.success;
}

typedef struct CopyDirectoryContentData{
	const OsInterface* os;
	b32                success;
	b32                createdDir;
	OsPath       dstPrefix;
	u32                dstPathLength;
	u8                 dstPathBuffer[MAX_PATH_LENGTH];
} CopyDirectoryContentData;

static OS_FILE_INFO_CALLBACK(copy_dir_content)
{
	const Str fileName = path_filename(fileInfo->path);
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
	if(path_is_sep(data->dstPathBuffer[data->dstPathLength - 1]))
	{
		mem_copy(data->dstPathBuffer + data->dstPathLength, fileName.data, fileName.len);
		data->dstPathLength += (u32)fileName.len;
	}

	if(fileInfo->flags & OsFileInfo_Directory)
	{
		data->dstPathBuffer[data->dstPathLength] = '/';
		++data->dstPathLength;
		data->createdDir = os_mkdir(data->os, data->dstPrefix, make_str(data->dstPathBuffer, data->dstPathLength));
		os_file_find_matching(data->os, fileInfo->prefix, fileInfo->path, STR("*"), copy_dir_content, data);
		data->dstPathLength = oldDstPathLength;
	}
	else
	{
		const Str dstPath = make_str(data->dstPathBuffer, data->dstPathLength);

		if(!data->createdDir)
		{
			os_mkdir(data->os, data->dstPrefix, path_dir(dstPath));
			data->createdDir = true;
		}

		data->success &= os_file_copy(data->os, fileInfo->prefix, fileInfo->path, data->dstPrefix, dstPath);
	}

	data->dstPathLength = oldDstPathLength;

	return true;
}

b32 CALL os_file_copy_recursive(const OsInterface* os,
                                OsPath       srcPrefix,
                                Str                srcPath,
                                OsPath       dstPrefix,
                                Str                dstPath)
{
	OsFileInfo srcFileInfo;
	OsFileInfo dstFileInfo;

	if(!os_file_find(os, srcPrefix, srcPath, &srcFileInfo))
		return false;

	if(os_file_find(os, dstPrefix, dstPath, &dstFileInfo) && (dstFileInfo.flags & OsFileInfo_Directory) == 0)
		return false;

	if(srcFileInfo.flags & OsFileInfo_Directory)
	{
		CopyDirectoryContentData data;

		if(dstPath.len >= ARRAY_COUNT(data.dstPathBuffer))
			return false;

		data.os            = os;
		data.success       = true;
		data.createdDir    = false;
		data.dstPrefix     = dstPrefix;
		data.dstPathLength = (u32)dstPath.len;
		mem_copy(data.dstPathBuffer, dstPath.data, dstPath.len);

		copy_dir_content(&srcFileInfo, &data);

		return data.success;
	}

	return os_file_copy(os, srcFileInfo.prefix, srcFileInfo.path, dstFileInfo.prefix, dstFileInfo.path);
}

Str CALL os_filename_make_valid(Str name, b32 allowSpaces, StrBuf* buffer)
{
	u8* chars = str_push_raw(buffer, name.len);

	if(!chars)
		return (Str){0};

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
			   (ascii_is_space(name.data[i]) && name.data[i] != ' ') ||
			   (!allowSpaces && ascii_is_space(name.data[i])))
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
		if(ascii_is_space(name.data[0]))
			chars[0] = '_';

		if(ascii_is_space(name.data[name.len - 1]) || name.data[name.len - 1] == '.')
			chars[name.len - 1] = '_';
	}

	return make_str(chars, name.len);
}

static void cfg_set_mem_from_str(Str value, OsCfg* config)
{
	usize factor;

	switch(ascii_upper(value.data[value.len - 1]))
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

	StrToNumErr error;
	const u64   memory = str_to_u64(value, 0, &error);

	if(error == StrToNum_NoError)
		config->memory = memory * factor;
}

static b32 cfg_set_value(Str key, Str value, OsCfg* config)
{
	if(str_ieq(key, STR("Memory")))
	{
		cfg_set_mem_from_str(value, config);
	}
	else if(str_ieq(key, STR("App")))
	{
		const usize length = MIN(ARRAY_COUNT(config->appNameBuffer), value.len);
		mem_copy(config->appNameBuffer, value.data, length);
		config->app = make_str(config->appNameBuffer, length);
	}
	else if(str_ieq(key, STR("Renderer")))
	{
		const usize length = MIN(ARRAY_COUNT(config->rendererNameBuffer), value.len);
		mem_copy(config->rendererNameBuffer, value.data, length);
		config->renderer = make_str(config->rendererNameBuffer, length);
	}
	else
	{
		return false;
	}

	return true;
}

static void cfg_read_file(const OsInterface* os, const OsFileInfo* fileInfo, OsCfg* config)
{
	OsFileHandle file = os_file_open(os, fileInfo->prefix, fileInfo->path, OsFile_Read);

	if(!file.isValid)
		return;

	u8        fileContentBuffer[512];
	const u64 fileContentSize  = MIN(ARRAY_COUNT(fileContentBuffer), fileInfo->size);
	const b32 readSuccessful   = os_file_read(os, &file, fileContentBuffer, fileContentSize);
	os_file_close(os, &file);

	if(!readSuccessful)
		return;

	Str unparsed = make_str(fileContentBuffer, fileContentSize);

	while(unparsed.len > 0)
	{
		const isize  endOfLinePos = str_find(unparsed, STR("\n"));
		const Str    line         = make_str(unparsed.data, endOfLinePos < 0 ? unparsed.len : (usize)endOfLinePos);
		const isize  eqPos        = str_find(line, STR("="));

		if(eqPos > 0){
			Str    k = str_trim(str_left(line, (usize)eqPos));
			Str    v = str_trim(str_mid(line, (usize)eqPos + 1, line.len - (usize)eqPos));

			if(k.len > 0 && v.len > 0)
				cfg_set_value(k, v, config);
		}

		unparsed = str_mid(unparsed, line.len + 1, unparsed.len);
	}
}

static void cfg_read_args(int* argc, char*** argv, OsCfg* config)
{
	const Str argPrefix = STR("--");

	for(int i = 1; i < *argc; ++i)
	{
		Str arg = str_ltrim(str_from_cstr((*argv)[i]));

		if(!str_prefix(arg, argPrefix))
			continue;

		arg = str_mid(arg, argPrefix.len, arg.len - argPrefix.len);
		const isize eqPos = str_find(arg, STR("="));

		if(eqPos < 0)
			continue;

		const Str    key   = str_trim(str_mid(arg, 0, (usize)eqPos));
		const Str    value = str_trim(str_mid(arg, (usize)eqPos + 1, arg.len - (usize)eqPos - 1));

		if(cfg_set_value(key, value, config))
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

void CALL os_cfg_read(const OsInterface* os,
                      int*               argc,
                      char***            argv,
                      const OsFileInfo*  configFile,
                      OsCfg*             config)
{
	// Read config file if one exists

	OsFileInfo fileInfo;

	if((configFile && os_file_find(os, configFile->prefix, configFile->path, &fileInfo)))
		cfg_read_file(os, &fileInfo, config);

	// Check command line options

	if(argc && argv)
		cfg_read_args(argc, argv, config);
}

b32 CALL os_cfg_write(const OsInterface* os, const OsCfg* config)
{
	os_mkdir(os, OsPath_User, STR(""));
	OsFileHandle file = os_file_open(os, OsPath_User, STR("init.cfg"), OsFile_WriteTruncate);

	if(!file.isValid)
		return false;

	u8     bufferData[512];
	StrBuf buffer = STR_BUF(bufferData);

	if(config->memory > 0)
	{
		str_push(&buffer, STR("Memory="));

		if(config->memory % GIGABYTES(1) == 0)
		{
			str_from_u64(config->memory / GIGABYTES(1), 10, &buffer);
			str_push(&buffer, STR("G"));
		}
		else if(config->memory % MEGABYTES(1) == 0)
		{
			str_from_u64(config->memory / MEGABYTES(1), 10, &buffer);
			str_push(&buffer, STR("M"));
		}
		else
		{
			usize mem = MAX(os->pageSize, config->memory);
			str_from_u64(mem / KILOBYTES(1), 10, &buffer);
			str_push(&buffer, STR("K"));
		}

		str_push(&buffer, STR("\n"));
	}

	if(config->app.len > 0)
	{
		str_push(&buffer, STR("App="));
		str_push(&buffer, config->app);
		str_push(&buffer, STR("\n"));
	}

	if(config->renderer.len > 0)
	{
		str_push(&buffer, STR("Renderer="));
		str_push(&buffer, config->renderer);
		str_push(&buffer, STR("\n"));
	}

	const b32 success = os_file_write(os, &file, buffer.data, buffer.used);
	os_file_close(os, &file);

	return success;
}
