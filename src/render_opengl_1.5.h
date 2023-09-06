#ifndef LEL_RENDER_OPENGL15_INCLUDED
#define LEL_RENDER_OPENGL15_INCLUDED

#include "lel/memory.h"
#include "lel/opengl.h"
#include "lel/render.h"

#if PLATFORM_MACOS
#ifdef __OBJC__
@class NSOpenGLView;
#else
typedef void NSOpenGLView;
#endif
#endif

struct platform_interface;

struct opengl_vertex_format{
	struct opengl_vertex_format* Next;
	render_resource_id           Id;
	u32                          BufferCount;
	struct{
		u32                        Offset;
		u32                        Stride;
		enum_vertex_component_type Type;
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

	union{
		GLuint VBO;
		GLuint EBO;
		GLuint Texture;
	};
};

#define VERTEX_FORMAT_LOOKUP_SIZE 32
#define RESOURCE_LOOKUP_SIZE 1024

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

	struct platform_interface*    Platform;
	struct memory_arena           Memory;
	usize                         MaxMemory;

	b8                            ClientState[OpenGLClientState_MAX];

	struct opengl_vertex_format*  CurrentVertexFormat;
	u32                           CurrentVertexBufferCount;
	GLuint                        CurrentVertexBuffers[MAX_VERTEX_BUFFERS];
	GLuint                        CurrentIndexBuffer;
	enum_render_index_buffer_type CurrentIndexBufferType;

	struct opengl_vertex_format*  FirstFreeVertexFormat;
	struct opengl_resource*       FirstFreeResource;
	struct opengl_vertex_format*  VertexFormatLookup[VERTEX_FORMAT_LOOKUP_SIZE];
	struct opengl_resource*       ResourceLookup[RESOURCE_LOOKUP_SIZE];
};

b32 PlatformInitOpenGL(struct opengl_renderer* OpenGL, void* PlatformWindow, struct string* Error);
void PlatformShutdownOpenGL(struct opengl_renderer* OpenGL);
b32 PlatformBeginFrameOpenGL(struct opengl_renderer* OpenGL, u32 Width, u32 Height, f32 ScaleFactor);
void PlatformEndFrameOpenGL(struct opengl_renderer* OpenGL);
void PlatformPresentOpenGL(struct opengl_renderer* OpenGL);

#endif /* LEL_RENDER_OPENGL15_INCLUDED */
