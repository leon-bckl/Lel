#include "lel/render.h"
#include "lel/platform.h"

#include "render_opengl_1.5.h"

b32 PlatformInitOpenGL(struct opengl_renderer* OpenGL, void* PlatformWindow, struct string* Error);
void PlatformShutdownOpenGL(struct opengl_renderer* OpenGL);

static RENDERER_INITIALIZE(OpenGLInitialize){
	UNUSED(MemorySize);

	struct opengl_renderer* OpenGL = Memory;
	Platform->CommitMemory(Memory, sizeof(*OpenGL));
	Renderer->Data = OpenGL;

	return PlatformInitOpenGL(OpenGL, PlatformWindow, Error);
}

static RENDERER_SHUTDOWN(OpenGLShutdown){
	struct opengl_renderer* OpenGL = Renderer->Data;
	PlatformShutdownOpenGL(OpenGL);
}

static RENDERER_BEGIN_FRAME(OpenGLBeginFrame){
	UNUSED(Renderer);
	UNUSED(Width);
	UNUSED(Height);
	UNUSED(ScaleFactor);
	return true;
}

static RENDERER_END_FRAME(OpenGLEndFrame){
	UNUSED(Renderer);
}

static RENDERER_PRESENT(OpenGLPresent){
	UNUSED(Renderer);
}

static RENDERER_CLEAR(OpenGLClear){
	UNUSED(Renderer);
	UNUSED(ClearColor);
	UNUSED(Color);
	UNUSED(ClearDepth);
	UNUSED(Depth);
	UNUSED(ClearStencil);
	UNUSED(Stencil);
}

static RENDERER_DEFINE_VERTEX_FORMAT(OpenGLDefineVertexFormat){
	UNUSED(Renderer);
	UNUSED(Id);
	UNUSED(Desc);
	return false;
}

static RENDERER_SET_VERTEX_FORMAT(OpenGLSetVertexFormat){
	UNUSED(Renderer);
	UNUSED(Id);
}

static RENDERER_VERTEX_BUFFER_DATA(OpenGLVertexBufferData){
	UNUSED(Renderer);
	UNUSED(Id);
	UNUSED(Data);
	UNUSED(Size);
}

static RENDERER_SET_VERTEX_BUFFERS(OpenGLSetVertexBuffers){
	UNUSED(Renderer);
	UNUSED(Ids);
	UNUSED(Count);
}

static RENDERER_FREE_RESOURCE(OpenGLFreeResource){
	UNUSED(Renderer);
	UNUSED(Id);
}

static RENDERER_SET_MATERIAL(OpenGLSetMaterial){
	UNUSED(Renderer);
	UNUSED(Material);
}

static RENDERER_DRAW(OpenGLDraw){
	UNUSED(Renderer);
	UNUSED(Primitive);
	UNUSED(FirstVertex);
	UNUSED(VertexCount);
}

static RENDERER_DRAW_INDEXED(OpenGLDrawIndexed){
	UNUSED(Renderer);
	UNUSED(Primitive);
	UNUSED(FirstVertex);
	UNUSED(FirstIndex);
	UNUSED(IndexCount);
}

static RENDERER_QUERY_INTERFACE(OpenGLQueryInterface){
	UNUSED(Renderer);
	UNUSED(Id);
	return NULL;
}

EXPORT INITIALIZE_RENDER_INTERFACE(InitializeRenderInterface){
	Renderer->RendererName = STR("OpenGL 1.5");
	INITIALIZE_RENDER_INTERFACE_FUNCTIONS(OpenGL);
}
