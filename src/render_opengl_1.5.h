#ifndef LEL_RENDER_OPENGL15_INCLUDED
#define LEL_RENDER_OPENGL15_INCLUDED

#include "lel/global.h"
#include "lel/opengl.h"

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

#define ALL_GL_FUNCS \
	GL_COMMON_BASE_FUNCS \
	GL_15_BASE_FUNCS \
	GL_15_FUNCS

#define GL_FUNC(name, ret, params) \
	ret (OPENGL_CALL*gl ## name) params;
	ALL_GL_FUNCS
#undef GL_FUNC

	 GLuint VBO;
};

#endif /* LEL_RENDER_OPENGL15_INCLUDED */
