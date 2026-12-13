#include "render_opengl_1.5.h"
#include "lel/win32.h"

b32 opengl_os_init(OpenGLRenderer* openGL, void* osWindow, Str* error)
{
	UNUSED(openGL);
	UNUSED(osWindow);
	UNUSED(error);

	HMODULE user32Dll = GetModuleHandleW(L"user32.dll");
	ASSERT(user32Dll); // User32.dll must always be loaded at this point since a window was created

#define WIN32_FUNC(name, ret, args) \
	openGL->name = (ret(WINAPI*)args)GetProcAddress(user32Dll, #name); \
	ASSERT(openGL->name);
	USER32_FUNCS
#undef WIN32_FUNC

	openGL->gdi32Dll = LoadLibraryW(L"gdi32.dll");

	if(!openGL->gdi32Dll)
	{
		if(error)
			*error = STR("Failed to load gdi32.dll");

		return false;
	}

#define WIN32_FUNC(name, ret, args) \
	openGL->name = (ret(WINAPI*)args)GetProcAddress(openGL->gdi32Dll, #name); \
	if(!openGL->name){ \
		if(error) \
			*error = STR("Failed to load function '" #name "' from gdi32.dll"); \
		return false; \
	}

	GDI32_FUNCS
#undef WIN32_FUNC

	openGL->openGLModuleHandle = LoadLibraryW(L"opengl32.dll");

	if(!openGL->openGLModuleHandle)
	{
		if(error)
			*error = STR("Failed to load opengl32.dll");

		return false;
	}

#define WGL_FUNC(name, ret, args) \
	openGL->wgl ## name = (ret(OPENGL_CALL*)args)GetProcAddress(openGL->openGLModuleHandle, "wgl" # name); \
	if(!openGL->wgl ## name){ \
		if(error) \
			*error = STR("Failed to load function 'wgl" #name "' from opengl32.dll"); \
		return false; \
	}

	WGL_BASE_FUNCS
#undef WGL_FUNC

#define GL_FUNC(name, ret, args) \
	openGL->gl ## name = (ret(OPENGL_CALL*)args)GetProcAddress(openGL->openGLModuleHandle, "gl" # name); \
	if(!openGL->gl ## name){ \
		if(error) \
			*error= STR("Failed to load function 'gl" #name "' from opengl32.dll"); \
		return false; \
	}

	GL_COMMON_BASE_FUNCS
	GL_15_BASE_FUNCS
#undef GL_FUNC

	openGL->deviceContext = openGL->GetDC(osWindow);

	if(!openGL->deviceContext)
	{
		if(error)
			*error = STR("Failed to get device context");

		return false;
	}

	PIXELFORMATDESCRIPTOR pfd =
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

	int pixelFormat = openGL->ChoosePixelFormat(openGL->deviceContext, &pfd);

	if(pixelFormat == 0)
	{
		if(error)
			*error = STR("Failed to find matching pixel format");

		return false;
	}

	if(!openGL->SetPixelFormat(openGL->deviceContext, pixelFormat, &pfd))
	{
		if(error)
			*error = STR("Failed to set pixel format");

		return false;
	}

	openGL->openGLContext = openGL->wglCreateContext(openGL->deviceContext);

	if(!openGL->openGLContext)
	{
		if(error)
			*error = STR("Failed to create OpenGL context");

		return false;
	}

	if(!openGL->wglMakeCurrent(openGL->deviceContext, openGL->openGLContext))
	{
		if(error)
			*error = STR("Failed to make OpenGL context current");

		return false;
	}

#define GL_FUNC(name, ret, args) \
	openGL->gl ## name = (ret(OPENGL_CALL*)args)openGL->wglGetProcAddress("gl" # name); \
	if(!openGL->gl ## name){ \
		if(error) \
			*error = STR("Unable to load required OpenGL function 'gl" #name "'"); \
		return false; \
	}

	GL_15_FUNCS
#undef GL_FUNC

	return true;
}

void opengl_os_shutdown(OpenGLRenderer* openGL)
{
	FreeLibrary(openGL->gdi32Dll);
	FreeLibrary(openGL->openGLModuleHandle);
}

b32 opengl_os_begin_frame(OpenGLRenderer* openGL, u32 width, u32 height, f32 scaleFactor)
{
	UNUSED(openGL);
	UNUSED(width);
	UNUSED(height);
	UNUSED(scaleFactor);
	openGL->glViewport(0, 0, width, height);
	return true;
}

void opengl_os_end_frame(OpenGLRenderer* openGL)
{
	UNUSED(openGL);
}

void opengl_os_present(OpenGLRenderer* openGL)
{
	openGL->SwapBuffers(openGL->deviceContext);
}

#ifdef NO_CRT
#define NO_DLLMAIN
#include "lel/crt.c"
#endif

#include "render_opengl_1.5.c"
