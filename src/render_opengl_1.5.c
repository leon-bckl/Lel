#include "lel/render.h"
#include "lel/os.h"

#include "render_opengl_1.5.h"

static void* OpenGLPushMem(struct opengl_renderer* OpenGL, usize Size, usize Alignment)
{
	ASSERT(IS_POW2(Alignment));
	void* Result = PushMemoryAligned(&OpenGL->Memory, Size, Alignment);

	if(!Result && OpenGL->Memory.Size < OpenGL->MaxMemory)
	{
		usize NewMemorySize = ALIGN_UP(OpenGL->Memory.Size + Size, OpenGL->Os->PageSize);
		NewMemorySize = MIN(NewMemorySize, OpenGL->MaxMemory);

		if(OpenGL->Os->CommitMemory((u8*)OpenGL->Memory.Memory + OpenGL->Memory.Size, NewMemorySize - OpenGL->Memory.Size))
		{
			OpenGL->Memory.Size = NewMemorySize;
			Result = PushMemoryAligned(&OpenGL->Memory, Size, Alignment);
		}
		else
		{
			OpenGL->Os->UserMessage(OsMessage_FatalError, STR("OpenGL renderer failed to commit memory"));
		}
	}

	if(!Result)
		OpenGL->Os->UserMessage(OsMessage_FatalError, STR("OpenGL renderer out of memory"));

	return Result;
}

#define OPENGL_PUSH_TYPE(opengl, type) \
	OpenGLPushMem(opengl, sizeof(type), ALIGNOF(type))

#define OPENGL_PUSH_ARRAY(opengl, type, size) \
	OpenGLPushMem(opengl, sizeof(type) * (size), ALIGNOF(type))

static void OpenGLInitVertexFormat(struct opengl_vertex_format* Format, const struct vertex_buffer_desc* Desc)
{
	for(u32 i = 0; i < Desc->ComponentCount; ++i)
	{
		const u32 BufferIndex = Desc->Components[i].BufferIndex;
		const u32 ComponentIndex = Format->ComponentsByBufferIndex[BufferIndex].ComponentCount++;
		Format->ComponentsByBufferIndex[BufferIndex].Components[ComponentIndex].Offset = Desc->Components[i].Offset;
		Format->ComponentsByBufferIndex[BufferIndex].Components[ComponentIndex].Stride = Desc->Components[i].Stride;
		Format->ComponentsByBufferIndex[BufferIndex].Components[ComponentIndex].Type = Desc->Components[i].Type;
		Format->BufferCount = MAX(Format->BufferCount, BufferIndex + 1);
	}
}

static struct opengl_vertex_format* OpenGLGetVertexFormat(struct opengl_renderer* OpenGL, render_resource_id Id)
{
	for(struct opengl_vertex_format* V = OpenGL->VertexFormatLookup[Id & (VERTEX_FORMAT_LOOKUP_SIZE - 1)]; V; V = V->Next)
	{
		if(V->Id == Id)
			return V;
	}

	return NULL;
}

#define VERTEX_FORMAT_POOL_SIZE 16

static struct opengl_vertex_format* OpenGLCreateVertexFormat(struct opengl_renderer* OpenGL, render_resource_id Id, const struct vertex_buffer_desc* Desc)
{
	ASSERT(!OpenGLGetVertexFormat(OpenGL, Id));

	if(!OpenGL->FirstFreeVertexFormat)
	{
		struct opengl_vertex_format* V = OPENGL_PUSH_ARRAY(OpenGL, struct opengl_vertex_format, VERTEX_FORMAT_POOL_SIZE);

		for(u32 i = 0; i < VERTEX_FORMAT_POOL_SIZE - 1; ++i)
			V[i].Next = &V[i + 1];

		OpenGL->FirstFreeVertexFormat = V;
	}

	struct opengl_vertex_format* VertexFormat = OpenGL->FirstFreeVertexFormat;
	OpenGL->FirstFreeVertexFormat = VertexFormat->Next;
	VertexFormat->Id = Id;
	u32 LookupIndex = Id & (VERTEX_FORMAT_LOOKUP_SIZE - 1);
	VertexFormat->Next = OpenGL->VertexFormatLookup[LookupIndex];
	OpenGL->VertexFormatLookup[LookupIndex] = VertexFormat;

	OpenGLInitVertexFormat(VertexFormat, Desc);

	return VertexFormat;
}

static u32 ResourceLookupIndexFromId(render_resource_id Id)
{
	return Id & (RESOURCE_LOOKUP_SIZE - 1);
}

static struct opengl_resource* OpenGLGetResource(const struct opengl_renderer* OpenGL, render_resource_id Id)
{
	for(struct opengl_resource* R = OpenGL->ResourceLookup[ResourceLookupIndexFromId(Id)]; R; R = R->Next)
	{
		if(R->Id == Id)
			return R;
	}

	return NULL;
}

#define RESOURCE_POOL_SIZE 64

static struct opengl_resource* OpenGLCreateResource(struct opengl_renderer* OpenGL, enum_opengl_resource_type Type, render_resource_id Id)
{
	ASSERT(!OpenGLGetResource(OpenGL, Id));

	if(!OpenGL->FirstFreeResource)
	{
		struct opengl_resource* R = OPENGL_PUSH_ARRAY(OpenGL, struct opengl_resource, RESOURCE_POOL_SIZE);

		for(u32 i = 0; i < RESOURCE_POOL_SIZE - 1; ++i)
			R[i].Next = &R[i + 1];

		OpenGL->FirstFreeResource = R;
	}

	struct opengl_resource* Resource    = OpenGL->FirstFreeResource;
	OpenGL->FirstFreeResource           = Resource->Next;
	Resource->Type                      = Type;
	Resource->Id                        = Id;
	const u32 LookupIndex               = Id & (RESOURCE_LOOKUP_SIZE - 1);
	Resource->Next                      = OpenGL->ResourceLookup[LookupIndex];
	OpenGL->ResourceLookup[LookupIndex] = Resource;

	switch(Type)
	{
	case OpenGLResource_VertexBuffer:
	case OpenGLResource_IndexBuffer:
		OpenGL->glGenBuffers(1, &Resource->Handle);
		break;
	case OpenGLResource_Texture:
		OpenGL->glGenTextures(1, &Resource->Handle);
		break;
	default:
		ASSERT(!"Invalid resource type");
	}

	return Resource;
}

/*
 * Render interface
 */

static RENDERER_INITIALIZE(OpenGLInitialize)
{
	const usize InitialCommit = ALIGN_UP(sizeof(struct opengl_renderer), Os->PageSize);

	if(InitialCommit > MemorySize)
	{
		if(Error)
			*Error = STR("Insufficient memory for OpenGL renderer");

		return false;
	}

	if(!Os->CommitMemory(Memory, InitialCommit))
	{
		if(Error)
			*Error = STR("Failed to commit memory for OpenGL renderer");

		return false;
	}

	struct memory_arena Arena = MakeArena(Memory, InitialCommit);
	struct opengl_renderer* OpenGL = PUSH_TYPE(&Arena, struct opengl_renderer);
	ASSERT(OpenGL);

	OpenGL->Os        = Os;
	OpenGL->Memory    = Arena;
	OpenGL->MaxMemory = MemorySize;
	Renderer->Data    = OpenGL;

	const b32 Success = OpenGLOsInit(OpenGL, OsWindow, Error);

	if(Success)
	{
		OpenGL->glMatrixMode(GL_TEXTURE);
		OpenGL->glScalef(1.0f, -1.0f, 1.0f);
	}

	return Success;
}

static RENDERER_SHUTDOWN(OpenGLShutdown)
{
	OpenGLOsShutdown(Renderer->Data);
}

static RENDERER_BEGIN_FRAME(OpenGLBeginFrame)
{
	return OpenGLOsBeginFrame(Renderer->Data, Width, Height, ScaleFactor);
}

static RENDERER_END_FRAME(OpenGLEndFrame)
{
	OpenGLOsEndFrame(Renderer->Data);
}

static RENDERER_PRESENT(OpenGLPresent)
{
	OpenGLOsPresent(Renderer->Data);
}

static RENDERER_CLEAR(OpenGLClear)
{
	const struct opengl_renderer* OpenGL = Renderer->Data;
	GLbitfield                    Mask   = 0;

	if(ClearColor)
	{
		Mask |= GL_COLOR_BUFFER_BIT;
		OpenGL->glClearColor((f32)Color.R / 255, (f32)Color.G / 255, (f32)Color.B / 255, (f32)Color.A / 255);
	}

	if(ClearDepth)
	{
		Mask |= GL_DEPTH_BUFFER_BIT;
		OpenGL->glClearDepth(Depth);
	}

	if(ClearStencil)
	{
		Mask |= GL_STENCIL_BUFFER_BIT;
		OpenGL->glClearStencil(Stencil);
	}

	OpenGL->glClear(Mask);
}

static RENDERER_DEFINE_VERTEX_FORMAT(OpenGLDefineVertexFormat)
{
	struct opengl_renderer*      OpenGL       = Renderer->Data;
	struct opengl_vertex_format* VertexFormat = OpenGLGetVertexFormat(OpenGL, Id);

	if(VertexFormat)
	{
		VertexFormat->BufferCount = 0;
		ZeroMemory(VertexFormat->ComponentsByBufferIndex, sizeof(VertexFormat->ComponentsByBufferIndex));
		OpenGLInitVertexFormat(VertexFormat, Desc);
	}
	else
	{
		VertexFormat = OpenGLCreateVertexFormat(OpenGL, Id, Desc);
	}
}

static RENDERER_SET_VERTEX_FORMAT(OpenGLSetVertexFormat)
{
	struct opengl_renderer* OpenGL = Renderer->Data;
	OpenGL->CurrentVertexFormat = OpenGLGetVertexFormat(OpenGL, Id);

	ASSERT(OpenGL->CurrentVertexFormat);
}

static RENDERER_VERTEX_BUFFER_DATA(OpenGLVertexBufferData)
{
	struct opengl_renderer* OpenGL         = Renderer->Data;
	const struct opengl_resource* Resource = OpenGLGetResource(OpenGL, Id);

	if(!Resource)
		Resource = OpenGLCreateResource(OpenGL, OpenGLResource_VertexBuffer, Id);

	ASSERT(Resource->Type == OpenGLResource_VertexBuffer);

	OpenGL->glBindBuffer(GL_ARRAY_BUFFER, Resource->Handle);
	OpenGL->glBufferData(GL_ARRAY_BUFFER, (GLsizeiptr)Size, Data, Storage == RenderStorage_Static ? GL_STATIC_DRAW : GL_DYNAMIC_DRAW);
}

static RENDERER_SET_VERTEX_BUFFERS(OpenGLSetVertexBuffers)
{
	struct opengl_renderer* OpenGL = Renderer->Data;

	for(u32 i = 0; i < Count; ++i)
	{
		struct opengl_resource* Resource = OpenGLGetResource(OpenGL, Ids[i]);

		ASSERT(Resource && Resource->Type == OpenGLResource_VertexBuffer);

		OpenGL->CurrentVertexBuffers[i] = Resource->Handle;
	}

	OpenGL->CurrentVertexBufferCount = Count;
}

static RENDERER_INDEX_BUFFER_DATA(OpenGLIndexBufferData)
{
	struct opengl_renderer*       OpenGL   = Renderer->Data;
	const struct opengl_resource* Resource = OpenGLGetResource(OpenGL, Id);

	if(!Resource)
		Resource = OpenGLCreateResource(OpenGL, OpenGLResource_VertexBuffer, Id);

	ASSERT(Resource->Type == OpenGLResource_VertexBuffer);

	OpenGL->glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, Resource->Handle);
	OpenGL->glBufferData(GL_ELEMENT_ARRAY_BUFFER, (GLsizeiptr)Size, Data, Storage == RenderStorage_Static ? GL_STATIC_DRAW : GL_DYNAMIC_DRAW);
}

static RENDERER_SET_INDEX_BUFFER(OpenGLSetIndexBuffer)
{
	struct opengl_renderer*       OpenGL   = Renderer->Data;
	const struct opengl_resource* Resource = OpenGLGetResource(OpenGL, Id);

	ASSERT(Resource && Resource->Type == OpenGLResource_VertexBuffer);

	if(OpenGL->CurrentIndexBuffer != Resource->Handle)
	{
		OpenGL->glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, Resource->Handle);
		OpenGL->CurrentIndexBuffer = Resource->Handle;
	}

	OpenGL->CurrentIndexBufferType = Type;
}

static RENDERER_TEXTURE_DATA(OpenGLTextureData)
{
	struct opengl_renderer*       OpenGL   = Renderer->Data;
	const struct opengl_resource* Resource = OpenGLGetResource(OpenGL, Id);

	if(!Resource)
		Resource = OpenGLCreateResource(OpenGL, OpenGLResource_Texture, Id);

	ASSERT(Resource->Type == OpenGLResource_Texture);

	GLint InternalFormat;
	GLenum GLFormat;
	GLenum GLType;

	if(Format == TextureFormat_L8)
	{
		InternalFormat = GL_LUMINANCE8;
		GLFormat = GL_LUMINANCE;
		GLType = GL_UNSIGNED_BYTE;
	}
	else if(Format == TextureFormat_RGB5)
	{
		InternalFormat = GL_RGB5;
		GLFormat = GL_RGBA;
		GLType = GL_UNSIGNED_SHORT_5_5_5_1;
	}
	else if(Format == TextureFormat_RGB8)
	{
		InternalFormat = GL_RGB8;
		GLFormat = GL_RGB;
		GLType = GL_UNSIGNED_BYTE;
	}
	else
	{
		ASSERT(Format == TextureFormat_RGBA8);
		InternalFormat = GL_RGBA8;
		GLFormat = GL_RGBA;
		GLType = GL_UNSIGNED_BYTE;
	}

	OpenGL->glBindTexture(GL_TEXTURE_2D, Resource->Handle);
	OpenGL->glTexImage2D(GL_TEXTURE_2D, 0, InternalFormat, (GLsizei)Width, (GLsizei)Height, 0, GLFormat, GLType, Data);
	OpenGL->glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
	OpenGL->glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
}

static RENDERER_SET_TRANSFORM(OpenGLSetTransform)
{
	const struct opengl_renderer* OpenGL = Renderer->Data;
	OpenGL->glMatrixMode(GL_PROJECTION);
	OpenGL->glLoadMatrixf(Matrix);
}

static RENDERER_FREE_RESOURCE(OpenGLFreeResource)
{
	struct opengl_renderer* OpenGL   = Renderer->Data;
	struct opengl_resource* Resource = OpenGLGetResource(OpenGL, Id);

	if(!Resource)
		return;

	switch(Resource->Type)
	{
	case OpenGLResource_VertexBuffer:
	case OpenGLResource_IndexBuffer:
		OpenGL->glDeleteBuffers(1, &Resource->Handle);

		for(u32 i = 0; i < MAX_VERTEX_BUFFERS; ++i)
		{
			if(OpenGL->CurrentVertexBuffers[i] == Resource->Handle)
				OpenGL->CurrentVertexBuffers[i] = GL_NONE;
		}

		if(OpenGL->CurrentIndexBuffer == Resource->Handle)
			OpenGL->CurrentIndexBuffer = GL_NONE;

		break;
	case OpenGLResource_Texture:
		OpenGL->glDeleteTextures(1, &Resource->Handle);
		break;
	default:
		ASSERT(!"Invalid resource type");
	}

	u32 LookupIndex = ResourceLookupIndexFromId(Id);

	for(struct opengl_resource** R = &OpenGL->ResourceLookup[LookupIndex]; *R; R = &(*R)->Next)
	{
		if(*R == Resource)
		{
			*R = Resource->Next;
			Resource->Next = OpenGL->FirstFreeResource;
			OpenGL->FirstFreeResource = Resource;
			break;
		}
	}
}

static RENDERER_SET_MATERIAL(OpenGLSetMaterial)
{
	struct opengl_renderer* OpenGL = Renderer->Data;
	OpenGL->CurrentMaterial = *Material;

	if(Material->ColorSource == MaterialColorSource_Texture)
	{
		struct opengl_resource* Texture = OpenGLGetResource(OpenGL, Material->Texture);

		if(Texture && Texture->Type == OpenGLResource_Texture)
			OpenGL->CurrentTexture = Texture->Handle;
	}
	else
	{
		OpenGL->CurrentTexture = GL_NONE;
	}
}

static void OpenGLCommitRenderState(struct opengl_renderer* OpenGL)
{
	ASSERT(OpenGL->CurrentVertexFormat);
	ASSERT(OpenGL->CurrentVertexFormat->BufferCount <= OpenGL->CurrentVertexBufferCount);

	b8 State[OpenGLState_MAX] = {0};
	b8 ClientState[OpenGLClientState_MAX] = {0};
	b8 UseTexture = false;
	b8 UseVertexColor = false;

	for(u32 BufferIndex = 0; BufferIndex < OpenGL->CurrentVertexFormat->BufferCount; ++BufferIndex)
	{
		OpenGL->glBindBuffer(GL_ARRAY_BUFFER, OpenGL->CurrentVertexBuffers[BufferIndex]);
		const struct opengl_vertex_format* V = OpenGL->CurrentVertexFormat;

		for(u32 ComponentIndex = 0; ComponentIndex < V->ComponentsByBufferIndex[BufferIndex].ComponentCount; ++ComponentIndex)
		{
			const struct opengl_vertex_component* Component = &V->ComponentsByBufferIndex[BufferIndex].Components[ComponentIndex];
			const void*                           Offset    = (void*)(uptr)Component->Offset;
			const GLsizei                         Stride    = (GLsizei)Component->Stride;

			switch(Component->Type)
			{
			case VertexComponent_Position:
				OpenGL->glVertexPointer(3, GL_FLOAT, Stride, Offset);
				ClientState[OpenGLClientState_VertexArray] = true;
				break;
			case VertexComponent_Normal:
				OpenGL->glNormalPointer(3, GL_FLOAT, Stride, Offset);
				ClientState[OpenGLClientState_NormalArray] = true;
				break;
			case VertexComponent_Color:
				UseVertexColor = OpenGL->CurrentMaterial.ColorSource == MaterialColorSource_Vertex;

				if(UseVertexColor)
				{
					OpenGL->glColorPointer(4, GL_UNSIGNED_BYTE, Stride, Offset);
					ClientState[OpenGLClientState_ColorArray] = true;
				}

				break;
			case VertexComponent_TexCoord2D:
				UseTexture = OpenGL->CurrentMaterial.ColorSource == MaterialColorSource_Texture && OpenGL->CurrentTexture != GL_NONE;

				if(UseTexture)
				{
					OpenGL->glTexCoordPointer(2, GL_FLOAT, Stride, Offset);
					ClientState[OpenGLClientState_TexCoordArray] = true;
					OpenGL->glColor4ub(255, 255, 255, 255);
				}

				break;
			case VertexComponent_TexCoord3D:
				UseTexture = OpenGL->CurrentMaterial.ColorSource == MaterialColorSource_Texture && OpenGL->CurrentTexture != GL_NONE;

				if(UseTexture)
				{
					OpenGL->glTexCoordPointer(3, GL_FLOAT, Stride, Offset);
					ClientState[OpenGLClientState_TexCoordArray] = true;
					OpenGL->glColor4ub(255, 255, 255, 255);
				}

				break;
			default:
				ASSERT(!"Invalid vertex component");
				break;
			}
		}
	}

	const b8 UseAlphaBlending = OpenGL->CurrentMaterial.Blending == MaterialBlending_AlphaBlend;

	State[OpenGLState_Texture2D] = UseTexture;
	State[OpenGLState_Blend]     = UseAlphaBlending;

	if(!UseTexture && !UseVertexColor)
	{
		const struct rgba_color Color = OpenGL->CurrentMaterial.Color;
		OpenGL->glColor4ub(Color.R, Color.G, Color.B, Color.A);
	}
	else if(UseTexture)
	{
		OpenGL->glBindTexture(GL_TEXTURE_2D, OpenGL->CurrentTexture);
	}

	for(u32 i = 0; i < OpenGLState_MAX; ++i)
	{
		if(OpenGL->State[i] != State[i])
		{
			const GLenum GLState = OpenGLState((enum_opengl_state)i);
			OpenGL->State[i] = State[i];

			if(State[i])
				OpenGL->glEnable(GLState);
			else
				OpenGL->glDisable(GLState);
		}
	}

	for(u32 i = 0; i < OpenGLClientState_MAX; ++i)
	{
		if(OpenGL->ClientState[i] != ClientState[i])
		{
			const GLenum GLState = OpenGLClientState((enum_opengl_client_state)i);
			OpenGL->ClientState[i] = ClientState[i];

			if(ClientState[i])
				OpenGL->glEnableClientState(GLState);
			else
				OpenGL->glDisableClientState(GLState);
		}
	}

	if(UseAlphaBlending)
		OpenGL->glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
}

static GLenum OpenGLPrimitive(enum_render_primitive Primitive)
{
	switch(Primitive)
	{
	case RenderPrimitive_Points:
		return GL_POINTS;
		break;
	case RenderPrimitive_Lines:
		return GL_LINES;
		break;
	case RenderPrimitive_LineStrip:
		return GL_LINE_STRIP;
		break;
	case RenderPrimitive_Triangles:
		return GL_TRIANGLES;
		break;
	case RenderPrimitive_TriangleStrip:
		return GL_TRIANGLE_STRIP;
		break;
	default:
		ASSERT(!"Invalid render primitive");
		return GL_NONE;
	}
}

static RENDERER_DRAW(OpenGLDraw)
{
	struct opengl_renderer* OpenGL = Renderer->Data;
	OpenGLCommitRenderState(OpenGL);
	OpenGL->glDrawArrays(OpenGLPrimitive(Primitive), (GLint)FirstVertex, (GLint)VertexCount);
}

static RENDERER_DRAW_INDEXED(OpenGLDrawIndexed)
{
	struct opengl_renderer* OpenGL = Renderer->Data;
	OpenGLCommitRenderState(OpenGL);
	ASSERT(OpenGL->CurrentIndexBuffer != GL_NONE);
	OpenGL->glDrawElements(
		OpenGLPrimitive(Primitive),
		(GLsizei)IndexCount,
		OpenGL->CurrentIndexBufferType == IndexBuffer_U16 ? GL_UNSIGNED_SHORT : GL_UNSIGNED_INT,
		(void*)(uptr)FirstIndex);
}

static RENDERER_QUERY_INTERFACE(OpenGLQueryInterface)
{
	UNUSED(Renderer);
	UNUSED(Id);
	return NULL;
}

EXPORT INITIALIZE_RENDER_INTERFACE(InitializeRenderInterface)
{
	INITIALIZE_RENDER_INTERFACE_FUNCTIONS(OpenGL, "OpenGL 1.5");
}


#ifndef STATIC_BUILD
#include "lel/memory.c"
#endif
