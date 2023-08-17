#include "lel/application.h"
#include "lel/platform.h"
#include "lel/memory.h"
#include "lel/render.h"
#include "lel/input.h"
#include "lel/string.h"
#include <stdio.h>

#define PERSISTENT_MEMORY MEGABYTES(64)

struct test_app{
	const struct platform_interface* Platform;
	struct input_state               PrevInput;
	b32                              Fullscreen;
};

static APPLICATION_STARTUP(TestAppStartup){
	if(MemorySize < PERSISTENT_MEMORY){
		if(Error)
			*Error = STR("Insufficient memory");

		return false;
	}

	StartupInfo->AppType = PLATFORM_LINUX ? App_Console : App_GUI;
	StartupInfo->WindowTitle = STR("Test App");
	Platform->Interface->CommitMemory(Memory, PERSISTENT_MEMORY);
	StartupInfo->RendererMemory = (u8*)Memory + PERSISTENT_MEMORY;
	StartupInfo->RendererMemorySize = MemorySize - PERSISTENT_MEMORY;

	App->Data = Memory;
	Platform->Interface->CommitMemory(Memory, sizeof(struct test_app));
	struct test_app* TestApp = App->Data;

	TestApp->Platform = Platform->Interface;

	return true;
}

static APPLICATION_UPDATE_AND_RENDER(TestAppUpdateAndRender){
	UNUSED(WasReloaded);
	struct test_app* TestApp = App->Data;

	if(KeyWasPressed(Input->Keyboard.Keys[Key_Escape]))
		App->State = AppState_ExitRequested;

	if(KeyWasPressed(Input->Keyboard.Keys[Key_F11]))
		TestApp->Fullscreen = TestApp->Platform->SetFullscreen(!TestApp->Fullscreen);

	struct render_interface* Renderer = RenderInfo->Renderer;
	if(Renderer){
		struct rgba_color ClearColor;

		ClearColor.R = 64;
		ClearColor.G = 128;
		ClearColor.B = 192;
		ClearColor.A = 255;

		RendererClear(Renderer, true, ClearColor, true, 1.0f, false, 0);
		RendererPresent(Renderer);
	}

	CopyMemory(&TestApp->PrevInput, Input, sizeof(struct input_state));
	TestApp->Platform->Sleep(32);
}

static APPLICATION_SHUTDOWN(TestAppShutdown){
	struct test_app* TestApp = (struct test_app*)App->Data;
	UNUSED(TestApp);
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

