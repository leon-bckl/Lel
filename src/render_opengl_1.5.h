#ifndef LEL_RENDER_OPENGL15_INCLUDED
#define LEL_RENDER_OPENGL15_INCLUDED

#include "lel/memory.h"
#include "lel/opengl.h"
#include "lel/render.h"

#if OS_MACOS
#ifdef __OBJC__
@class NSOpenGLView;
#else
typedef void NSOpenGLView;
#endif
#endif

struct os_interface;

struct opengl_vertex_component{
	u32                        Offset;
	u32                        Stride;
	enum_vertex_component_type Type;
};

struct opengl_vertex_format{
	struct opengl_vertex_format* Next;
	render_resource_id           Id;
	u32                          BufferCount;
	struct{
		u32                            ComponentCount;
		struct opengl_vertex_component Components[VertexComponent_MAX];
	} ComponentsByBufferIndex[MAX_VERTEX_BUFFERS];
};

ENUM(opengl_resource_type, u32){
	OpenGLResource_VertexBuffer,
	OpenGLResource_IndexBuffer,
	OpenGLResource_Texture
};

struct opengl_resource{
	enum_opengl_resource_type Type;
	render_resource_id        Id;
	struct opengl_resource*   Next;
	GLuint                    Handle;
};

ENUM(opengl_state, u32){
	OpenGLState_Texture2D,
	OpenGLState_Blend,
	OpenGLState_MAX
};

INLINE GLenum OpenGLState(enum_opengl_state State){
	const GLenum GLState[] = {
		GL_TEXTURE_2D,
		GL_BLEND
	};

	return GLState[State];
}

ENUM(opengl_client_state, u32){
	OpenGLClientState_VertexArray,
	OpenGLClientState_NormalArray,
	OpenGLClientState_ColorArray,
	OpenGLClientState_TexCoordArray,
	OpenGLClientState_MAX
};

INLINE GLenum OpenGLClientState(enum_opengl_client_state ClientState){
	const GLenum GLState[] = {
		GL_VERTEX_ARRAY,
		GL_NORMAL_ARRAY,
		GL_COLOR_ARRAY,
		GL_TEXTURE_COORD_ARRAY
	};

	return GLState[ClientState];
}

#define VERTEX_FORMAT_LOOKUP_SIZE 32
#define RESOURCE_LOOKUP_SIZE 1024

struct opengl_renderer{
	void* OpenGLModuleHandle;
#if OS_MACOS
	NSOpenGLView* View;
#endif

#if OS_WINDOWS
	HDC   DeviceContext;
	HGLRC OpenGLContext;

	/* user32 */
#undef USER32_FUNCS
#define USER32_FUNCS \
	WIN32_FUNC(GetDC, HDC, (HWND hWnd))

#define WIN32_FUNC(name, ret, args) ret(WINAPI*name)args;
	USER32_FUNCS
#undef WIN32_FUNC

	/* gdi32 */

	HMODULE Gdi32Dll;

#undef GDI32_FUNCS
#define GDI32_FUNCS \
	WIN32_FUNC(ChoosePixelFormat, int, (HDC hdc, const PIXELFORMATDESCRIPTOR* ppfd)) \
	WIN32_FUNC(SetPixelFormat, BOOL, (HDC hdc, int format, const PIXELFORMATDESCRIPTOR* ppfd)) \
	WIN32_FUNC(SwapBuffers, BOOL, (HDC hdc))

#define WIN32_FUNC(name, ret, args) ret(WINAPI*name)args;
	GDI32_FUNCS
#undef WIN32_FUNC

#define WGL_FUNC(name, ret, params) \
	ret (OPENGL_CALL*wgl ## name) params;
	WGL_BASE_FUNCS
#undef WGL_FUNC
#endif

#define ALL_GL_FUNCS \
	GL_COMMON_BASE_FUNCS \
	GL_15_BASE_FUNCS \
	GL_15_FUNCS

#define GL_FUNC(name, ret, params) \
	ret (OPENGL_CALL*gl ## name) params;
	ALL_GL_FUNCS
#undef GL_FUNC

	struct os_interface*          Os;
	struct memory_arena           Memory;
	usize                         MaxMemory;

	b8                            State[OpenGLState_MAX];
	b8                            ClientState[OpenGLClientState_MAX];

	struct opengl_vertex_format*  CurrentVertexFormat;
	u32                           CurrentVertexBufferCount;
	GLuint                        CurrentVertexBuffers[MAX_VERTEX_BUFFERS];
	GLuint                        CurrentIndexBuffer;
	enum_render_index_buffer_type CurrentIndexBufferType;

	struct render_material        CurrentMaterial;
	GLuint                        CurrentTexture;

	struct opengl_vertex_format*  FirstFreeVertexFormat;
	struct opengl_resource*       FirstFreeResource;
	struct opengl_vertex_format*  VertexFormatLookup[VERTEX_FORMAT_LOOKUP_SIZE];
	struct opengl_resource*       ResourceLookup[RESOURCE_LOOKUP_SIZE];
};

b32  OpenGLOsInit(struct opengl_renderer* OpenGL, void* OsWindow, struct string* Error);
void OpenGLOsShutdown(struct opengl_renderer* OpenGL);
b32  OpenGLOsBeginFrame(struct opengl_renderer* OpenGL, u32 Width, u32 Height, f32 ScaleFactor);
void OpenGLOsEndFrame(struct opengl_renderer* OpenGL);
void OpenGLOsPresent(struct opengl_renderer* OpenGL);

#endif /* LEL_RENDER_OPENGL15_INCLUDED */
