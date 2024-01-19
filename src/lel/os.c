#include "os.h"
#include "string.h"

i32 CALL OsCompareDateTime(const struct os_date_time* A, const struct os_date_time* B)
{
	if(A->Year < B->Year)
		return -1;

	if(A->Year > B->Year)
		return 1;

	if(A->Month < B->Month)
		return -1;

	if(A->Month > B->Month)
		return 1;

	if(A->Day < B->Day)
		return -1;

	if(A->Day > B->Day)
		return 1;

	if(A->Day < B->Day)
		return -1;

	if(A->Day > B->Day)
		return 1;

	if(A->Hour < B->Hour)
		return -1;

	if(A->Hour > B->Hour)
		return 1;

	if(A->Minute < B->Minute)
		return -1;

	if(A->Minute > B->Minute)
		return 1;

	if(A->Second < B->Second)
		return -1;

	if(A->Second > B->Second)
		return 1;

	if(A->Millisecond < B->Millisecond)
		return -1;

	if(A->Millisecond > B->Millisecond)
		return 1;

	return 0;
}

b32 CALL OsIsAbsolutePath(struct string Path)
{
#if OS_WINDOWS
	return Path.Length >= 2 && ((ASCIIIsAlpha(Path.Data[0]) && Path.Data[1] == ':') || (Path.Data[0] == '\\' && Path.Data[1] == '\\'));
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
	b32                              Success;
};

static OS_FILE_INFO_CALLBACK(OsDeleteDirectoryContent)
{
	struct delete_directory_content_data* Data = UserData;

	if(FileInfo->Flags & FileInfo_Directory)
		Data->Os->FindMatchingFiles(FileInfo->Prefix, FileInfo->Path, STR("*"), OsDeleteDirectoryContent, Data);

	Data->Success &= Data->Os->DeleteFile(FileInfo->Prefix, FileInfo->Path);

	return true;
}

b32 CALL OsDeleteFileOrDirectory(const struct os_interface* Os, enum_os_dir_prefix Prefix, struct string Path)
{
	struct os_file_info FileInfo;

	if(!Os->FindFile(Prefix, Path, &FileInfo))
		return true;

	struct delete_directory_content_data Data;
	Data.Os = Os;
	Data.Success = true;

	OsDeleteDirectoryContent(&FileInfo, &Data);

	return Data.Success;
}

struct copy_directory_content_data{
	const struct os_interface* Os;
	b32                              Success;
	b32                              CreatedDir;
	enum_os_dir_prefix         DstPrefix;
	u32                              DstPathLength;
	u8                               DstPathBuffer[MAX_PATH_LENGTH];
};

static OS_FILE_INFO_CALLBACK(OsCopyDirectoryContent)
{
	struct string FileName = FileNameFromPath(FileInfo->Path);
	ASSERT(FileName.Length > 0);
	struct copy_directory_content_data* Data = UserData;
	ASSERT(Data->DstPathLength > 0);

	if(Data->DstPathLength + FileName.Length + 1 >= ARRAY_COUNT(Data->DstPathBuffer))
	{
		Data->Success = false;
		return true;
	}

	u32 OldDstPathLength = Data->DstPathLength;

	// Rename copied file or directory to destination if destination does not end with '/'
	if(IsPathSeparator(Data->DstPathBuffer[Data->DstPathLength - 1]))
	{
		CopyMemory(Data->DstPathBuffer + Data->DstPathLength, FileName.Data, FileName.Length);
		Data->DstPathLength += (u32)FileName.Length;
	}

	if(FileInfo->Flags & FileInfo_Directory)
	{
		Data->DstPathBuffer[Data->DstPathLength] = '/';
		++Data->DstPathLength;
		Data->CreatedDir = Data->Os->CreateDirectory(Data->DstPrefix, MakeString(Data->DstPathBuffer, Data->DstPathLength));
		Data->Os->FindMatchingFiles(FileInfo->Prefix, FileInfo->Path, STR("*"), OsCopyDirectoryContent, Data);
		Data->DstPathLength = OldDstPathLength;
	}
	else
	{
		struct string DstPath = MakeString(Data->DstPathBuffer, Data->DstPathLength);

		if(!Data->CreatedDir)
		{
			Data->Os->CreateDirectory(Data->DstPrefix, PathWithoutFileName(DstPath));
			Data->CreatedDir = true;
		}

		Data->Success &= Data->Os->CopyFile(FileInfo->Prefix, FileInfo->Path, Data->DstPrefix, DstPath);
	}

	Data->DstPathLength = OldDstPathLength;

	return true;
}

b32 CALL OsCopyFileOrDirectory(const struct os_interface* Os, enum_os_dir_prefix SrcPrefix, struct string SrcPath, enum_os_dir_prefix DstPrefix, struct string DstPath)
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

		Data.Os = Os;
		Data.Success = true;
		Data.CreatedDir = false;
		Data.DstPrefix = DstPrefix;
		Data.DstPathLength = (u32)DstPath.Length;
		CopyMemory(Data.DstPathBuffer, DstPath.Data, DstPath.Length);

		OsCopyDirectoryContent(&SrcFileInfo, &Data);

		return Data.Success;
	}

	return Os->CopyFile(SrcFileInfo.Prefix, SrcFileInfo.Path, DstFileInfo.Prefix, DstFileInfo.Path);
}

static void ParseConfigMemory(struct string Value, struct os_init_config* Config)
{
	usize Factor;

	switch(Latin1ToUpper(Value.Data[Value.Length - 1]))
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
	u64 Memory = StringToU64(Value, 0, &Error);

	if(Error == StringToNumberError_NoError)
		Config->Memory = Memory * Factor;
}

void CALL OsReadInitConfig(const struct os_interface* Os,
                           int* argc,
                           char*** argv,
                           const struct os_file_info* ConfigFile,
                           struct os_init_config* Config)
{
	// Read config file if one exists

	struct os_file_info FileInfo;

	if((ConfigFile && Os->FindFile(ConfigFile->Prefix, ConfigFile->Path, &FileInfo)))
	{
		struct os_file_handle File = Os->OpenFile(FileInfo.Prefix, FileInfo.Path, OsFile_Read);

		if(File.IsValid)
		{
			u8 FileContentBuffer[512];
			usize FileContentSize = MIN(ARRAY_COUNT(FileContentBuffer), FileInfo.Size);

			if(Os->ReadFile(&File, FileContentBuffer, FileContentSize)){
				struct string Unparsed = MakeString(FileContentBuffer, FileContentSize);

				while(Unparsed.Length > 0)
				{
					isize LineLength = FindStringIndex(Unparsed, STR("\n"));

					if(LineLength < 0)
						LineLength = (isize)Unparsed.Length;

					struct string Line = MakeString(Unparsed.Data, (usize)LineLength);
					isize Eq = FindStringIndex(Line, STR("="));

					if(Eq > 0){
						struct string Key = TrimString(StringLeft(Line, (usize)Eq));
						struct string Value = TrimString(Substring(Line, (usize)Eq + 1, Line.Length - (usize)Eq));

						if(Key.Length > 0 && Value.Length > 0)
						{
							if(StringsAreEqualCaseInsensitive(Key, STR("Memory")))
							{
								ParseConfigMemory(Value, Config);
							}
							else if(StringsAreEqualCaseInsensitive(Key, STR("App")))
							{
								usize Length = MIN(ARRAY_COUNT(Config->AppNameBuffer), Value.Length);
								CopyMemory(Config->AppNameBuffer, Value.Data, Length);
								Config->App = MakeString(Config->AppNameBuffer, Length);
							}
							else if(StringsAreEqualCaseInsensitive(Key, STR("Renderer")))
							{
								usize Length = MIN(ARRAY_COUNT(Config->RendererNameBuffer), Value.Length);
								CopyMemory(Config->RendererNameBuffer, Value.Data, Length);
								Config->Renderer = MakeString(Config->RendererNameBuffer, Length);
							}
							else if(StringsAreEqualCaseInsensitive(Key, STR("DebugLog")))
							{
								Config->DebugLog = StringsAreEqualCaseInsensitive(Value, STR("true")) || StringToU64(Value, 0, NULL) == 1;
							}
						}
					}

					Unparsed = Substring(Unparsed, LineLength + 1, Unparsed.Length);
				}
			}

			Os->CloseFile(&File);
		}
	}

	// Check command line options

	if(argc && argv)
	{
		struct string MemoryArg = STR("--memory=");
		struct string AppArg = STR("--app=");
		struct string RendererArg = STR("--renderer=");
		struct string DebugLogArg = STR("--debug-log");

		for(int i = 1; i < *argc; ++i)
		{
			struct string Arg = StringFromCString((*argv)[i]);
			b32 FoundArg = false;

			if(StringStartsWithCaseInsensitive(Arg, MemoryArg))
			{
				ParseConfigMemory(TrimString(Substring(Arg, MemoryArg.Length, Arg.Length - MemoryArg.Length)), Config);
				FoundArg = true;
			}
			else if(StringStartsWithCaseInsensitive(Arg, AppArg))
			{
				Config->App = TrimString(Substring(Arg, AppArg.Length, Arg.Length - AppArg.Length));
				FoundArg = true;
			}
			else if(StringStartsWithCaseInsensitive(Arg, RendererArg))
			{
				Config->Renderer = TrimString(Substring(Arg, RendererArg.Length, Arg.Length - RendererArg.Length));
				FoundArg = true;
			}
			else if(StringStartsWithCaseInsensitive(Arg, DebugLogArg))
			{
				Config->DebugLog = true;
				FoundArg = true;
			}

			if(FoundArg)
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
}

b32 CALL OsWriteInitConfig(const struct os_interface* Os, const struct os_init_config* Config)
{
	Os->CreateDirectory(OsDirPrefix_User, STR(""));
	struct os_file_handle File = Os->OpenFile(OsDirPrefix_User, STR("init.cfg"), OsFile_WriteTruncate);

	if(!File.IsValid)
		return false;

	u8 BufferData[512];
	struct string_buffer Buffer = STR_BUFFER(BufferData);

	StringBufferPush(&Buffer, STR("DebugLog="));
	StringBufferPush(&Buffer, Config->DebugLog ? STR("true") : STR("false"));
	StringBufferPush(&Buffer, STR("\n"));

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

	b32 Success = Os->WriteFile(&File, Buffer.Data, Buffer.Used);
	Os->CloseFile(&File);

	return Success;
}
