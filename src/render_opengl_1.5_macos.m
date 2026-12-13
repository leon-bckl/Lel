#import "render_opengl_1.5.h"

#define GL_SILENCE_DEPRECATION
#import <AppKit/AppKit.h>
#import <dlfcn.h>
#import "lel/os.h"

static void debug_log(const OsInterface* os, OsDbgMsgType type, const char* fmt, ...)
{
	char buffer[1024];
	va_list ap;
	va_start(ap, fmt);
	int len = vsnprintf(buffer, sizeof(buffer), fmt, ap);
	va_end(ap);

	if(len > 0)
	{
		if(len > (int)sizeof(buffer))
			len = sizeof(buffer);

		os_msg_debug(os, type, make_str((const u8*)buffer, (usize)len));
	}
}

b32 opengl_os_init(OpenGLRenderer* openGL, void* osWindow, Str* error)
{
	@autoreleasepool
	{
		openGL->openGLModuleHandle = dlopen("/System/Library/Frameworks/OpenGL.framework/Versions/Current/OpenGL", RTLD_LAZY);

		if(!openGL->openGLModuleHandle)
		{
			if(error)
				*error = STR("Failed to load the OpenGL library");

			return false;
		}

		NSWindow* window = (__bridge NSWindow*)osWindow;
		NSOpenGLPixelFormatAttribute pixelFormatAttribs[] =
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

		NSOpenGLPixelFormat* pixelFormat = [[NSOpenGLPixelFormat alloc] initWithAttributes:pixelFormatAttribs];

		if(!pixelFormat)
		{
			if(error)
				*error = STR("Failed to create OpenGL pixel format");

			return false;
		}

		openGL->view = [[NSOpenGLView alloc] initWithFrame:window.contentView.bounds pixelFormat:pixelFormat];

		if(!openGL->view)
		{
			if(error)
				*error = STR("Failed to create OpenGL view");

			return false;
		}

		NSOpenGLContext* context = openGL->view.openGLContext;

		if(!context)
		{
			if(error)
				*error = STR("Failed to get OpenGL Context from view");

			return false;
		}

		[window.contentView addSubview:openGL->view];
		[context makeCurrentContext];

#define GL_FUNC(name, ret, params) \
		openGL->CONCAT(GL_PREFIX, name) = (ret(OPENGL_CALL*)params)dlsym(openGL->openGLModuleHandle, STRINGIFY(GL_PREFIX) #name); \
		if(!openGL->gl ## name){ \
			if(error) \
				*error = STR("Failed to load OpenGL function '" STRINGIFY(GL_PREFIX) #name "'"); \
			return false; \
		}
		ALL_GL_FUNCS
#undef GL_FUNC

		debug_log(openGL->os, OsDbgMsg_Info, "GL_VENDOR:   %s", openGL->glGetString(GL_VENDOR));
		debug_log(openGL->os, OsDbgMsg_Info, "GL_RENDERER: %s", openGL->glGetString(GL_RENDERER));
		debug_log(openGL->os, OsDbgMsg_Info, "GL_VERSION:  %s", openGL->glGetString(GL_VERSION));

		return true;
	}
}

void opengl_os_shutdown(OpenGLRenderer* openGL)
{
	@autoreleasepool
	{
		if(openGL->view.openGLContext == NSOpenGLContext.currentContext)
			[NSOpenGLContext clearCurrentContext];

		[openGL->view clearGLContext];
		[openGL->view removeFromSuperview];
		openGL->view = nil;
		dlclose(openGL->openGLModuleHandle);
	}
}

b32 opengl_os_begin_frame(OpenGLRenderer* openGL, u32 width, u32 height, f32 scaleFactor)
{
	@autoreleasepool
	{
		UNUSED(scaleFactor);

		NSRect rect = NSMakeRect(0, 0, width, height);

		if(!NSEqualRects(rect, openGL->view.frame))
			[openGL->view setFrame:rect];

		return true;
	}
}

void opengl_os_end_frame(OpenGLRenderer* openGL)
{
	UNUSED(openGL);
}

void opengl_os_present(OpenGLRenderer* openGL)
{
	@autoreleasepool
	{
		[openGL->view.openGLContext flushBuffer];
	}
}

#import "render_opengl_1.5.c"
