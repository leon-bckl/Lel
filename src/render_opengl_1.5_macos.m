#import "render_opengl_1.5.h"

#define GL_SILENCE_DEPRECATION
#import <AppKit/AppKit.h>
#import <dlfcn.h>

static b32 g_ConsoleLogEnabled = false;

static void ConsoleLog(NSString* Fmt, ...)
{
	if(!g_ConsoleLogEnabled)
		return;

	@autoreleasepool
	{
		va_list ap;
		va_start(ap, Fmt);
		NSString* Str = [[NSString alloc] initWithFormat:Fmt arguments:ap];
		va_end(ap);
		NSLog(@"%@", Str);
	}
}

b32 OpenGLPlatformInit(struct opengl_renderer* OpenGL, void* PlatformWindow, struct string* Error)
{
	@autoreleasepool
	{
		for(NSUInteger i = 0; i < NSProcessInfo.processInfo.arguments.count; ++i)
		{
			if([NSProcessInfo.processInfo.arguments[i] caseInsensitiveCompare:@"--console-log"] == 0)
			{
				g_ConsoleLogEnabled = true;
				break;
			}
		}

		OpenGL->OpenGLModuleHandle = dlopen("/System/Library/Frameworks/OpenGL.framework/Versions/Current/OpenGL", RTLD_LAZY);

		if(!OpenGL->OpenGLModuleHandle)
		{
			if(Error)
				*Error = STR("Failed to load the OpenGL library");

			return false;
		}

		NSWindow* Window = (__bridge NSWindow*)PlatformWindow;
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

		ConsoleLog(@"GL_VENDOR:   %s", OpenGL->glGetString(GL_VENDOR));
		ConsoleLog(@"GL_RENDERER: %s", OpenGL->glGetString(GL_RENDERER));
		ConsoleLog(@"GL_VERSION:  %s", OpenGL->glGetString(GL_VERSION));

		return true;
	}
}

void OpenGLPlatformShutdown(struct opengl_renderer* OpenGL)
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

b32 OpenGLPlatformBeginFrame(struct opengl_renderer* OpenGL, u32 Width, u32 Height, f32 ScaleFactor)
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

void OpenGLPlatformEndFrame(struct opengl_renderer* OpenGL)
{
	UNUSED(OpenGL);
}

void OpenGLPlatformPresent(struct opengl_renderer* OpenGL)
{
	@autoreleasepool
	{
		[OpenGL->View.openGLContext flushBuffer];
	}
}

#import "render_opengl_1.5.c"
