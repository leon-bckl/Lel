#include "platform.h"

#include "json.h"
#include "memory.h"
#include "string.h"

b8 gPlatformIsAbsolutePath(struct string Path){
#if PLATFORM_WINDOWS
	return Path.Size >= 2 && IsAlpha(Path.Data[0]) && Path.Data[1] == ':';
#elif PLATFORM_APPLE || PLATFORM_LINUX
	return Path.Size >= 1 && Path.Data[0] == '/';
#else
	#error PlatformIsAbsolutePath needs to be implemented
	return false;
#endif
}

static int CheckRelativePath(struct string Path){
	int Level = 0; // Incremented when path advances (A/B) and decremented when path goes backwards (A/..)
	int MinLevel = 0;

	while(Path.Size > 0){
		// Skip initial path separators
		while(Path.Size > 0 &&
			  (Path.Data[0] == '/'
#if PLATFORM_WINDOWS
			  || Path.Data[0] == '\\'
#endif
			  )){
			++Path.Data;
			--Path.Size;
		}

		struct string Segment = MakeString(Path.Data, 0);

		// Find next segment
		while(Path.Size > 0 &&
			  (Path.Data[0] != '/'
#if PLATFORM_WINDOWS
			  && Path.Data[0] != '\\'
#endif
			  )){
			++Segment.Size;
			++Path.Data;
			--Path.Size;
		}

		if(Segment.Size == 2 && Segment.Data[0] == '.' && Segment.Data[1] == '.')
			--Level;
		else if(Segment.Size > 0 && (Segment.Size != 1 && Segment.Data[0] != '.'))
			++Level;

		MinLevel = MIN(MinLevel, Level);
	}

	return MinLevel < 0 ? MinLevel : Level;
}

b8 PlatformPathIsAccessible(const struct platform_file_info* FileInfo){
	// This is a platform-specific absolute path or the current working directory that can point anywhere and thus is always valid.
	if(FileInfo->Directory == PlatformDirectory_None || FileInfo->Directory == PlatformDirectory_Curr)
		return true;

	int PrefixLevel = CheckRelativePath(FileInfo->Prefix);
	int NameLevel   = CheckRelativePath(FileInfo->Name);

	if(PrefixLevel < 0) // Prefix is never allowed to go higher than base path
		return false;

	// Name ideally shouldn't contain any path separators but it might happen.
	// It is allowed to go back into the prefix which is checked by adding the values and checking if the result is not negative.
	return PrefixLevel + NameLevel >= 0;
}

void PlatformInitFileInfo(struct platform_file_info* FileInfo, platform_directory Directory, struct string RelativePath){
	FileInfo->Directory = Directory;
	FileInfo->Prefix = PathWithoutFileName(RelativePath);
	FileInfo->Name = FileNameFromPath(RelativePath);
	FileInfo->IsDirectory = false;
	FileInfo->Size = 0;
	FileInfo->LastModified = 0;
}
