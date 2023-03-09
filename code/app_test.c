#include "lel/application.h"
#include "lel/platform.h"
#include "lel/memory.h"
#include "lel/render.h"
#include "lel/input.h"
#include "lel/string.h"

#define PERSISTENT_MEMORY MEGABYTES(64)
#define RENDERER_MEMORY MEGABYTES(32)

struct test_app{
	const struct platform_interface* Platform;
	struct input_state               PrevInput;
	struct memory_arena              PersistentMemory;
	struct memory_arena              RendererMemory;
};

static APPLICATION_STARTUP(TestAppStartup){
	StartupInfo->AppType = PLATFORM_LINUX ? App_Console : App_GUI;
	StartupInfo->WindowTitle = STR("Test App");
	App->State = AppState_Running;
	App->WaitEvents = true;
	App->Data = (void*)Platform->Interface;

	struct memory_arena PersistentMemory;

	if(!InitializeDynamicCommitArena(&PersistentMemory, PERSISTENT_MEMORY, Platform->Interface)){
		if(Error)
			*Error = STR("Unable to initialize memory");

		return false;
	}

	void* Mem = PushMemory(&PersistentMemory, RENDERER_MEMORY);
	struct test_app* AppData = PUSH_TYPE(&PersistentMemory, struct test_app);

	if(!Mem || !AppData){
		FreeArena(&PersistentMemory);

		if(Error)
			*Error = STR("Unable to allocate memory");

		return false;
	}

	InitializeStaticArena(&AppData->RendererMemory, Mem, RENDERER_MEMORY);

	AppData->PersistentMemory = PersistentMemory;
	AppData->Platform = Platform->Interface;
	App->Data = AppData;
	StartupInfo->RendererMemory = &AppData->PersistentMemory;

	return true;
}

static APPLICATION_UPDATE_AND_RENDER(TestAppUpdateAndRender){
	UNUSED(WasReloaded);
	struct test_app* TestApp = App->Data;

	if(Input->Keys[Key_Escape])
		App->State = AppState_ExitRequested;

	if(Renderer && RendererBeginFrame(Renderer)){
		struct rgba_color ClearColor;

		ClearColor.R = 64;
		ClearColor.G = 128;
		ClearColor.B = 192;
		ClearColor.A = 255;

		RendererClear(Renderer, true, ClearColor, true, 1.0f, false, 0);
		RendererPresent(Renderer);
		RendererEndFrame(Renderer);
	}

	CopyMemory(&TestApp->PrevInput, Input, sizeof(struct input_state));
	TestApp->Platform->Sleep(32);
}

static APPLICATION_SHUTDOWN(TestAppShutdown){
	struct test_app* TestApp = (struct test_app*)App->Data;

	FreeArena(&TestApp->PersistentMemory);
	App->Data = NULL;
}

static APPLICATION_ON_EVENT(TestAppOnEvent){
	UNUSED(App);
	UNUSED(Event);
}

EXPORT INITIALIZE_APPLICATION_INTERFACE(InitializeApplicationInterface){
	Interface->Startup         = TestAppStartup;
	Interface->UpdateAndRender = TestAppUpdateAndRender;
	Interface->Shutdown        = TestAppShutdown;
	Interface->OnEvent         = TestAppOnEvent;
}

#if !defined(STATIC_BUILD)
#include "lel/memory.c"
#ifdef NO_CRT
#define NO_DLLMAIN
#include "lel/crt.c"
#endif
#endif

