#ifndef LEL_RENDER_OPENGL15_INCLUDED
#define LEL_RENDER_OPENGL15_INCLUDED

#include "lel/global.h"

#ifdef __OBJC__
@class NSOpenGLView;
#else
typedef void NSOpenGLView;
#endif

struct opengl_renderer{
	void* OpenGLModuleHandle;
#if PLATFORM_MACOS
	NSOpenGLView* View;
#endif
};

#endif /* LEL_RENDER_OPENGL15_INCLUDED */
