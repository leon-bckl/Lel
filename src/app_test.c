#include "lel/application.h"
#include "lel/render.h"
#include "lel/input.h"
#include "lel/math.h"
#include "lel/os.h"

#define PERSISTENT_MEMORY MEGABYTES(64)

typedef struct TestApp{
	const OsInterface* os;
} TestApp;

static APPLICATION_STARTUP(TestAppStartup)
{
	startupInfo->appType    = OS_LINUX ? App_Console : App_GUI;
	startupInfo->windowTitle = STR("Test App");

	if(osInfo->memorySize < PERSISTENT_MEMORY)
	{
		if(error)
			*error = STR("Insufficient memory");

		return false;
	}

	startupInfo->memoryBudget = PERSISTENT_MEMORY;
	osInfo->interface->commitMemory(osInfo->memory, PERSISTENT_MEMORY);

	app->data = osInfo->memory;

	if(!osInfo->interface->commitMemory(osInfo->memory, sizeof(TestApp)))
	{
		if(error)
			*error = STR("Failed to commit memory");

		return false;
	}

	TestApp* testApp = app->data;

	testApp->os = osInfo->interface;

	return true;
}

static APPLICATION_UPDATE_AND_RENDER(TestAppUpdateAndRender)
{
	TestApp* testApp = app->data;
	UNUSED(testApp);

	if(KeyWasPressed(&input->keyboard, Key_Escape))
		app->state = AppState_ExitRequested;

	if(KeyWasPressed(&input->keyboard, Key_F11))
	{
		if(app->windowState != AppWindow_Fullscreen)
			app->windowState = AppWindow_Fullscreen;
		else
			app->windowState = AppWindow_Normal;
	}

	if(renderer)
	{
		RgbaColor clearColor;

		clearColor.r = 64;
		clearColor.g = 128;
		clearColor.b = 192;
		clearColor.a = 255;

		RendererClear(renderer, true, clearColor, true, 1.0f, false, 0);

		static b32 renderResourcesCreated = false;

		if(!renderResourcesCreated)
		{
			VertexBufferDesc desc;

			desc.componentCount            = 3;
			desc.components[0].type        = VertexComponent_Position;
			desc.components[0].offset      = 0;
			desc.components[0].stride      = 3 * sizeof(f32);
			desc.components[0].bufferIndex = 0;
			desc.components[1].type        = VertexComponent_TexCoord2D;
			desc.components[1].offset      = 0;
			desc.components[1].stride      = 2 * sizeof(f32);
			desc.components[1].bufferIndex = 1;
			desc.components[2].type        = VertexComponent_Color;
			desc.components[2].offset      = 0;
			desc.components[2].stride      = sizeof(RgbaColor);
			desc.components[2].bufferIndex = 2;

			RendererDefineVertexFormat(renderer, 0, &desc);

			f32 positions[] =
			{
				0.5f, -0.5f, 0.0f,
				0.0f,  0.5f, 0.0f,
				-0.5f, -0.5f, 0.0f
			};

			f32 texCoords[] =
			{
				1.0f, 0.0f,
				0.5f, 1.0f,
				0.0f, 0.0f
			};

			RgbaColor colors[] =
			{
				{0, 0, 255, 255},
				{0, 255, 0, 255},
				{255, 0, 0, 255}
			};

			u16 indices[] = {0, 1, 2};

			RendererVertexBufferData(renderer, 1, positions, sizeof(positions), RenderStorage_Static);
			RendererVertexBufferData(renderer, 2, texCoords, sizeof(texCoords), RenderStorage_Static);
			RendererVertexBufferData(renderer, 3, colors,    sizeof(colors),    RenderStorage_Static);
			RendererIndexBufferData(renderer, 4, indices, sizeof(indices), RenderStorage_Static);

			u32 pixels[] =
			{
				0, U32_MAX, 0, U32_MAX,
				U32_MAX, 0, U32_MAX, 0,
				0, U32_MAX, 0, U32_MAX,
				U32_MAX, 0, U32_MAX, 0,
			};

			RendererTextureData(renderer, 5, 4, 4, TextureFormat_RGBA8, pixels);

			renderResourcesCreated = true;

			RgbaColor materialColor;
			materialColor.r = 255;
			materialColor.g = 128;
			materialColor.b = 192;
			materialColor.a = 255;
			RenderMaterial material = {0};
			material.colorSource = MaterialColorSource_Texture;
			material.color       = materialColor;
			material.texture     = 5;
			RendererSetMaterial(renderer, &material);
		}

		static f32 counter  = 0.0f;
		static f32 counter2 = 0.0f;
		Mat4 perspective;
		Mat4InitPerspective(&perspective, 0.1f, 1000.0f, (f32)display->width / (f32)display->height, 90.0f);
		Mat4 rotation;
		Mat4InitRotation(&rotation, counter2, counter, 0.0f);
		Mat4 translation;
		Mat4InitTranslation(&translation, 0.0f, 0.0f, -1.0f);
		Mat4 transform;
		Mat4Mul(&translation, &rotation, &transform);
		Mat4Mul(&perspective, &transform, &transform);
		RendererSetTransform(renderer, &transform.m[0][0]);

		if(input->keyboard.keys[Key_Left].isPressed)
			counter -= 4;

		if(input->keyboard.keys[Key_Right].isPressed)
			counter += 4;

		if(input->keyboard.keys[Key_Down].isPressed)
			counter2 -= 4;

		if(input->keyboard.keys[Key_Up].isPressed)
			counter2 += 4;

		if(input->keyboard.keys[Key_Space].isPressed)
		{
			counter  = 0;
			counter2 = 0;
		}

		RendererSetVertexFormat(renderer, 0);
		const RenderResourceId buffers[] = {1, 2, 3};
		RendererSetVertexBuffers(renderer, buffers, ARRAY_COUNT(buffers));
		RendererSetIndexBuffer(renderer, 4, IndexBuffer_U16);
		RendererDrawIndexed(renderer, RenderPrimitive_Triangles, 0, 3);
		/* RendererDraw(renderer, RenderPrimitive_Triangles, 0, 3); */
		RendererPresent(renderer);
	}
}

static APPLICATION_SHUTDOWN(TestAppShutdown)
{
	TestApp* testApp = (TestApp*)app->data;
	UNUSED(testApp);
	app->data = NULL;
}

static APPLICATION_ON_EVENT(TestAppOnEvent)
{
	UNUSED(app);
	UNUSED(event);

	if(event == AppEvent_LostFocus)
		app->waitEvents = true;
	else if(event == AppEvent_GainedFocus)
		app->waitEvents = false;
}

INITIALIZE_APPLICATION_INTERFACE("Test App", TestApp)

#if !defined(STATIC_BUILD)
#include "lel/math.c"
#include "lel/input.c"
#ifdef NO_CRT
#define NO_DLLMAIN
#include "lel/crt.c"
#endif
#endif
