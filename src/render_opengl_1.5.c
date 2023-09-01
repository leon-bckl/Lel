#include "lel/render.h"
#include "lel/platform.h"

#include "render_opengl_1.5.h"

b32 PlatformInitOpenGL(struct opengl_renderer* OpenGL, void* PlatformWindow, struct string* Error);
void PlatformShutdownOpenGL(struct opengl_renderer* OpenGL);
b32 PlatformBeginFrameOpenGL(struct opengl_renderer* OpenGL, u32 Width, u32 Height, f32 ScaleFactor);
void PlatformEndFrameOpenGL(struct opengl_renderer* OpenGL);
void PlatformPresentOpenGL(struct opengl_renderer* OpenGL);

static RENDERER_INITIALIZE(OpenGLInitialize){
	UNUSED(MemorySize);

	struct opengl_renderer* OpenGL = Memory;
	Platform->CommitMemory(Memory, sizeof(*OpenGL));
	Renderer->Data = OpenGL;

	b32 Status = PlatformInitOpenGL(OpenGL, PlatformWindow, Error);

	if(Status){
		OpenGL->glEnableClientState(GL_VERTEX_ARRAY);
		OpenGL->glEnableClientState(GL_COLOR_ARRAY);
	}

	return Status;
}

static RENDERER_SHUTDOWN(OpenGLShutdown){
	struct opengl_renderer* OpenGL = Renderer->Data;
	PlatformShutdownOpenGL(OpenGL);
}

static RENDERER_BEGIN_FRAME(OpenGLBeginFrame){
	struct opengl_renderer* OpenGL = Renderer->Data;

	return PlatformBeginFrameOpenGL(OpenGL, Width, Height, ScaleFactor);
}

static RENDERER_END_FRAME(OpenGLEndFrame){
	struct opengl_renderer* OpenGL = Renderer->Data;
	PlatformEndFrameOpenGL(OpenGL);
}

static RENDERER_PRESENT(OpenGLPresent){
	PlatformPresentOpenGL(Renderer->Data);
}

static RENDERER_CLEAR(OpenGLClear){
	struct opengl_renderer* OpenGL = Renderer->Data;
	GLbitfield Mask = 0;

	if(ClearColor){
		Mask |= GL_COLOR_BUFFER_BIT;
		OpenGL->glClearColor((f32)Color.R / 255, (f32)Color.G / 255, (f32)Color.B / 255, (f32)Color.A / 255);
	}

	if(ClearDepth){
		Mask |= GL_DEPTH_BUFFER_BIT;
		OpenGL->glClearDepth(Depth);
	}

	if(ClearStencil){
		Mask |= GL_STENCIL_BUFFER_BIT;
		OpenGL->glClearStencil(Stencil);
	}

	OpenGL->glClear(Mask);
}

static RENDERER_DEFINE_VERTEX_FORMAT(OpenGLDefineVertexFormat){
	UNUSED(Id);

	if(Desc->BufferCount > 1)
		return false;

	struct opengl_renderer* OpenGL = Renderer->Data;

	for(u32 i = 0; i < Desc->ComponentCount; ++i){
		if(Desc->Components[i].Type == VertexComponent_Position)
			OpenGL->glVertexPointer(3, GL_FLOAT, (GLsizei)Desc->Stride, (void*)(uptr)Desc->Components[i].Offset);
		else if(Desc->Components[i].Type == VertexComponent_Color)
			OpenGL->glColorPointer(3, GL_UNSIGNED_BYTE, (GLsizei)Desc->Stride, (void*)(uptr)Desc->Components[i].Offset);
	}

	return true;
}

static RENDERER_SET_VERTEX_FORMAT(OpenGLSetVertexFormat){
	UNUSED(Renderer);
	UNUSED(Id);
}

static RENDERER_VERTEX_BUFFER_DATA(OpenGLVertexBufferData){
	UNUSED(Id);

	struct opengl_renderer* OpenGL = Renderer->Data;

	if(OpenGL->VBO == GL_NONE)
		OpenGL->glGenBuffers(1, &OpenGL->VBO);

	OpenGL->glBindBuffer(GL_ARRAY_BUFFER, OpenGL->VBO);
	OpenGL->glBufferData(GL_ARRAY_BUFFER, (GLsizeiptr)Size, Data, GL_DYNAMIC_DRAW);
}

static RENDERER_SET_VERTEX_BUFFERS(OpenGLSetVertexBuffers){
	UNUSED(Ids);
	UNUSED(Count);

	struct opengl_renderer* OpenGL = Renderer->Data;
	OpenGL->glBindBuffer(GL_ARRAY_BUFFER, OpenGL->VBO);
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
	struct opengl_renderer* OpenGL = Renderer->Data;
	GLenum OpenGLPrimitive;

	switch(Primitive){
	case RenderPrimitive_Points:
		OpenGLPrimitive = GL_POINTS;
		break;
	case RenderPrimitive_Lines:
		OpenGLPrimitive = GL_LINES;
		break;
	case RenderPrimitive_LineStrip:
		OpenGLPrimitive = GL_LINE_STRIP;
		break;
	case RenderPrimitive_Triangles:
		OpenGLPrimitive = GL_TRIANGLES;
		break;
	case RenderPrimitive_TriangleStrip:
		OpenGLPrimitive = GL_TRIANGLE_STRIP;
		break;
	default:
		ASSERT(!"Invalid render primitive");
		return;
	}

	OpenGL->glVertexPointer(3, GL_FLOAT, 16, (void*)(uptr)0);
	OpenGL->glColorPointer(3, GL_UNSIGNED_BYTE, 16, (void*)(uptr)12);

	OpenGL->glDrawArrays(OpenGLPrimitive, (GLint)FirstVertex, (GLint)VertexCount);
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
