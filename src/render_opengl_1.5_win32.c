#include "render_opengl_1.5.h"
#include "lel/win32.h"

b32 OpenGLPlatformInit(struct opengl_renderer* OpenGL, void* PlatformWindow, struct string* Error)
{
	UNUSED(OpenGL);
	UNUSED(PlatformWindow);
	UNUSED(Error);

	HMODULE User32Dll = GetModuleHandleW(L"user32.dll");
	ASSERT(User32Dll); // User32.dll must always be loaded at this point since a window was created

#define WIN32_FUNC(name, ret, args) \
	OpenGL->name = (ret(WINAPI*)args)GetProcAddress(User32Dll, #name); \
	ASSERT(OpenGL->name);
	USER32_FUNCS
#undef WIN32_FUNC

	OpenGL->Gdi32Dll = LoadLibraryW(L"gdi32.dll");

	if(!OpenGL->Gdi32Dll)
	{
		if(Error)
			*Error = STR("Failed to load gdi32.dll");

		return false;
	}

#define WIN32_FUNC(name, ret, args) \
	OpenGL->name = (ret(WINAPI*)args)GetProcAddress(OpenGL->Gdi32Dll, #name); \
	if(!OpenGL->name){ \
		if(Error) \
			*Error = STR("Failed to load function '" #name "' from gdi32.dll"); \
		return false; \
	}

	GDI32_FUNCS
#undef WIN32_FUNC

	OpenGL->OpenGLModuleHandle = LoadLibraryW(L"opengl32.dll");

	if(!OpenGL->OpenGLModuleHandle)
	{
		if(Error)
			*Error = STR("Failed to load opengl32.dll");

		return false;
	}

#define WGL_FUNC(name, ret, args) \
	OpenGL->wgl ## name = (ret(OPENGL_CALL*)args)GetProcAddress(OpenGL->OpenGLModuleHandle, "wgl" # name); \
	if(!OpenGL->wgl ## name){ \
		if(Error) \
			*Error = STR("Failed to load function 'wgl" #name "' from opengl32.dll"); \
		return false; \
	}

	WGL_BASE_FUNCS
#undef WGL_FUNC

#define GL_FUNC(name, ret, args) \
	OpenGL->gl ## name = (ret(OPENGL_CALL*)args)GetProcAddress(OpenGL->OpenGLModuleHandle, "gl" # name); \
	if(!OpenGL->gl ## name){ \
		if(Error) \
			*Error= STR("Failed to load function 'gl" #name "' from opengl32.dll"); \
		return false; \
	}

	GL_COMMON_BASE_FUNCS
	GL_15_BASE_FUNCS
#undef GL_FUNC

	OpenGL->DeviceContext = OpenGL->GetDC(PlatformWindow);

	if(!OpenGL->DeviceContext)
	{
		if(Error)
			*Error = STR("Failed to get device context");

		return false;
	}

	PIXELFORMATDESCRIPTOR Pfd =
	{
		sizeof(PIXELFORMATDESCRIPTOR), // size
		1,                             // version
		PFD_DRAW_TO_WINDOW | PFD_SUPPORT_OPENGL | PFD_DOUBLEBUFFER, // flags
		PFD_TYPE_RGBA,                 // color type
		32,                            // preferred color depth
		0, 0, 0, 0, 0, 0,              // color bits (ignored)
		0,                             // alpha buffer
		0,                             // alpha bits (ignored)
		0,                             // accumulation buffer
		0, 0, 0, 0,                    // accum bits (ignored)
		24,                            // depth buffer
		8,                             // stencil buffer
		0,                             // auxiliary buffers
		0,                             // main layer (ignored)
		0,                             // reserved
		0, 0, 0,                       // layer, visible, damage masks
	};

	int PixelFormat = OpenGL->ChoosePixelFormat(OpenGL->DeviceContext, &Pfd);

	if(PixelFormat == 0)
	{
		if(Error)
			*Error = STR("Failed to find matching pixel format");

		return false;
	}

	if(!OpenGL->SetPixelFormat(OpenGL->DeviceContext, PixelFormat, &Pfd))
	{
		if(Error)
			*Error = STR("Failed to set pixel format");

		return false;
	}

	OpenGL->OpenGLContext = OpenGL->wglCreateContext(OpenGL->DeviceContext);

	if(!OpenGL->OpenGLContext)
	{
		if(Error)
			*Error = STR("Failed to create OpenGL context");

		return false;
	}

	if(!OpenGL->wglMakeCurrent(OpenGL->DeviceContext, OpenGL->OpenGLContext))
	{
		if(Error)
			*Error = STR("Failed to make OpenGL context current");

		return false;
	}

#define GL_FUNC(name, ret, args) \
	OpenGL->gl ## name = (ret(OPENGL_CALL*)args)OpenGL->wglGetProcAddress("gl" # name); \
	if(!OpenGL->gl ## name){ \
		if(Error) \
			*Error = STR("Unable to load required OpenGL function 'gl" #name "'"); \
		return false; \
	}

	GL_15_FUNCS
#undef GL_FUNC

	return true;
}

void OpenGLPlatformShutdown(struct opengl_renderer* OpenGL)
{
	FreeLibrary(OpenGL->Gdi32Dll);
	FreeLibrary(OpenGL->OpenGLModuleHandle);
}

b32 OpenGLPlatformBeginFrame(struct opengl_renderer* OpenGL, u32 Width, u32 Height, f32 ScaleFactor)
{
	UNUSED(OpenGL);
	UNUSED(Width);
	UNUSED(Height);
	UNUSED(ScaleFactor);
	OpenGL->glViewport(0, 0, Width, Height);
	return true;
}

void OpenGLPlatformEndFrame(struct opengl_renderer* OpenGL)
{
	UNUSED(OpenGL);
}

void OpenGLPlatformPresent(struct opengl_renderer* OpenGL)
{
	OpenGL->SwapBuffers(OpenGL->DeviceContext);
}

#ifdef NO_CRT
#define NO_DLLMAIN
#include "lel/crt.c"
#endif

#include "render_opengl_1.5.c"
