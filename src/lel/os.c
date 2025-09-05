#include "os.h"
#include "memory.h"
#include "string.h"

i32 CALL OsCompareDateTime(const struct os_date_time* A, const struct os_date_time* B)
{
	if(A->Year != B->Year)
	{
		if(A->Year < B->Year)
			return -1;

		return 1;
	}
	else if(A->Month != B->Month)
	{
		if(A->Month < B->Month)
			return -1;

		return 1;
	}
	else if(A->Day != B->Day)
	{
		if(A->Day < B->Day)
			return -1;

		return 1;
	}
	else if(A->Hour != B->Hour)
	{
		if(A->Hour < B->Hour)
			return -1;

		return 1;
	}
	else if(A->Minute != B->Minute)
	{
		if(A->Minute < B->Minute)
			return -1;

		return 1;
	}
	else if(A->Second != B->Second)
	{
		if(A->Second < B->Second)
			return -1;

		return 1;
	}
	else if(A->Millisecond != B->Millisecond)
	{
		if(A->Millisecond < B->Millisecond)
			return -1;

		return 1;
	}

	return 0;
}

b32 CALL OsIsAbsolutePath(struct string Path)
{
#if OS_WINDOWS
	return Path.Length >= 2 && ((AsciiIsAlpha(Path.Data[0]) && Path.Data[1] == ':') || (Path.Data[0] == '\\' && Path.Data[1] == '\\'));
#elif OS_APPLE || OS_LINUX
	return Path.Length >= 1 && Path.Data[0] == '/';
#else
	#error "OsIsAbsolutePath needs to be implemented"
	return false;
#endif
}

b32 CALL OsIsSafeRelativePath(struct string Path)
{
	i32 Level = 0; // Incremented when path advances (A/B) and decremented when path goes backwards (A/..)

	while(Path.Length > 0)
	{
		// Skip initial path separators
		while(Path.Length > 0 && IsPathSeparator(Path.Data[0]))
		{
			++Path.Data;
			--Path.Length;
		}

		struct string Segment = MakeString(Path.Data, 0);

		// Find next segment
		while(Path.Length > 0 && !IsPathSeparator(Path.Data[0]))
		{
			++Segment.Length;
			++Path.Data;
			--Path.Length;
		}

		if(Segment.Length == 2 && Segment.Data[0] == '.' && Segment.Data[1] == '.')
			--Level;
		else if(Segment.Length > 0 && (Segment.Data[0] != '.' || Segment.Length > 1))
			++Level;

		if(Level < 0)
			return false;
	}

	return true;
}

struct delete_directory_content_data{
	const struct os_interface* Os;
	b32                        Success;
};

static OS_FILE_INFO_CALLBACK(OsDeleteDirectoryContent)
{
	struct delete_directory_content_data* Data = UserData;

	if(FileInfo->Flags & FileInfo_Directory)
		Data->Os->FindMatchingFiles(FileInfo->Prefix, FileInfo->Path, STR("*"), OsDeleteDirectoryContent, Data);

	Data->Success &= Data->Os->DeleteFile(FileInfo->Prefix, FileInfo->Path);

	return true;
}

b32 CALL OsDeleteFileOrDirectory(const struct os_interface* Os, enum_os_path_prefix Prefix, struct string Path)
{
	struct os_file_info FileInfo;

	if(!Os->FindFile(Prefix, Path, &FileInfo))
		return true;

	struct delete_directory_content_data Data;
	Data.Os      = Os;
	Data.Success = true;

	OsDeleteDirectoryContent(&FileInfo, &Data);

	return Data.Success;
}

struct copy_directory_content_data{
	const struct os_interface* Os;
	b32                        Success;
	b32                        CreatedDir;
	enum_os_path_prefix        DstPrefix;
	u32                        DstPathLength;
	u8                         DstPathBuffer[MAX_PATH_LENGTH];
};

static OS_FILE_INFO_CALLBACK(OsCopyDirectoryContent)
{
	const struct string FileName = PathFileName(FileInfo->Path);
	ASSERT(FileName.Length > 0);
	struct copy_directory_content_data* Data = UserData;
	ASSERT(Data->DstPathLength > 0);

	if(Data->DstPathLength + FileName.Length + 1 >= ARRAY_COUNT(Data->DstPathBuffer))
	{
		Data->Success = false;
		return true;
	}

	const u32 OldDstPathLength = Data->DstPathLength;

	// Rename copied file or directory to destination if destination does not end with '/'
	if(IsPathSeparator(Data->DstPathBuffer[Data->DstPathLength - 1]))
	{
		MemoryCopy(Data->DstPathBuffer + Data->DstPathLength, FileName.Data, FileName.Length);
		Data->DstPathLength += (u32)FileName.Length;
	}

	if(FileInfo->Flags & FileInfo_Directory)
	{
		Data->DstPathBuffer[Data->DstPathLength] = '/';
		++Data->DstPathLength;
		Data->CreatedDir = Data->Os->MakeDirectory(Data->DstPrefix, MakeString(Data->DstPathBuffer, Data->DstPathLength));
		Data->Os->FindMatchingFiles(FileInfo->Prefix, FileInfo->Path, STR("*"), OsCopyDirectoryContent, Data);
		Data->DstPathLength = OldDstPathLength;
	}
	else
	{
		const struct string DstPath = MakeString(Data->DstPathBuffer, Data->DstPathLength);

		if(!Data->CreatedDir)
		{
			Data->Os->MakeDirectory(Data->DstPrefix, PathWithoutFileName(DstPath));
			Data->CreatedDir = true;
		}

		Data->Success &= Data->Os->CopyFile(FileInfo->Prefix, FileInfo->Path, Data->DstPrefix, DstPath);
	}

	Data->DstPathLength = OldDstPathLength;

	return true;
}

b32 CALL OsCopyFileOrDirectory(const struct os_interface* Os, enum_os_path_prefix SrcPrefix, struct string SrcPath, enum_os_path_prefix DstPrefix, struct string DstPath)
{
	struct os_file_info SrcFileInfo;
	struct os_file_info DstFileInfo;

	if(!Os->FindFile(SrcPrefix, SrcPath, &SrcFileInfo))
		return false;

	if(Os->FindFile(DstPrefix, DstPath, &DstFileInfo) && (DstFileInfo.Flags & FileInfo_Directory) == 0)
		return false;

	if(SrcFileInfo.Flags & FileInfo_Directory)
	{
		struct copy_directory_content_data Data;

		if(DstPath.Length >= ARRAY_COUNT(Data.DstPathBuffer))
			return false;

		Data.Os            = Os;
		Data.Success       = true;
		Data.CreatedDir    = false;
		Data.DstPrefix     = DstPrefix;
		Data.DstPathLength = (u32)DstPath.Length;
		MemoryCopy(Data.DstPathBuffer, DstPath.Data, DstPath.Length);

		OsCopyDirectoryContent(&SrcFileInfo, &Data);

		return Data.Success;
	}

	return Os->CopyFile(SrcFileInfo.Prefix, SrcFileInfo.Path, DstFileInfo.Prefix, DstFileInfo.Path);
}

struct string CALL OsMakeValidDirectoryOrFileName(struct string Name,
                                                  b32 AllowSpaces,
                                                  struct string_buffer* Buffer)
{
	u8* Chars = StringBufferPushRaw(Buffer, Name.Length);

	if(!Chars)
		return (struct string){0};

	for(u32 i = 0; i < Name.Length; ++i)
	{
		switch(Name.Data[i])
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
			Chars[i] = '_';
			break;
		default:
			if((Name.Data[i] <= 0x1F) ||
			   (AsciiIsWhitespace(Name.Data[i]) && Name.Data[i] != ' ') ||
			   (!AllowSpaces && AsciiIsWhitespace(Name.Data[i])))
			{
				Chars[i] = '_';
			}
			else
			{
				Chars[i] = Name.Data[i];
			}
		}
	}

	// File names should not start or end with whitespace
	if(Name.Length >= 1)
	{
		if(AsciiIsWhitespace(Name.Data[0]))
			Chars[0] = '_';

		if(AsciiIsWhitespace(Name.Data[Name.Length - 1]) || Name.Data[Name.Length - 1] == '.')
			Chars[Name.Length - 1] = '_';
	}

	return MakeString(Chars, Name.Length);
}

static void SetConfigMemoryFromString(struct string Value, struct os_init_config* Config)
{
	usize Factor;

	switch(AsciiToUpper(Value.Data[Value.Length - 1]))
	{
	case 'K':
		Factor = KILOBYTES(1);
		break;
	case 'M':
		Factor = MEGABYTES(1);
		break;
	case 'G':
		Factor = GIGABYTES(1);
		break;
	default:
		Factor = 1;
	}

	enum_string_to_number_error Error;
	const u64                   Memory = StringToU64(Value, 0, &Error);

	if(Error == StringToNumberError_NoError)
		Config->Memory = Memory * Factor;
}

static b32 SetConfigValue(struct string Key, struct string Value, struct os_init_config* Config)
{
	if(StringEqualCaseInsensitive(Key, STR("Memory")))
	{
		SetConfigMemoryFromString(Value, Config);
	}
	else if(StringEqualCaseInsensitive(Key, STR("App")))
	{
		const usize Length = MIN(ARRAY_COUNT(Config->AppNameBuffer), Value.Length);
		MemoryCopy(Config->AppNameBuffer, Value.Data, Length);
		Config->App = MakeString(Config->AppNameBuffer, Length);
	}
	else if(StringEqualCaseInsensitive(Key, STR("Renderer")))
	{
		const usize Length = MIN(ARRAY_COUNT(Config->RendererNameBuffer), Value.Length);
		MemoryCopy(Config->RendererNameBuffer, Value.Data, Length);
		Config->Renderer = MakeString(Config->RendererNameBuffer, Length);
	}
	else
	{
		return false;
	}

	return true;
}

static void ReadConfigFromFile(const struct os_interface* Os, const struct os_file_info* FileInfo, struct os_init_config* Config)
{
	struct os_file_handle File = Os->OpenFile(FileInfo->Prefix, FileInfo->Path, OsFile_Read);

	if(!File.IsValid)
		return;

	u8        FileContentBuffer[512];
	const u64 FileContentSize = MIN(ARRAY_COUNT(FileContentBuffer), FileInfo->Size);
	const b32 ReadSuccessful = Os->ReadFile(&File, FileContentBuffer, FileContentSize);
	Os->CloseFile(&File);

	if(!ReadSuccessful)
		return;

	struct string Unparsed = MakeString(FileContentBuffer, FileContentSize);

	while(Unparsed.Length > 0)
	{
		const isize         EndOfLinePos = StringFind(Unparsed, STR("\n"));
		const struct string Line         = MakeString(Unparsed.Data, EndOfLinePos < 0 ? Unparsed.Length : (usize)EndOfLinePos);
		const isize         EqPos        = StringFind(Line, STR("="));

		if(EqPos > 0){
			struct string Key   = StringTrim(StringLeft(Line, (usize)EqPos));
			struct string Value = StringTrim(StringMid(Line, (usize)EqPos + 1, Line.Length - (usize)EqPos));

			if(Key.Length > 0 && Value.Length > 0)
				SetConfigValue(Key, Value, Config);
		}

		Unparsed = StringMid(Unparsed, Line.Length + 1, Unparsed.Length);
	}
}

static void InitConfigFromArgs(int* argc, char*** argv, struct os_init_config* Config)
{
	const struct string ArgPrefix = STR("--");

	for(int i = 1; i < *argc; ++i)
	{
		struct string Arg = StringTrimLeft(StringFromCString((*argv)[i]));

		if(!StringStartsWith(Arg, ArgPrefix))
			continue;

		Arg = StringMid(Arg, ArgPrefix.Length, Arg.Length - ArgPrefix.Length);
		const isize EqPos = StringFind(Arg, STR("="));

		if(EqPos < 0)
			continue;

		const struct string Key   = StringTrim(StringMid(Arg, 0, (usize)EqPos));
		const struct string Value = StringTrim(StringMid(Arg, (usize)EqPos + 1, Arg.Length - (usize)EqPos - 1));

		if(SetConfigValue(Key, Value, Config))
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

void CALL OsReadInitConfig(const struct               os_interface* Os,
                           int*                       argc,
                           char***                    argv,
                           const struct os_file_info* ConfigFile,
                           struct                     os_init_config* Config)
{
	// Read config file if one exists

	struct os_file_info FileInfo;

	if((ConfigFile && Os->FindFile(ConfigFile->Prefix, ConfigFile->Path, &FileInfo)))
		ReadConfigFromFile(Os, &FileInfo, Config);

	// Check command line options

	if(argc && argv)
		InitConfigFromArgs(argc, argv, Config);
}

b32 CALL OsWriteInitConfig(const struct os_interface* Os, const struct os_init_config* Config)
{
	Os->MakeDirectory(OsPathPrefix_User, STR(""));
	struct os_file_handle File = Os->OpenFile(OsPathPrefix_User, STR("init.cfg"), OsFile_WriteTruncate);

	if(!File.IsValid)
		return false;

	u8                   BufferData[512];
	struct string_buffer Buffer = STR_BUFFER(BufferData);

	if(Config->Memory > 0)
	{
		StringBufferPush(&Buffer, STR("Memory="));

		if(Config->Memory % GIGABYTES(1) == 0)
		{
			U64ToString(Config->Memory / GIGABYTES(1), 10, &Buffer);
			StringBufferPush(&Buffer, STR("G"));
		}
		else if(Config->Memory % MEGABYTES(1) == 0)
		{
			U64ToString(Config->Memory / MEGABYTES(1), 10, &Buffer);
			StringBufferPush(&Buffer, STR("M"));
		}
		else
		{
			usize Mem = MAX(Os->PageSize, Config->Memory);
			U64ToString(Mem / KILOBYTES(1), 10, &Buffer);
			StringBufferPush(&Buffer, STR("K"));
		}

		StringBufferPush(&Buffer, STR("\n"));
	}

	if(Config->App.Length > 0)
	{
		StringBufferPush(&Buffer, STR("App="));
		StringBufferPush(&Buffer, Config->App);
		StringBufferPush(&Buffer, STR("\n"));
	}

	if(Config->Renderer.Length > 0)
	{
		StringBufferPush(&Buffer, STR("Renderer="));
		StringBufferPush(&Buffer, Config->Renderer);
		StringBufferPush(&Buffer, STR("\n"));
	}

	const b32 Success = Os->WriteFile(&File, Buffer.Data, Buffer.Used);
	Os->CloseFile(&File);

	return Success;
}
