#include "platform.h"
#include "string.h"

b32 CALL PlatformIsAbsolutePath(struct string Path)
{
#if PLATFORM_WINDOWS
	return Path.Length >= 2 && ASCIIIsAlpha(Path.Data[0]) && Path.Data[1] == ':';
#elif PLATFORM_APPLE || PLATFORM_LINUX
	return Path.Length >= 1 && Path.Data[0] == '/';
#else
	#error "PlatformIsAbsolutePath needs to be implemented"
	return false;
#endif
}

b32 CALL PlatformIsSafeRelativePath(struct string Path)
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
	const struct platform_interface* Platform;
	b32                              Success;
};

static PLATFORM_FILE_INFO_CALLBACK(PlatformDeleteDirectoryContent)
{
	struct delete_directory_content_data* Data = UserData;

	if(FileInfo->Flags & FileInfo_Directory)
		Data->Platform->FindMatchingFiles(FileInfo->Prefix, FileInfo->Path, STR("*"), PlatformDeleteDirectoryContent, Data);

	Data->Success &= Data->Platform->DeleteFile(FileInfo->Prefix, FileInfo->Path);

	return true;
}

b32 CALL PlatformDeleteFileOrDirectory(const struct platform_interface* Platform, enum_platform_dir_prefix Prefix, struct string Path)
{
	struct platform_file_info FileInfo;

	if(!Platform->FindFile(Prefix, Path, &FileInfo))
		return true;

	struct delete_directory_content_data Data;
	Data.Platform = Platform;
	Data.Success = true;

	PlatformDeleteDirectoryContent(&FileInfo, &Data);

	return Data.Success;
}

struct copy_directory_content_data{
	const struct platform_interface* Platform;
	b32                              Success;
	b32                              CreatedDir;
	enum_platform_dir_prefix         DstPrefix;
	u32                              DstPathLength;
	u8                               DstPathBuffer[MAX_PATH_LENGTH];
};

static PLATFORM_FILE_INFO_CALLBACK(PlatformCopyDirectoryContent)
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
		Data->CreatedDir = Data->Platform->CreateDirectory(Data->DstPrefix, MakeString(Data->DstPathBuffer, Data->DstPathLength));
		Data->Platform->FindMatchingFiles(FileInfo->Prefix, FileInfo->Path, STR("*"), PlatformCopyDirectoryContent, Data);
		Data->DstPathLength = OldDstPathLength;
	}
	else
	{
		struct string DstPath = MakeString(Data->DstPathBuffer, Data->DstPathLength);

		if(!Data->CreatedDir)
		{
			Data->Platform->CreateDirectory(Data->DstPrefix, PathWithoutFileName(DstPath));
			Data->CreatedDir = true;
		}

		Data->Success &= Data->Platform->CopyFile(FileInfo->Prefix, FileInfo->Path, Data->DstPrefix, DstPath);
	}

	Data->DstPathLength = OldDstPathLength;

	return true;
}

b32 CALL PlatformCopyFileOrDirectory(const struct platform_interface* Platform, enum_platform_dir_prefix SrcPrefix, struct string SrcPath, enum_platform_dir_prefix DstPrefix, struct string DstPath)
{
	struct platform_file_info SrcFileInfo;
	struct platform_file_info DstFileInfo;

	if(!Platform->FindFile(SrcPrefix, SrcPath, &SrcFileInfo))
		return false;

	if(Platform->FindFile(DstPrefix, DstPath, &DstFileInfo) && (DstFileInfo.Flags & FileInfo_Directory) == 0)
		return false;

	if(SrcFileInfo.Flags & FileInfo_Directory)
	{
		struct copy_directory_content_data Data;

		if(DstPath.Length >= ARRAY_COUNT(Data.DstPathBuffer))
			return false;

		Data.Platform = Platform;
		Data.Success = true;
		Data.CreatedDir = false;
		Data.DstPrefix = DstPrefix;
		Data.DstPathLength = (u32)DstPath.Length;
		CopyMemory(Data.DstPathBuffer, DstPath.Data, DstPath.Length);

		PlatformCopyDirectoryContent(&SrcFileInfo, &Data);

		return Data.Success;
	}

	return Platform->CopyFile(SrcFileInfo.Prefix, SrcFileInfo.Path, DstFileInfo.Prefix, DstFileInfo.Path);
}
