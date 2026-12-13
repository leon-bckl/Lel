#include <Lel/lel.h>

#include <time.h>
#include <dlfcn.h>
#include <fcntl.h>
#include <stdio.h>
#include <signal.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <dirent.h>
#include <fnmatch.h>
#include <pthread.h>
#include <semaphore.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include <sys/sendfile.h>

// Globals

static struct version_info   LibraryVersion;

static struct platform_args  PlatformArgs;

static char                  DataDirectory[MAX_PATH_LENGTH];
static char                  UserDirectory[MAX_PATH_LENGTH];
static char                  SaveDirectory[MAX_PATH_LENGTH];
static char                  TempDirectory[MAX_PATH_LENGTH];
static char                  CurrDirectory[MAX_PATH_LENGTH];

static b32                   ExitRequested;
static volatile sig_atomic_t Interrupted;

struct task_data
{
	platform_task_callback* Callback;
	void*                   Data;
	b8                      CanBeWaitedFor;
};

#define MAX_TASKS 256

struct task_queue
{
	volatile u32     FirstTask;
	volatile u32     NumTasks;
	struct task_data Tasks[MAX_TASKS];
};

#define MAX_THREADS_PER_POOL 16

struct thread_pool
{
	u32               NumThreads;
	sem_t             ThreadSemaphore;
	sem_t             FinishTasksSemaphore;
	volatile u32      NumTasksCanBeWaitedFor;
	pthread_t         Threads[MAX_THREADS_PER_POOL];
	struct task_queue LowPriorityQueue;
	struct task_queue HighPriorityQueue;
};

static struct thread_pool MainThreadPool;
static struct task_queue  MainTaskQueue;

#define MAX_MUTEX_COUNT 32
static pthread_mutex_t  MutexMutex = PTHREAD_MUTEX_INITIALIZER; // Used to guard mutex creation/destruction code
static pthread_mutex_t  Mutexes[MAX_MUTEX_COUNT];
static pthread_mutex_t* AvailableMutexes[MAX_MUTEX_COUNT];
static u32              MutexCount;

// Helpers

static b8 concat_strings(char* Dst, size_t BufferSize, struct string Src)
{
	size_t DstLen = strlen(Dst);

	if(DstLen + Src.Length >= BufferSize)
		return false;

	strncat(Dst + DstLen, Src.Data, Src.Length);

	return true;
}

static b8 assemble_path(enum_platform_dir_prefix Directory, struct string Prefix, struct string FileName, char* Buffer, size_t BufferSize)
{
	const char* BasePath = NULL;

	switch(Directory)
	{
	case PlatformDirectory_None:
		BasePath = "";
		break;
	case PlatformDirectory_Base:
		BasePath = DataDirectory;
		break;
	case PlatformDirectory_User:
		BasePath = UserDirectory;
		break;
	case PlatformDirectory_Save:
		BasePath = SaveDirectory;
		break;
	case PlatformDirectory_Temp:
		BasePath = TempDirectory;
		break;
	case PlatformDirectory_Curr:
		BasePath = CurrDirectory;
	}

	size_t Len = strlen(BasePath);

	if(BufferSize <= Len)
		return false;

	CopyMemory(Buffer, BasePath, Len);
	Buffer[Len] = '\0';

	if(!concat_strings(Buffer + Len, BufferSize - Len, Prefix))
		return false;

	Len += strlen(Buffer + Len);

	if(Len > 0 && Buffer[Len - 1] != '/' && FileName.Length > 0 && FileName.Data[0] != '/')
	{
		if(Len >= BufferSize)
			return false;

		Buffer[Len] = '/';
		Buffer[Len + 1] = '\0';
		++Len;
	}

	return concat_strings(Buffer + Len, BufferSize - Len, FileName);
}

static b8 perform_next_task(struct task_queue* Queue)
{
	if(__atomic_load_n(&Queue->NumTasks, __ATOMIC_RELAXED) == 0)
		return false;

	__atomic_sub_fetch(&Queue->NumTasks, 1, __ATOMIC_RELAXED);

	u32 TaskIndex = __atomic_fetch_add(&Queue->FirstTask, 1, __ATOMIC_RELAXED);
	struct task_data Task = Queue->Tasks[TaskIndex & (MAX_TASKS - 1)];

	Task.Callback(Task.Data);

	return Task.CanBeWaitedFor;
}

static void* thread_proc(void* Data)
{
	struct thread_pool* Pool = Data;

	pthread_setcanceltype(PTHREAD_CANCEL_ASYNCHRONOUS, NULL);

	for(;;)
	{
		b8 TaskCanBeWaitedFor = false;

		if(Pool->HighPriorityQueue.NumTasks > 0)
			TaskCanBeWaitedFor = perform_next_task(&Pool->HighPriorityQueue);
		else if(Pool->LowPriorityQueue.NumTasks > 0)
			TaskCanBeWaitedFor = perform_next_task(&Pool->LowPriorityQueue);
		else
			sem_wait(&Pool->ThreadSemaphore);

		if(TaskCanBeWaitedFor)
		{
			if(__atomic_sub_fetch(&Pool->NumTasksCanBeWaitedFor, 1, __ATOMIC_RELAXED) == 0)
				sem_post(&Pool->FinishTasksSemaphore);
		}
	}

	return NULL;
}

static void add_task_to_queue(struct task_queue* Queue, platform_task_callback* Callback, void* Data, b8 CanBeWaitedFor)
{
	ASSERT(Queue->NumTasks < MAX_TASKS);

	u32 TaskIndex = __atomic_fetch_add(&Queue->NumTasks, 1, __ATOMIC_RELAXED);
	struct task_data* Task = &Queue->Tasks[TaskIndex & (MAX_TASKS - 1)];

	Task->Callback = Callback;
	Task->Data = Data;
	Task->CanBeWaitedFor = CanBeWaitedFor;
}

static void add_task_to_thread_pool(struct thread_pool* Pool, platform_task_priority Priority, platform_task_callback* Callback, void* Data, b8 CanBeWaitedFor)
{
	add_task_to_queue(Priority == Platform_TaskPriority_High ? &Pool->HighPriorityQueue : &Pool->LowPriorityQueue, Callback, Data, CanBeWaitedFor);

	if(CanBeWaitedFor && __atomic_add_fetch(&Pool->NumTasksCanBeWaitedFor, 1, __ATOMIC_RELAXED) == 1)
	{
		int WaitResult;

		do
		{
			WaitResult = sem_trywait(&Pool->FinishTasksSemaphore);
		}
		while(WaitResult == 0);
	}

	sem_post(&MainThreadPool.ThreadSemaphore);
}

/*
 * Linux platform interface
 */

static PLATFORM_RESERVE_MEMORY(linux_reserve_memory)
{
	void* Result = mmap(NULL, Size, PROT_NONE, MAP_PRIVATE | MAP_ANON, -1, 0);

	if(Result != MAP_FAILED)
	{
		msync(Result, Size, MS_SYNC | MS_INVALIDATE);
	}
	else
	{
		ASSERT(!"mmap Failed!"); // TODO: Handle error properly
		Result = NULL;
	}

	return Result;
}

static PLATFORM_COMMIT_MEMORY(linux_commit_mem)
{
	(void)mmap(Ptr, Size, PROT_READ | PROT_WRITE, MAP_FIXED | MAP_SHARED | MAP_ANON, -1, 0);
	msync(Ptr, Size, MS_SYNC | MS_INVALIDATE);
}

static PLATFORM_DECOMMIT_MEMORY(linux_decommit_mem)
{
	(void)mmap(Ptr, Size, PROT_NONE, MAP_FIXED | MAP_PRIVATE | MAP_ANON, -1, 0);
	msync(Ptr, Size, MS_SYNC | MS_INVALIDATE);
}

static PLATFORM_FREE_MEMORY(linux_free_memory)
{
	msync(Ptr, Size, MS_SYNC);
	munmap(Ptr, Size);
}

static PLATFORM_CREATE_DIRECTORY(linux_create_directory)
{
	char Path[MAX_PATH_LENGTH];

	if(!assemble_path(Parent, RelativePath, STR(""), Path, ARRAY_COUNT(Path)))
		return false;

	for(char* c = *Path == '/' ? Path + 1 : Path; *c; ++c)
	{
		while(*c && *c != '/')
			++c;

		char curr = *c;

		*c = '\0';

		if(access(Path, F_OK) != 0)
		{
			if(mkdir(Path, S_IRWXU | S_IRWXG | S_IROTH | S_IXOTH))
				return false;
		}

		*c = curr;
	}

	return true;
}

static PLATFORM_FIND_FILE(linux_find_file)
{
	char                      Path[MAX_PATH_LENGTH];
	struct platform_file_info FileInfo;

	FileInfo.Directory = Directory;
	FileInfo.Prefix = RelativePath;
	FileInfo.Name = STR("");

	if(!PlatformPathIsAccessible(&FileInfo) || !assemble_path(Directory, STR(""), RelativePath, Path, ARRAY_COUNT(Path)))
		return false;

	struct stat sb;

	if(stat(Path, &sb) == 0)
	{
		Out->Directory = Directory;
		Out->Prefix = path_dir(RelativePath);
		Out->Name = FileNameFromPath(RelativePath);
		Out->IsDirectory = S_ISDIR(sb.st_mode);
		Out->Size = sb.st_size;
		Out->LastModified = sb.st_mtime;

		return true;
	}

	return false;
}

static PLATFORM_FIND_MATCHING_FILES(linux_find_matching_files)
{
	char TempPath[MAX_PATH_LENGTH];
	char FileNamePattern[128];
	struct platform_file_info FileInfo;

	FileInfo.Directory = Directory;
	FileInfo.Prefix = Prefix;
	FileInfo.Name = Pattern;

	if(!PlatformPathIsAccessible(&FileInfo) || !assemble_path(Directory, Prefix, path_dir(Pattern), TempPath, ARRAY_COUNT(TempPath)))
		return;

	size_t DirPathLen = strlen(TempPath);

	FileNamePattern[0] = '\0';

	if(!concat_strings(FileNamePattern, ARRAY_COUNT(FileNamePattern), FileNameFromPath(Pattern)))
		return;

	DIR* Dir = opendir(TempPath);

	if(!Dir)
		return;

	usize PrefixLen = Prefix.Length + path_dir(Pattern).Size;

	FileInfo.Prefix = make_str(TempPath + DirPathLen - PrefixLen, PrefixLen);

	for(struct dirent* Entry = readdir(Dir); Entry; Entry = readdir(Dir))
	{
		if((Entry->d_name[0] == '.' && Entry->d_name[1] == '\0') || (Entry->d_name[0] == '.' && Entry->d_name[1] == '.' && Entry->d_name[2] == '\0'))
			continue;

		if(fnmatch(FileNamePattern, Entry->d_name, 0) != 0)
			continue;

		TempPath[DirPathLen] = '\0';

		if(!concat_strings(TempPath + DirPathLen, ARRAY_COUNT(TempPath) - DirPathLen, C_STR(Entry->d_name)))
			continue;

		struct stat sb;

		if(stat(TempPath, &sb) != 0)
			continue;

		FileInfo.Directory = Directory;
		FileInfo.Name = str_from_cstr(Entry->d_name);
		FileInfo.IsDirectory = S_ISDIR(sb.st_mode);
		FileInfo.Length = sb.st_size;
		FileInfo.LastModified = sb.st_mtime;

		if(!Callback(&FileInfo, UserData))
			break;
	}

	closedir(Dir);
}

static PLATFORM_REAL_PATH(linux_real_path)
{
	char TempPath[MAX_PATH_LENGTH];

	if(!assemble_path(FileInfo->Directory, FileInfo->Prefix, FileInfo->Name, TempPath, sizeof(TempPath)))
		return false;

	char* RealPath = realpath(TempPath, NULL);

	if(!RealPath)
		return false;

	size_t Len = strlen(RealPath);

	if(Len > MAX_PATH_LENGTH)
	{
		free(RealPath);

		return false;
	}

	*Size = Len;
	CopyMemory(Buffer, RealPath, Len);
	free(RealPath);

	return true;
}
static PLATFORM_OPEN_FILE(linux_open_file)
{
	char Path[MAX_PATH_LENGTH];

	Out->IsValid = false;

	if(!PlatformPathIsAccessible(Info))
		return false;

	if(assemble_path(Info->Directory, Info->Prefix, Info->Name, Path, ARRAY_COUNT(Path)))
	{
		int Flags = Mode == PlatformFile_Read ? O_RDONLY : (O_WRONLY | O_CREAT);

		if(Mode == PlatformFile_WriteTruncate)
			Flags |= O_TRUNC;

		int FileHandle = open(Path, Flags, S_IRWXU | S_IRWXG | S_IROTH | S_IXOTH);

		if(FileHandle >= 0)
		{
			Out->IsValid = true;
			Out->Handle = (void*)(iptr)FileHandle;

			if(Mode == PlatformFile_WriteAppend)
			{
				lseek(FileHandle, 0, SEEK_END);
			}
			else if(Mode == PlatformFile_Read)
			{
				struct stat sb;

				if(fstat(FileHandle, &sb) == 0)
				{
					Info->Size = sb.st_size;
				}
				else
				{
					close(FileHandle);
					Out->IsValid = false;
					Out->Handle = NULL;
				}
			}
		}
	}

	return !!Out->IsValid;
}

static PLATFORM_CLOSE_FILE(linux_close_file)
{
	if(File->IsValid)
	{
		close(*(int*)&File->Handle);
		File->IsValid = false;
		File->Handle = NULL;
	}
}

static PLATFORM_READ_FILE(linux_read_file)
{
	return read((int)(iptr)File->Handle, Buffer, Size) == (ssize_t)Size;
}

static PLATFORM_WRITE_FILE(linux_write_file)
{
	return write((int)(iptr)File->Handle, Data, Size) == (ssize_t)Size;
}

static PLATFORM_FILE_POS(linux_file_pos)
{
	return lseek((int)(iptr)File->Handle, 0, SEEK_CUR);
}

static PLATFORM_SET_FILE_POS(linux_set_file_pos)
{
	return lseek((int)(iptr)File->Handle, Pos, SEEK_SET) >= 0;
}

static PLATFORM_COPY_FILE(linux_copy_file)
{
	char SrcPath[MAX_PATH_LENGTH];
	char DstPath[MAX_PATH_LENGTH];

	if(!assemble_path(Info->Directory, Info->Prefix, Info->Name, SrcPath, ARRAY_COUNT(SrcPath)))
		return false;

	if(!assemble_path(DestDir, DestPrefix, DestName, DstPath, ARRAY_COUNT(DstPath)))
		return false;

	int SrcFile = open(SrcPath, O_RDONLY);

	if(SrcFile < 0)
		return false;

	int DstFile = open(DstPath, 0660);

	if(DstFile < 0)
	{
		close(SrcFile);

		return false;
	}

	off_t BytesCopied = 0;
	struct stat sb;
	b8 Result = false;

	if(fstat(SrcFile, &sb) == 0)
		Result = sendfile(DstFile, SrcFile, &BytesCopied, sb.st_size) == 0;

	return Result;
}

static PLATFORM_DELETE_FILE(linux_delete_file)
{
	char Path[MAX_PATH_LENGTH];

	if(!assemble_path(Info->Directory, Info->Prefix, Info->Name, Path, ARRAY_COUNT(Path)))
		return false;

	return remove(Path) == 0;
}

static PLATFORM_NANOSECONDS(linux_nanoseconds)
{
	struct timespec tp;

	clock_gettime(CLOCK_MONOTONIC_RAW, &tp);

	return tp.tv_nsec;
}

static PLATFORM_REPORT_ERROR(linux_report_error)
{
	if(Error == Platform_Error_Fatal)
	{
		fprintf(stderr, "FATAL ERROR: %s\n", Msg);
		abort();
	}
	else
	{
		fprintf(stderr, "ERROR: %s\n", Msg);
	}
}

static PLATFORM_ADD_TASK(linux_add_task)
{
	add_task_to_queue(&MainTaskQueue, Callback, UserData, false);
}

static PLATFORM_ADD_CONCURRENT_TASK(linux_add_concurrent_task)
{
	add_task_to_thread_pool(&MainThreadPool, Priority, Callback, UserData, CanBeWaitedFor);
}

static PLATFORM_FINISH_CONCURRENT_TASKS(linux_finish_concurrent_tasks)
{
	if(__atomic_load_n(&MainThreadPool.NumTasksCanBeWaitedFor, __ATOMIC_RELAXED) > 0)
		sem_wait(&MainThreadPool.FinishTasksSemaphore);
}

static PLATFORM_SLEEP(linux_sleep)
{
	long Nanoseconds = Milliseconds * 1000000l;
	struct timespec TimeSpec;

	TimeSpec.tv_nsec = Nanoseconds % 1000000000l;
	TimeSpec.tv_sec = (Nanoseconds - TimeSpec.tv_nsec) / 1000000000l;

	if(nanosleep(&TimeSpec, 0) == -1)
		ExitRequested = true;
}

static PLATFORM_CREATE_MUTEX(linux_create_mutex)
{
	pthread_mutex_lock(&MutexMutex);

	ASSERT(MutexCount < MAX_MUTEX_COUNT);

	pthread_mutex_t* Mutex = AvailableMutexes[MutexCount];

	ASSERT(Mutex);

	AvailableMutexes[MutexCount] = NULL;
	++MutexCount;

	pthread_mutex_init(Mutex, NULL);
	pthread_mutex_unlock(&MutexMutex);

	return Mutex;
}

static PLATFORM_DESTROY_MUTEX(linux_destroy_mutex)
{
	pthread_mutex_lock(&MutexMutex);

	ASSERT(MutexCount > 0);

	--MutexCount;

	ASSERT(AvailableMutexes[MutexCount] == NULL);

	pthread_mutex_destroy(Mutex);
	AvailableMutexes[MutexCount] = Mutex;

	pthread_mutex_unlock(&MutexMutex);
}

static PLATFORM_LOCK_MUTEX(linux_lock_mutex)
{
	pthread_mutex_lock(Mutex);
}

static PLATFORM_UNLOCK_MUTEX(linux_unlock_mutex)
{
	pthread_mutex_unlock(Mutex);
}

// Initialization

static b8 init_thread_pool(struct thread_pool* Pool, u32 NumThreads)
{
	ASSERT(NumThreads <= MAX_THREADS_PER_POOL);

	ZeroMemory(Pool, sizeof(struct thread_pool));

	for(u32 i = 0; i < NumThreads; ++i)
	{
		if(pthread_create(&Pool->Threads[i], NULL, thread_proc, Pool) != 0)
			return false;

		++Pool->NumThreads;
	}

	if(sem_init(&Pool->ThreadSemaphore, 0, 0) != 0)
		return false;

	if(sem_init(&Pool->FinishTasksSemaphore, 0, 0) != 0)
		return false;

	return true;
}

static void free_thread_pool(struct thread_pool* Pool)
{
	for(u32 i = 0; i < Pool->NumThreads; ++i)
		pthread_cancel(Pool->Threads[i]);

	sem_destroy(&Pool->ThreadSemaphore);
	sem_destroy(&Pool->FinishTasksSemaphore);
}

static b8 linux_init_interface(int* argc, char*** argv)
{
	// Create worker threads

	u32 MaxConcurrentTasks = MIN((u32)sysconf(_SC_NPROCESSORS_CONF), MAX_THREADS_PER_POOL);

	if(!init_thread_pool(&MainThreadPool, MaxConcurrentTasks))
		return false;

	// Initialize functions

	Platform.PageSize              = getpagesize();
	Platform.MaxConcurrentTasks    = MaxConcurrentTasks;
	Platform.ReserveMemory         = linux_reserve_memory;
	Platform.CommitMemory          = linux_commit_mem;
	Platform.DecommitMemory        = linux_decommit_mem;
	Platform.FreeMemory            = linux_free_memory;
	Platform.CreateDirectory       = linux_create_directory;
	Platform.FindFile              = linux_find_file;
	Platform.FindMatchingFiles     = linux_find_matching_files;
	Platform.RealPath              = linux_real_path;
	Platform.OpenFile              = linux_open_file;
	Platform.CloseFile             = linux_close_file;
	Platform.ReadFile              = linux_read_file;
	Platform.WriteFile             = linux_write_file;
	Platform.FilePos               = linux_file_pos;
	Platform.SetFilePos            = linux_set_file_pos;
	Platform.CopyFile              = linux_copy_file;
	Platform.DeleteFile            = linux_delete_file;
	Platform.Nanoseconds           = linux_nanoseconds;
	Platform.ReportError           = linux_report_error;
	Platform.AddTask               = linux_add_task;
	Platform.AddConcurrentTask     = linux_add_concurrent_task;
	Platform.FinishConcurrentTasks = linux_finish_concurrent_tasks;
	Platform.CreateMutex           = linux_create_mutex;
	Platform.DestroyMutex          = linux_destroy_mutex;
	Platform.LockMutex             = linux_lock_mutex;
	Platform.UnlockMutex           = linux_unlock_mutex;
	Platform.Sleep                 = linux_sleep;

	// Initialize mutexes

	for(u32 i = 0; i < MAX_MUTEX_COUNT; ++i)
		AvailableMutexes[i] = &Mutexes[i];

	// Initialize data and current working directory

	if(readlink("/proc/self/exe", DataDirectory, MAX_PATH_LENGTH) < 0)
		return false;

	DataDirectory[path_dir(str_from_cstr(DataDirectory)).Length] = '\0'; // Remove executable name from data directory

	if(!getcwd(CurrDirectory, ARRAY_COUNT(CurrDirectory)))
		return false;

	if(!concat_strings(CurrDirectory, ARRAY_COUNT(CurrDirectory), STR("/")))
		return false;

	// Parse platform layer command line arguments and config file to get app name and display name

	PlatformParseArgs(argc, argv, &PlatformArgs);

	// Initialize user directories that depend on the application name

	if(snprintf(UserDirectory, MAX_PATH_LENGTH, "/etc/%s/", PlatformArgs.AppShortName) >= MAX_PATH_LENGTH)
		return false;

	if(snprintf(SaveDirectory, MAX_PATH_LENGTH, "/etc/%s/Save/", PlatformArgs.AppShortName) >= MAX_PATH_LENGTH)
		return false;

	if(snprintf(TempDirectory, MAX_PATH_LENGTH, "%s/%s/", P_tmpdir, PlatformArgs.AppShortName) >= MAX_PATH_LENGTH)
		return false;

	if(PlatformArgs.DebugOutput)
	{
		printf("App short name: %s\n", PlatformArgs.AppShortName);
		printf("App display name: %s\n", PlatformArgs.AppDisplayName);
		printf("Data directory: %s\n", DataDirectory);
		printf("User directory: %s\n", UserDirectory);
		printf("Save directory: %s\n", SaveDirectory);
		printf("Temp directory: %s\n", TempDirectory);
		printf("Curr directory: %s\n", CurrDirectory);
	}

	return true;
}

struct module_info
{
	const char* Name;
	void*       Handle;
	u64         LastModified;
};

static b8 load_module(struct module_info* Module, const char** SymbolNames, void** Symbols, u32 NumSymbols)
{
	char TempMem[1024];
	struct memory_arena Arena;

	InitializeStaticArena(&Arena, TempMem, sizeof(TempMem));

	struct string ModuleFileName = PushStringf(&Arena, "Modules/%s.so", Module->Name);
	struct platform_file_info ModuleFile;;

	if(!linux_find_file(PlatformDirectory_Base, ModuleFileName, &ModuleFile) || (Module->Handle && Module->LastModified == ModuleFile.LastModified))
		return false;

	char ModulePath[MAX_PATH_LENGTH];

	if(!assemble_path(ModuleFile.Directory, ModuleFile.Prefix, ModuleFile.Name, ModulePath, ARRAY_COUNT(ModulePath)))
		return false;

	if(Module->Handle)
	{
		if(PlatformArgs.DebugOutput)
			printf("Reloading module at '%s'\n", ModulePath);

		dlclose(Module->Handle);
	}
	else
	{
		if(PlatformArgs.DebugOutput)
			printf("Loading module at '%s'\n", ModulePath);
	}

	void* Handle = dlopen(ModulePath, RTLD_LAZY);

	Module->Handle = Handle;
	Module->LastModified = ModuleFile.LastModified;

	ZeroMemory(Symbols, sizeof(void*) * NumSymbols);

	if(Handle)
	{
		for(u32 i = 0; i < NumSymbols; ++i)
		{
			Symbols[i] = dlsym(Handle, SymbolNames[i]);

			if(!Symbols[i])
				fprintf(stderr, "Warning: Symbol '%s' not found in module '%s'\n", SymbolNames[i], Module->Name);
		}
	}
	else
	{
		fprintf(stderr, "ERROR: Failed to load module '%s'\n", Module->Name);
	}

	return true;
}

static void reload_app(struct module_info* AppModule, struct application_interface* App)
{
	const char* InitFuncName = "init_app_interface";
	initialize_application_interface* InitFunc = NULL;

	if(load_module(AppModule, &InitFuncName, (void**)&InitFunc, 1) && InitFunc)
		InitFunc(&App);
}

// Entry point

static void signal_handler(int Signal)
{
	UNUSED(Signal);
	Interrupted = true;
}

int main(int argc, char** argv)
{
	signal(SIGINT, signal_handler);
	signal(SIGTERM, signal_handler);
	LinkedVersion(&LibraryVersion);

	if(VERSION_MAJOR != LibraryVersion.Major)
	{
		fprintf(stderr, "ERROR: Launcher/Library version mismatch (%i/%i)\n", VERSION_MAJOR, LibraryVersion.Major);

		return 1;
	}

	if(!linux_init_interface(&argc, &argv))
	{
		fputs("ERROR: Failed to initialize linux platform layer\n", stderr);

		return 1;
	}

	if(PlatformArgs.DebugOutput)
		printf("Lel version %s\n", LinkedVersionString());

	struct application_interface App = {0};
	struct module_info AppModule = {0};
	struct app_startup_info StartupInfo = {0};

	AppModule.Name = PlatformArgs.AppModule ? PlatformArgs.AppModule : "MainApp";

	reload_app(&AppModule, &App);

	if(App.Startup)
	{
		if(!App.Startup(&App, argc, argv, &StartupInfo))
		{
			fputs("Failed to initialize app\n", stderr);

			return 1;
		}
	}

	if(StartupInfo.AppType != App_Console)
	{
		fputs("Application type is not supported (must be console)\n", stderr);

		return 1;
	}

	while(App.IsRunning)
	{
		reload_app(&AppModule, &App);

		while(MainTaskQueue.NumTasks > 0)
			perform_next_task(&MainTaskQueue);

		if(ExitRequested)
			App.IsRunning = false;

		if(App.Update)
			App.Update(&App, NULL, NULL);

		ExitRequested = !App.IsRunning || Interrupted;
		Interrupted = false;
	}

	if(App.Shutdown)
		App.Shutdown(&App);

	free_thread_pool(&MainThreadPool);

	struct platform_file_info TempDir;

	if(linux_find_file(PlatformDirectory_Temp, STR(""), &TempDir))
	{
		if(PlatformArgs.DebugOutput)
			puts("Deleting temporary directory");

		PlatformDeleteDirectoryContent(&TempDir, true);
	}

	return App.ExitCode;
}
