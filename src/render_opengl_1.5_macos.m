#import "render_opengl_1.5.h"

#define GL_SILENCE_DEPRECATION
#import <AppKit/AppKit.h>
#import <dlfcn.h>
#import "lel/os.h"

static void DebugLog(const struct os_interface* Os, enum_os_debug_message_type Type, const char* Fmt, ...)
{
	char Buffer[1024];
	va_list ap;
	va_start(ap, Fmt);
	int Len = vsnprintf(Buffer, sizeof(Buffer), Fmt, ap);
	va_end(ap);

	if(Len > 0)
	{
		if(Len > (int)sizeof(Buffer))
			Len = sizeof(Buffer);

		Os->DebugMessage(Type, MakeString((const u8*)Buffer, (usize)Len));
	}
}

b32 OpenGLOsInit(struct opengl_renderer* OpenGL, void* OsWindow, struct string* Error)
{
	@autoreleasepool
	{
		OpenGL->OpenGLModuleHandle = dlopen("/System/Library/Frameworks/OpenGL.framework/Versions/Current/OpenGL", RTLD_LAZY);

		if(!OpenGL->OpenGLModuleHandle)
		{
			if(Error)
				*Error = STR("Failed to load the OpenGL library");

			return false;
		}

		NSWindow* Window = (__bridge NSWindow*)OsWindow;
		NSOpenGLPixelFormatAttribute PixelFormatAttribs[] =
		{
			NSOpenGLPFAOpenGLProfile, NSOpenGLProfileVersionLegacy,
			NSOpenGLPFAColorSize, 24,
			NSOpenGLPFAAlphaSize, 8,
			NSOpenGLPFADepthSize, 24,
			NSOpenGLPFAStencilSize, 8,
			NSOpenGLPFADoubleBuffer,
			NSOpenGLPFAAccelerated,
			NSOpenGLPFAClosestPolicy,
			0
		};

		NSOpenGLPixelFormat* PixelFormat = [[NSOpenGLPixelFormat alloc] initWithAttributes:PixelFormatAttribs];

		if(!PixelFormat)
		{
			if(Error)
				*Error = STR("Failed to create OpenGL pixel format");

			return false;
		}

		OpenGL->View = [[NSOpenGLView alloc] initWithFrame:Window.contentView.bounds pixelFormat:PixelFormat];

		if(!OpenGL->View)
		{
			if(Error)
				*Error = STR("Failed to create OpenGL view");

			return false;
		}

		NSOpenGLContext* Context = OpenGL->View.openGLContext;

		if(!Context)
		{
			if(Error)
				*Error = STR("Failed to get OpenGL Context from view");

			return false;
		}

		[Window.contentView addSubview:OpenGL->View];
		[Context makeCurrentContext];

#define GL_FUNC(name, ret, params) \
		OpenGL->CONCAT(GL_PREFIX, name) = (ret(OPENGL_CALL*)params)dlsym(OpenGL->OpenGLModuleHandle, STRINGIFY(GL_PREFIX) #name); \
		if(!OpenGL->gl ## name){ \
			if(Error) \
				*Error = STR("Failed to load OpenGL function '" STRINGIFY(GL_PREFIX) #name "'"); \
			return false; \
		}
		ALL_GL_FUNCS
#undef GL_FUNC

		DebugLog(OpenGL->Os, OsDebugMessage_Info, "GL_VENDOR:   %s", OpenGL->glGetString(GL_VENDOR));
		DebugLog(OpenGL->Os, OsDebugMessage_Info, "GL_RENDERER: %s", OpenGL->glGetString(GL_RENDERER));
		DebugLog(OpenGL->Os, OsDebugMessage_Info, "GL_VERSION:  %s", OpenGL->glGetString(GL_VERSION));

		return true;
	}
}

void OpenGLOsShutdown(struct opengl_renderer* OpenGL)
{
	@autoreleasepool
	{
		if(OpenGL->View.openGLContext == NSOpenGLContext.currentContext)
			[NSOpenGLContext clearCurrentContext];

		[OpenGL->View clearGLContext];
		[OpenGL->View removeFromSuperview];
		OpenGL->View = nil;
		dlclose(OpenGL->OpenGLModuleHandle);
	}
}

b32 OpenGLOsBeginFrame(struct opengl_renderer* OpenGL, u32 Width, u32 Height, f32 ScaleFactor)
{
	@autoreleasepool
	{
		UNUSED(ScaleFactor);

		NSRect Rect = NSMakeRect(0, 0, Width, Height);

		if(!NSEqualRects(Rect, OpenGL->View.frame))
			[OpenGL->View setFrame:Rect];

		return true;
	}
}

void OpenGLOsEndFrame(struct opengl_renderer* OpenGL)
{
	UNUSED(OpenGL);
}

void OpenGLOsPresent(struct opengl_renderer* OpenGL)
{
	@autoreleasepool
	{
		[OpenGL->View.openGLContext flushBuffer];
	}
}

#import "render_opengl_1.5.c"
