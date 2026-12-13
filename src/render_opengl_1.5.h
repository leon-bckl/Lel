#ifndef LEL_RENDER_OPENGL15_H
#define LEL_RENDER_OPENGL15_H

#include "lel/mem.h"
#include "lel/opengl.h"
#include "lel/gfx.h"

#ifdef OS_MACOS
#ifdef __OBJC__
@class NSOpenGLView;
#else
typedef void NSOpenGLView;
#endif
#endif

typedef struct OsInterface OsInterface;

typedef struct OpenGLVertexComponent{
	u32                 offset;
	u32                 stride;
	GfxVtxCompType type;
} OpenGLVertexComponent;

typedef struct OpenGLVtxFmt{
	struct OpenGLVtxFmt*       next;
	GfxResId                   id;
	u32                        bufferCount;
	struct{
		u32                  componentCount;
		OpenGLVertexComponent components[GfxVtxComp_MAX];
	} componentsByBufferIndex[GFX_MAX_VTX_BUFS];
} OpenGLVtxFmt;

ENUM(OpenGLResourceType, u32){
	OpenGLResource_VertexBuffer,
	OpenGLResource_IndexBuffer,
	OpenGLResource_Texture
};

typedef struct OpenGLResource{
	OpenGLResourceType        type;
	GfxResId                  id;
	struct OpenGLResource*    next;
	GLuint                    handle;
} OpenGLResource;

ENUM(OpenGLState, u32){
	OpenGLState_Texture2D,
	OpenGLState_Blend,
	OpenGLState_MAX
};

INLINE GLenum opengl_state_to_gl(OpenGLState state){
	const GLenum glState[] = {
		GL_TEXTURE_2D,
		GL_BLEND
	};

	return glState[state];
}

ENUM(OpenGLClientState, u32){
	OpenGLClientState_VertexArray,
	OpenGLClientState_NormalArray,
	OpenGLClientState_ColorArray,
	OpenGLClientState_TexCoordArray,
	OpenGLClientState_MAX
};

INLINE GLenum opengl_client_state_to_gl(OpenGLClientState clientState){
	const GLenum glState[] = {
		GL_VERTEX_ARRAY,
		GL_NORMAL_ARRAY,
		GL_COLOR_ARRAY,
		GL_TEXTURE_COORD_ARRAY
	};

	return glState[clientState];
}

#define VERTEX_FORMAT_LOOKUP_SIZE 32
#define RESOURCE_LOOKUP_SIZE 1024

typedef struct OpenGLRenderer{
	void* openGLModuleHandle;
#ifdef OS_MACOS
	NSOpenGLView* view;
#endif

#ifdef OS_WINDOWS
	HDC   deviceContext;
	HGLRC openGLContext;

	/* user32 */
#undef USER32_FUNCS
#define USER32_FUNCS \
	WIN32_FUNC(GetDC, HDC, (HWND hWnd))

#define WIN32_FUNC(name, ret, args) ret(WINAPI*name)args;
	USER32_FUNCS
#undef WIN32_FUNC

	/* gdi32 */

	HMODULE gdi32Dll;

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

	OsInterface*          os;
	Arena                 memory;
	usize                 maxMemory;

	b8                    state[OpenGLState_MAX];
	b8                    clientState[OpenGLClientState_MAX];

	OpenGLVtxFmt*         currentVertexFormat;
	u32                   currentVertexBufferCount;
	GLuint                currentVertexBuffers[GFX_MAX_VTX_BUFS];
	GLuint                currentIndexBuffer;
	GfxIdxType            currentIndexBufferType;

	GfxMaterial           currentMaterial;
	GLuint                currentTexture;

	OpenGLVtxFmt*         firstFreeVertexFormat;
	OpenGLResource*       firstFreeResource;
	OpenGLVtxFmt*         vertexFormatLookup[VERTEX_FORMAT_LOOKUP_SIZE];
	OpenGLResource*       resourceLookup[RESOURCE_LOOKUP_SIZE];
} OpenGLRenderer;

b32  opengl_os_init(OpenGLRenderer* openGL, void* osWindow, Str* error);
void opengl_os_shutdown(OpenGLRenderer* openGL);
b32  opengl_os_begin_frame(OpenGLRenderer* openGL, u32 width, u32 height, f32 scaleFactor);
void opengl_os_end_frame(OpenGLRenderer* openGL);
void opengl_os_present(OpenGLRenderer* openGL);

#endif /* LEL_RENDER_OPENGL15_H */
