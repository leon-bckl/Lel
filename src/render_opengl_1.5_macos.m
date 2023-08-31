#import "render_opengl_1.5.h"

#import "lel/render.h"

#define GL_SILENCE_DEPRECATION
#import <AppKit/AppKit.h>
#import <dlfcn.h>

b32 PlatformInitOpenGL(struct opengl_renderer* OpenGL, void* PlatformWindow, struct string* Error){
	@autoreleasepool{
		OpenGL->OpenGLModuleHandle = dlopen("/System/Library/Frameworks/OpenGL.framework/Versions/Current/OpenGL", RTLD_LAZY);

		if(!OpenGL->OpenGLModuleHandle){
			if(Error)
				*Error = STR("Failed to load the OpenGL library");

			return false;
		}

		NSWindow* Window = (__bridge NSWindow*)PlatformWindow;
		NSOpenGLPixelFormatAttribute PixelFormatAttribs[] = {
			NSOpenGLPFAOpenGLProfile, NSOpenGLProfileVersionLegacy,
			NSOpenGLPFAColorSize, 24,
			NSOpenGLPFAAlphaSize, 8,
			NSOpenGLPFADoubleBuffer,
			NSOpenGLPFAAccelerated,
			0
		};

		NSOpenGLPixelFormat* PixelFormat = [[NSOpenGLPixelFormat alloc] initWithAttributes:PixelFormatAttribs];

		if(!PixelFormat){
			if(Error)
				*Error = STR("Failed to create OpenGL pixel format");

			return false;
		}

		OpenGL->View = [[NSOpenGLView alloc] initWithFrame:Window.contentView.bounds pixelFormat:PixelFormat];

		if(!OpenGL->View){
			if(Error)
				*Error = STR("Failed to create OpenGL view");

			return false;
		}

		NSOpenGLContext* Context = OpenGL->View.openGLContext;

		if(!Context){
			if(Error)
				*Error = STR("Failed to get OpenGL Context from view");

			return false;
		}

		[Window.contentView addSubview:OpenGL->View];
		[Context makeCurrentContext];

		return true;
	}
}

void PlatformShutdownOpenGL(struct opengl_renderer* OpenGL){
	@autoreleasepool{
		if(OpenGL->View.openGLContext == NSOpenGLContext.currentContext)
			[NSOpenGLContext clearCurrentContext];

		[OpenGL->View clearGLContext];
		[OpenGL->View removeFromSuperview];
		OpenGL->View = nil;
		dlclose(OpenGL->OpenGLModuleHandle);
	}
}

#import "render_opengl_1.5.c"
