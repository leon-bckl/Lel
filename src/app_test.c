#include "lel/app.h"
#include "lel/gfx.h"
#include "lel/input.h"
#include "lel/math.h"
#include "lel/os.h"

#define PERSISTENT_MEMORY MEGABYTES(64)

typedef struct TestApp{
	const OsInterface* os;
} TestApp;

static APP_STARTUP(test_app_startup)
{
#ifdef OS_LINUX
	startupInfo->appType     = App_Console;
#else
	startupInfo->appType     = App_GUI;
#endif
	startupInfo->windowTitle = STR("Test App");

	if(osInfo->memorySize < PERSISTENT_MEMORY)
	{
		if(error)
			*error = STR("Insufficient memory");

		return false;
	}

	startupInfo->memoryBudget = PERSISTENT_MEMORY;
	os_mem_commit(osInfo->interface, osInfo->memory, PERSISTENT_MEMORY);

	app->data = osInfo->memory;

	if(!os_mem_commit(osInfo->interface, osInfo->memory, sizeof(TestApp)))
	{
		if(error)
			*error = STR("Failed to commit memory");

		return false;
	}

	TestApp* testApp = app->data;

	testApp->os = osInfo->interface;

	return true;
}

static APP_UPDATE_AND_RENDER(test_app_update_and_render)
{
	TestApp* testApp = app->data;
	UNUSED(testApp);

	if(key_pressed(&input->keyboard, Key_Escape))
		app->state = AppState_ExitRequested;

	if(key_pressed(&input->keyboard, Key_F11))
	{
		if(app->windowState != AppWindow_Fullscreen)
			app->windowState = AppWindow_Fullscreen;
		else
			app->windowState = AppWindow_Normal;
	}

	if(gfx)
	{
		RgbaColor clearColor;

		clearColor.r = 64;
		clearColor.g = 128;
		clearColor.b = 192;
		clearColor.a = 255;

		gfx_clear(gfx, true, clearColor, true, 1.0f, false, 0);

		static b32 renderResourcesCreated = false;

		if(!renderResourcesCreated)
		{
			GfxVtxBufDesc desc;

			desc.componentCount            = 3;
			desc.components[0].type        = GfxVtxComp_Position;
			desc.components[0].offset      = 0;
			desc.components[0].stride      = 3 * sizeof(f32);
			desc.components[0].bufferIndex = 0;
			desc.components[1].type        = GfxVtxComp_TexCoord2D;
			desc.components[1].offset      = 0;
			desc.components[1].stride      = 2 * sizeof(f32);
			desc.components[1].bufferIndex = 1;
			desc.components[2].type        = GfxVtxComp_Color;
			desc.components[2].offset      = 0;
			desc.components[2].stride      = sizeof(RgbaColor);
			desc.components[2].bufferIndex = 2;

			gfx_vtx_fmt_define(gfx, 0, &desc);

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

			gfx_vtx_buf_data(gfx, 1, positions, sizeof(positions), GfxStorage_Static);
			gfx_vtx_buf_data(gfx, 2, texCoords, sizeof(texCoords), GfxStorage_Static);
			gfx_vtx_buf_data(gfx, 3, colors,    sizeof(colors),    GfxStorage_Static);
			gfx_idx_buf_data(gfx, 4, indices, sizeof(indices), GfxStorage_Static);

			u32 pixels[] =
			{
				0, U32_MAX, 0, U32_MAX,
				U32_MAX, 0, U32_MAX, 0,
				0, U32_MAX, 0, U32_MAX,
				U32_MAX, 0, U32_MAX, 0,
			};

			gfx_tex_data(gfx, 5, 4, 4, GfxTexFmt_RGBA8, pixels);

			renderResourcesCreated = true;

			RgbaColor materialColor;
			materialColor.r = 255;
			materialColor.g = 128;
			materialColor.b = 192;
			materialColor.a = 255;
			GfxMaterial material = {0};
			material.colorSource = GfxMaterialColorSrc_Texture;
			material.color       = materialColor;
			material.texture     = 5;
			gfx_set_material(gfx, &material);
		}

		static f32 counter  = 0.0f;
		static f32 counter2 = 0.0f;
		Mat4 perspective;
		mat4_init_perspective(&perspective, 0.1f, 1000.0f, (f32)display->width / (f32)display->height, 90.0f);
		Mat4 rotation;
		mat4_init_rotation(&rotation, counter2, counter, 0.0f);
		Mat4 translation;
		mat4_init_translation(&translation, 0.0f, 0.0f, -1.0f);
		Mat4 transform;
		mat4_mul(&translation, &rotation, &transform);
		mat4_mul(&perspective, &transform, &transform);
		gfx_set_transform(gfx, &transform.m[0][0]);

		if(input->keyboard.keys[Key_Left].isDown)
			counter -= 4;

		if(input->keyboard.keys[Key_Right].isDown)
			counter += 4;

		if(input->keyboard.keys[Key_Down].isDown)
			counter2 -= 4;

		if(input->keyboard.keys[Key_Up].isDown)
			counter2 += 4;

		if(input->keyboard.keys[Key_Space].isDown)
		{
			counter  = 0;
			counter2 = 0;
		}

		gfx_set_vtx_fmt(gfx, 0);
		const GfxResId buffers[] = {1, 2, 3};
		gfx_set_vtx_bufs(gfx, buffers, ARRAY_COUNT(buffers));
		gfx_set_idx_buf(gfx, 4, GfxIdx_U16);
		gfx_draw_indexed(gfx, GfxPrim_Triangles, 0, 3);
		/* gfx_draw(gfx, GfxPrim_Triangles, 0, 3); */
		gfx_present(gfx);
	}
}

static APP_SHUTDOWN(test_app_shutdown)
{
	TestApp* testApp = (TestApp*)app->data;
	UNUSED(testApp);
	app->data = NULL;
}

static APP_ON_EVENT(test_app_on_event)
{
	UNUSED(app);
	UNUSED(event);

	if(event == AppEvent_LostFocus)
		app->waitEvents = true;
	else if(event == AppEvent_GainedFocus)
		app->waitEvents = false;
}

APP_INTERFACE_INIT("Test App", test_app)

#if !defined(STATIC_BUILD)
#include "lel/math.c"
#include "lel/input.c"
#ifdef NO_CRT
#define NO_DLLMAIN
#include "lel/crt.c"
#endif
#endif
