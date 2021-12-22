#include "../lel.h"

struct test_app{
	const struct platform_interface* Platform;
	struct input_state               Input;
};

static APPLICATION_INITIALIZE(TestAppInitialize){
	UNUSED(App);
	UNUSED(argc);
	UNUSED(argv);

	StartupInfo->AppType = PLATFORM_LINUX ? App_Console : App_GUI;
	App->IsRunning = true;
	App->WaitEvents = true;
	App->Data = (void*)Platform;

	struct test_app* AppData = Platform->ReserveMemory(sizeof(struct test_app));

	if(AppData){
		Platform->CommitMemory(AppData, sizeof(struct test_app));
		AppData->Platform = Platform;
		App->Input = &AppData->Input;
		App->Data = AppData;

		return true;
	}

	return false;
}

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

static struct vertex_buffer TestVertexBuffer = {
	INVALID_RENDER_HANDLE,
	RenderStorage_Static,
	0,
	sizeof(struct test_vertex),
	sizeof(TestVertexData),
	TestVertexData,
	GetTestVertexData
};

static struct vertex_buffer_desc BufferDesc = {
	INVALID_RENDER_HANDLE,
	1,
	2,
	{
		{VertexComponent_Position, OFFSETOF(struct test_vertex, Position), 0},
		{VertexComponent_Color, OFFSETOF(struct test_vertex, Color), 0}
	}
};

static u16 IndexBufferData[] = {
	0, 1, 2
};

static INDEX_BUFFER_GET_DATA(GetTestIndexData){
	CopyMemory(Dest, Buffer->Data, Buffer->Size);
}

static struct index_buffer TestIndexBuffer = {
	INVALID_RENDER_HANDLE,
	RenderStorage_Static,
	0,
	IndexBufferData,
	IndexBuffer_U16,
	sizeof(IndexBufferData),
	GetTestIndexData
};

static APPLICATION_UPDATE(TestAppUpdate){
	static struct input_state PrevInput;
	static b8 IsFullscreen = false;

	if(App->Input && App->Input->Keys[Key_Escape])
		App->IsRunning = false;

	if(Renderer){
		if(!PrevInput.Keys[Key_F11] && App->Input->Keys[Key_F11]){
			Renderer->Impl.SetFullscreenMode(Renderer, IsFullscreen ? Fullscreen_None : Fullscreen_Borderless);
			IsFullscreen = !IsFullscreen;
		}

		struct rgba_color ClearColor;

		ClearColor.R = IsFullscreen ? 255 : 0;
		ClearColor.G = 64;
		ClearColor.B = 64;
		ClearColor.A = 255;

		Renderer->Impl.Clear(Renderer, true, ClearColor, true, 1.0f, false, 0);
		struct vertex_buffer* VertexBuffers[] = {
			&TestVertexBuffer,
		};
		Renderer->Impl.SetVertexBuffers(Renderer, &BufferDesc, VertexBuffers);
		Renderer->Impl.SetIndexBuffer(Renderer, &TestIndexBuffer);
		//Renderer->Impl.DrawIndexed(Renderer, Render_Triangles, 3, 0);
		Renderer->Impl.Draw(Renderer, Render_Triangles, 1);

		if(!PrevInput.Keys[Key_Tab] && App->Input->Keys[Key_Tab])
			Renderer->Impl.FlushResources(Renderer);

		if(!PrevInput.Keys[Key_Space] && App->Input->Keys[Key_Space]){
			TestVertexData[0].Color.G += 25;
			++TestVertexBuffer.Revision;
		}
	}

	if(App->Input)
		CopyMemory(&PrevInput, App->Input, sizeof(struct input_state));

	((struct test_app*)App->Data)->Platform->Sleep(32);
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
	Interface->Initialize  = TestAppInitialize;
	Interface->Update      = TestAppUpdate;
	Interface->Shutdown    = TestAppShutdown;
	Interface->FocusChange = TestAppFocusChange;
}

#if !defined(STATIC_BUILD) && defined(NO_CRT)
#include "../crt.c"
#endif

