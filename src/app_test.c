#include "lel/application.h"
#include "lel/platform.h"
#include "lel/memory.h"
#include "lel/render.h"
#include "lel/input.h"
#include "lel/string.h"
#include "lel/math.h"

#define PERSISTENT_MEMORY MEGABYTES(64)

struct test_app{
	const struct platform_interface* Platform;
};

static APPLICATION_STARTUP(TestAppStartup){
	if(Platform->MemorySize < PERSISTENT_MEMORY){
		if(Error)
			*Error = STR("Insufficient memory");

		return false;
	}

	StartupInfo->AppType = PLATFORM_LINUX ? App_Console : App_GUI;
	StartupInfo->WindowTitle = STR("Test App");
	StartupInfo->MemoryBudget = PERSISTENT_MEMORY;
	Platform->Interface->CommitMemory(Platform->Memory, PERSISTENT_MEMORY);

	App->Data = Platform->Memory;

	if(!Platform->Interface->CommitMemory(Platform->Memory, sizeof(struct test_app))){
		if(Error)
			*Error = STR("Failed to commit memory");

		return false;
	}

	struct test_app* TestApp = App->Data;

	TestApp->Platform = Platform->Interface;

	return true;
}

static APPLICATION_UPDATE_AND_RENDER(TestAppUpdateAndRender){
	UNUSED(WasReloaded);
	struct test_app* TestApp = App->Data;

	if(KeyWasPressed(Input->Keyboard.Keys[Key_Escape]))
		App->State = AppState_ExitRequested;

	if(KeyWasPressed(Input->Keyboard.Keys[Key_F11])){
		if(App->WindowState != AppWindow_Fullscreen)
			App->WindowState = AppWindow_Fullscreen;
		else
			App->WindowState = AppWindow_Normal;
	}

	struct render_interface* Renderer = RenderInfo->Renderer;
	if(Renderer){
		struct rgba_color ClearColor;

		ClearColor.R = 64;
		ClearColor.G = 128;
		ClearColor.B = 192;
		ClearColor.A = 255;

		RendererClear(Renderer, true, ClearColor, true, 1.0f, false, 0);

		static b32 RenderResourcesCreated = false;

		if(!RenderResourcesCreated){
			struct vertex_buffer_desc Desc;

			Desc.ComponentCount = 3;
			Desc.Components[0].Type = VertexComponent_Position;
			Desc.Components[0].Offset = 0;
			Desc.Components[0].Stride = 3 * sizeof(f32);
			Desc.Components[0].BufferIndex = 0;
			Desc.Components[1].Type = VertexComponent_TexCoord2D;
			Desc.Components[1].Offset = 0;
			Desc.Components[1].Stride = 2 * sizeof(f32);
			Desc.Components[1].BufferIndex = 1;
			Desc.Components[2].Type = VertexComponent_Color;
			Desc.Components[2].Offset = 0;
			Desc.Components[2].Stride = sizeof(struct rgba_color);
			Desc.Components[2].BufferIndex = 2;

			RendererDefineVertexFormat(Renderer, 0, &Desc);

			f32 Positions[] = {
				0.5f, -0.5f, 0.0f,
				0.0f,  0.5f, 0.0f,
				-0.5f, -0.5f, 0.0f
			};

			f32 TexCoords[] = {
				1.0f, 0.0f,
				0.5f, 1.0f,
				0.0f, 0.0f
			};

			struct rgba_color Colors[] = {
				{0, 0, 255, 255},
				{0, 255, 0, 255},
				{255, 0, 0, 255}
			};

			u16 Indices[] = {0, 1, 2};

			RendererVertexBufferData(Renderer, 1, Positions, sizeof(Positions), RenderStorage_Static);
			RendererVertexBufferData(Renderer, 2, TexCoords, sizeof(TexCoords), RenderStorage_Static);
			RendererVertexBufferData(Renderer, 3, Colors, sizeof(Colors), RenderStorage_Static);
			RendererIndexBufferData(Renderer, 4, Indices, sizeof(Indices), RenderStorage_Static);

			u32 Pixels[] = {
				0, U32_MAX, 0, U32_MAX,
				U32_MAX, 0, U32_MAX, 0,
				0, U32_MAX, 0, U32_MAX,
				U32_MAX, 0, U32_MAX, 0,
			};

			RendererTextureData(Renderer, 5, 4, 4, TextureFormat_RGBA8, Pixels);

			RenderResourcesCreated = true;

			struct rgba_color MaterialColor;
			MaterialColor.R = 255;
			MaterialColor.G = 128;
			MaterialColor.B = 192;
			MaterialColor.A = 255;
			struct render_material Material = {0};
			Material.ColorSource = MaterialColorSource_Texture;
			Material.Color = MaterialColor;
			Material.Texture = 5;
			RendererSetMaterial(Renderer, &Material);
		}

		static f32 Counter = 0.0f;
		struct mat4 Perspective;
		PerspectiveMatrix(&Perspective, 0.1f, 1000.0f, (f32)RenderInfo->Width / RenderInfo->Height, 90.0f);
		struct mat4 Rotation;
		RotationMatrix(&Rotation, 0.0f, Counter, 0.0f);
		struct mat4 Translation;
		TranslationMatrix(&Translation, 0.0f, 0.0f, -1.0f);
		struct mat4 Transform;
		MultiplyMatrices(&Translation, &Rotation, &Transform);
		MultiplyMatrices(&Perspective, &Transform, &Transform);
		RendererSetTransform(Renderer, &Transform.M[0][0]);

		if(Input->Keyboard.Keys[Key_Left].IsPressed)
			Counter -= 4;

		if(Input->Keyboard.Keys[Key_Right].IsPressed)
			Counter += 4;

		RendererSetVertexFormat(Renderer, 0);
		const render_resource_id Buffers[] = {1, 2, 3};
		RendererSetVertexBuffers(Renderer, Buffers, ARRAY_COUNT(Buffers));
		RendererSetIndexBuffer(Renderer, 4, IndexBuffer_U16);
		/* RendererDrawIndexed(Renderer, RenderPrimitive_Triangles, 0, 3); */
		RendererDraw(Renderer, RenderPrimitive_Triangles, 0, 3);
		RendererPresent(Renderer);
	}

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
	Interface->AppName = STR("Test App");
	INITIALIZE_APPLICATION_INTERFACE_FUNCTIONS(TestApp);
}

#if !defined(STATIC_BUILD)
#include "lel/math.c"
#include "lel/memory.c"
#ifdef NO_CRT
#define NO_DLLMAIN
#include "lel/crt.c"
#endif
#endif
