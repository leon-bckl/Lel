#include "platform.h"
#include "string.h"

b32 CALL PlatformIsAbsolutePath(struct string Path){
#if PLATFORM_WINDOWS
	return Path.Length >= 2 && IsAlpha(Path.Data[0]) && Path.Data[1] == ':';
#elif PLATFORM_APPLE || PLATFORM_LINUX
	return Path.Length >= 1 && Path.Data[0] == '/';
#else
	#error "PlatformIsAbsolutePath needs to be implemented"
	return false;
#endif
}

b32 PlatformIsSaveRelativePath(struct string Path){
	i32 Level = 0; // Incremented when path advances (A/B) and decremented when path goes backwards (A/..)

	while(Path.Length > 0){
		// Skip initial path separators
		while(Path.Length > 0 && IsPathSeparator(Path.Data[0])){
			++Path.Data;
			--Path.Length;
		}

		struct string Segment = MakeString(Path.Data, 0);

		// Find next segment
		while(Path.Length > 0 && !IsPathSeparator(Path.Data[0])){
			++Segment.Length;
			++Path.Data;
			--Path.Length;
		}

		if(Segment.Length == 2 && Segment.Data[0] == '.' && Segment.Data[1] == '.')
			--Level;
		else if(Segment.Length > 0 && (Segment.Length != 1 && Segment.Data[0] != '.'))
			++Level;

		if(Level < 0)
			return false;
	}

	return true;
}

void CALL PlatformInitFileInfo(struct platform_file_info* FileInfo, enum_platform_directory Directory, struct string RelativePath){
	FileInfo->Directory = Directory;
	FileInfo->Path = RelativePath;
	FileInfo->IsDirectory = false;
	FileInfo->Size = 0;
	FileInfo->LastModified = 0;
}

struct delete_directory_content_data{
	const struct platform_interface* Platform;
	b32                              Success;
};

static PLATFORM_FILE_INFO_CALLBACK(PlatformDeleteDirectoryContent){
	struct delete_directory_content_data* Data = UserData;

	if(FileInfo->IsDirectory)
		PlatformDeleteFileOrDirectory(Data->Platform, FileInfo->Directory, FileInfo->Path);

	Data->Success &= Data->Platform->DeleteFile(FileInfo->Directory, FileInfo->Path);

	return true;
}

b32 CALL PlatformDeleteFileOrDirectory(const struct platform_interface* Platform, enum_platform_directory Directory, struct string Path){
	struct platform_file_info FileInfo;

	if(!Platform->FindFile(Directory, Path, &FileInfo))
		return false;

	if(FileInfo.IsDirectory){
		struct delete_directory_content_data Data;

		Data.Platform = Platform;
		Data.Success = true;
		Platform->FindMatchingFiles(Directory, Path, STR("*"), PlatformDeleteDirectoryContent, &Data);

		return Data.Success && Platform->DeleteFile(FileInfo.Directory, FileInfo.Path);
	}

	return Platform->DeleteFile(FileInfo.Directory, FileInfo.Path);
}

b32 CALL PlatformCopyFileOrDirectory(const struct platform_interface* Platform, enum_platform_directory SrcDir, struct string SrcPath, enum_platform_directory DstDir, struct string DstPath){
	struct platform_file_info SrcFileInfo;
	struct platform_file_info DstFileInfo;

	if(!Platform->FindFile(SrcDir, SrcPath, &SrcFileInfo))
		return false;

	if(Platform->FindFile(DstDir, DstPath, &DstFileInfo))
		return false;

	PlatformInitFileInfo(&DstFileInfo, DstDir, DstPath);

	if(SrcFileInfo.IsDirectory){
		return false;
	}

	return Platform->CopyFile(SrcFileInfo.Directory, SrcFileInfo.Path, DstFileInfo.Directory, DstFileInfo.Path);
}
