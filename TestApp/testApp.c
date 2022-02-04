#include "../application.h"
#include "../platform.h"
#include "../memory.h"
#include "../render.h"
#include "../input.h"

static VERTEX_BUFFER_GET_DATA(GetTestVertexData){
	CopyMemory(Dest, Buffer->Data, Buffer->Size);
}

struct test_vertex{
	struct vec3       Position;
	struct rgba_color Color;
};

static struct test_vertex TestVertexData[] = {
	{{0.0f, 0.5f, 0.0f}, {255, 0, 0, 255}},
	{{-0.5f, -0.5f, 0.0f}, {0, 255, 0, 255}},
	{{0.5f, -0.5f, 0.0f}, {0, 0, 255, 255}}
};

static u16 IndexBufferData[] = {
	0, 1, 2
};

static INDEX_BUFFER_GET_DATA(GetTestIndexData){
	CopyMemory(Dest, Buffer->Data, Buffer->Size);
}

struct test_app{
	const struct platform_interface* Platform;
	struct input_state               Input;
	struct input_state               PrevInput;
	b32                              IsFullscreen;
	struct vertex_buffer             TestVertexBuffer;
	struct vertex_buffer_desc        TestVertexBufferDesc;
	struct index_buffer              TestIndexBuffer;
};

static APPLICATION_STARTUP(TestAppStartup){
	UNUSED(App);

	StartupInfo->AppType = PLATFORM_LINUX ? App_Console : App_GUI;
	StartupInfo->AppShortName = STR_LIT("LelTest");
	StartupInfo->AppDisplayName = STR_LIT("Lel Test App");
	App->State = AppState_Running;
	App->WaitEvents = true;
	App->Data = (void*)Platform->Interface;

	struct test_app* AppData = Platform->Interface->ReserveMemory(sizeof(struct test_app));

	if(AppData){
		Platform->Interface->CommitMemory(AppData, sizeof(struct test_app));
		AppData->Platform = Platform->Interface;
		App->Input = &AppData->Input;
		App->Data = AppData;

		AppData->TestVertexBuffer = (struct vertex_buffer){
			INVALID_RENDER_HANDLE,
			RenderStorage_Static,
			0,
			sizeof(struct test_vertex),
			sizeof(TestVertexData),
			TestVertexData,
			GetTestVertexData
		};

		AppData->TestVertexBufferDesc = (struct vertex_buffer_desc){
			INVALID_RENDER_HANDLE,
			1,
			2,
			{
				{VertexComponent_Position, OFFSETOF(struct test_vertex, Position), 0},
				{VertexComponent_Color, OFFSETOF(struct test_vertex, Color), 0}
			}
		};

		AppData->TestIndexBuffer = (struct index_buffer){
			INVALID_RENDER_HANDLE,
			RenderStorage_Static,
			0,
			IndexBufferData,
			IndexBuffer_U16,
			sizeof(IndexBufferData),
			GetTestIndexData
		};

		return true;
	}

	return false;
}

static APPLICATION_UPDATE(TestAppUpdate){
	struct test_app* TestApp = App->Data;

	if(App->Input && App->Input->Keys[Key_Escape])
		App->State = AppState_ExitRequested;

	if(Renderer){
		if(!TestApp->PrevInput.Keys[Key_F11] && App->Input->Keys[Key_F11]){
			Renderer->Impl.SetFullscreenMode(Renderer, TestApp->IsFullscreen ? Fullscreen_None : Fullscreen_Borderless);
			TestApp->IsFullscreen = !TestApp->IsFullscreen;
		}

		struct rgba_color ClearColor;

		ClearColor.R = TestApp->IsFullscreen ? 255 : 0;
		ClearColor.G = 64;
		ClearColor.B = 64;
		ClearColor.A = 255;

		Renderer->Impl.Clear(Renderer, true, ClearColor, true, 1.0f, false, 0);
		struct vertex_buffer* VertexBuffers[] = {
			&TestApp->TestVertexBuffer,
		};
		Renderer->Impl.SetVertexBuffers(Renderer, &TestApp->TestVertexBufferDesc, VertexBuffers);
		Renderer->Impl.SetIndexBuffer(Renderer, &TestApp->TestIndexBuffer);
		//Renderer->Impl.DrawIndexed(Renderer, Render_Triangles, 3);
		Renderer->Impl.Draw(Renderer, Render_Triangles, 3);

		if(!TestApp->PrevInput.Keys[Key_Tab] && App->Input->Keys[Key_Tab])
			Renderer->Impl.FlushResources(Renderer);

		if(!TestApp->PrevInput.Keys[Key_Space] && App->Input->Keys[Key_Space]){
			TestVertexData[0].Color.G += 25;
			++TestApp->TestVertexBuffer.Revision;
		}
	}

	if(App->Input)
		CopyMemory(&TestApp->PrevInput, App->Input, sizeof(struct input_state));

	TestApp->Platform->Sleep(32);
}

static APPLICATION_SHUTDOWN(TestAppShutdown){
	const struct platform_interface* Platform = ((struct test_app*)App->Data)->Platform;

	Platform->FreeMemory(App->Data, sizeof(struct test_app));
	App->Data = NULL;
}

static APPLICATION_FOCUS_CHANGE(TestAppFocusChange){
	UNUSED(App);
	UNUSED(Focus);
}

EXPORT INITIALIZE_APPLICATION_INTERFACE(InitializeApplicationInterface){
	Interface->Startup     = TestAppStartup;
	Interface->Update      = TestAppUpdate;
	Interface->Shutdown    = TestAppShutdown;
	Interface->FocusChange = TestAppFocusChange;
}

#if !defined(STATIC_BUILD) && defined(NO_CRT)
#include "../crt.c"
#endif

