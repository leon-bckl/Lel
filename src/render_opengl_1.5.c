#include "lel/render.h"
#include "lel/os.h"

#include "render_opengl_1.5.h"

static void* OpenGLPushMem(OpenGLRenderer* openGL, usize size, usize alignment)
{
	ASSERT(IS_POW2(alignment));
	void* result = ArenaPushAligned(&openGL->memory, size, alignment);

	if(!result && openGL->memory.size < openGL->maxMemory)
	{
		usize newMemorySize = ALIGN_UP(openGL->memory.size + size, openGL->os->pageSize);
		newMemorySize = MIN(newMemorySize, openGL->maxMemory);

		if(openGL->os->commitMemory((u8*)openGL->memory.memory + openGL->memory.size, newMemorySize - openGL->memory.size))
		{
			openGL->memory.size = newMemorySize;
			result = ArenaPushAligned(&openGL->memory, size, alignment);
		}
		else
		{
			openGL->os->userMessage(OsMessage_FatalError, STR("OpenGL renderer failed to commit memory"));
		}
	}

	if(!result)
		openGL->os->userMessage(OsMessage_FatalError, STR("OpenGL renderer out of memory"));

	return result;
}

#define OPENGL_PUSH_TYPE(opengl, type) \
	OpenGLPushMem(opengl, sizeof(type), ALIGNOF(type))

#define OPENGL_PUSH_ARRAY(opengl, type, size) \
	OpenGLPushMem(opengl, sizeof(type) * (size), ALIGNOF(type))

static void OpenGLInitVertexFormat(OpenGLVertexFormat* format, const VertexBufferDesc* desc)
{
	for(u32 i = 0; i < desc->componentCount; ++i)
	{
		const u32 bufferIndex    = desc->components[i].bufferIndex;
		const u32 componentIndex = format->componentsByBufferIndex[bufferIndex].componentCount++;
		format->componentsByBufferIndex[bufferIndex].components[componentIndex].offset = desc->components[i].offset;
		format->componentsByBufferIndex[bufferIndex].components[componentIndex].stride = desc->components[i].stride;
		format->componentsByBufferIndex[bufferIndex].components[componentIndex].type   = desc->components[i].type;
		format->bufferCount = MAX(format->bufferCount, bufferIndex + 1);
	}
}

static OpenGLVertexFormat* OpenGLGetVertexFormat(const OpenGLRenderer* openGL, RenderResourceId id)
{
	for(OpenGLVertexFormat* v = openGL->vertexFormatLookup[id & (VERTEX_FORMAT_LOOKUP_SIZE - 1)]; v; v = v->next)
	{
		if(v->id == id)
			return v;
	}

	return NULL;
}

#define VERTEX_FORMAT_POOL_SIZE 16

static OpenGLVertexFormat* OpenGLCreateVertexFormat(OpenGLRenderer* openGL, RenderResourceId id, const VertexBufferDesc* desc)
{
	ASSERT(!OpenGLGetVertexFormat(openGL, id));

	if(!openGL->firstFreeVertexFormat)
	{
		OpenGLVertexFormat* v = OPENGL_PUSH_ARRAY(openGL, OpenGLVertexFormat, VERTEX_FORMAT_POOL_SIZE);

		for(u32 i = 0; i < VERTEX_FORMAT_POOL_SIZE - 1; ++i)
			v[i].next = &v[i + 1];

		openGL->firstFreeVertexFormat = v;
	}

	OpenGLVertexFormat* vertexFormat  = openGL->firstFreeVertexFormat;
	openGL->firstFreeVertexFormat     = vertexFormat->next;
	vertexFormat->id                  = id;
	u32 lookupIndex                   = id & (VERTEX_FORMAT_LOOKUP_SIZE - 1);
	vertexFormat->next                = openGL->vertexFormatLookup[lookupIndex];
	openGL->vertexFormatLookup[lookupIndex] = vertexFormat;

	OpenGLInitVertexFormat(vertexFormat, desc);

	return vertexFormat;
}

static u32 ResourceLookupIndexFromId(RenderResourceId id)
{
	return id & (RESOURCE_LOOKUP_SIZE - 1);
}

static OpenGLResource* OpenGLGetResource(const OpenGLRenderer* openGL, RenderResourceId id)
{
	for(OpenGLResource* r = openGL->resourceLookup[ResourceLookupIndexFromId(id)]; r; r = r->next)
	{
		if(r->id == id)
			return r;
	}

	return NULL;
}

#define RESOURCE_POOL_SIZE 64

static OpenGLResource* OpenGLCreateResource(OpenGLRenderer* openGL, OpenGLResourceType type, RenderResourceId id)
{
	ASSERT(!OpenGLGetResource(openGL, id));

	if(!openGL->firstFreeResource)
	{
		OpenGLResource* r = OPENGL_PUSH_ARRAY(openGL, OpenGLResource, RESOURCE_POOL_SIZE);

		for(u32 i = 0; i < RESOURCE_POOL_SIZE - 1; ++i)
			r[i].next = &r[i + 1];

		openGL->firstFreeResource = r;
	}

	OpenGLResource* resource              = openGL->firstFreeResource;
	openGL->firstFreeResource             = resource->next;
	resource->type                        = type;
	resource->id                          = id;
	const u32 lookupIndex                 = id & (RESOURCE_LOOKUP_SIZE - 1);
	resource->next                        = openGL->resourceLookup[lookupIndex];
	openGL->resourceLookup[lookupIndex]   = resource;

	switch(type)
	{
	case OpenGLResource_VertexBuffer:
	case OpenGLResource_IndexBuffer:
		openGL->glGenBuffers(1, &resource->handle);
		break;
	case OpenGLResource_Texture:
		openGL->glGenTextures(1, &resource->handle);
		break;
	default:
		ASSERT(!"Invalid resource type");
	}

	return resource;
}

/*
 * Render interface
 */

static RENDERER_INITIALIZE(OpenGLInitialize)
{
	const usize initialCommit = ALIGN_UP(sizeof(OpenGLRenderer), os->pageSize);

	if(initialCommit > memorySize)
	{
		if(error)
			*error = STR("Insufficient memory for OpenGL renderer");

		return false;
	}

	if(!os->commitMemory(memory, initialCommit))
	{
		if(error)
			*error = STR("Failed to commit memory for OpenGL renderer");

		return false;
	}

	Arena initArena           = MakeArena(memory, initialCommit);
	OpenGLRenderer* openGL    = PUSH_TYPE(&initArena, OpenGLRenderer);
	ASSERT(openGL);

	openGL->os        = os;
	openGL->memory    = initArena;
	openGL->maxMemory = memorySize;
	renderer->data    = openGL;

	const b32 success = OpenGLOsInit(openGL, osWindow, error);

	if(success)
	{
		openGL->glMatrixMode(GL_TEXTURE);
		openGL->glScalef(1.0f, -1.0f, 1.0f);
	}

	return success;
}

static RENDERER_SHUTDOWN(OpenGLShutdown)
{
	OpenGLOsShutdown(renderer->data);
}

static RENDERER_BEGIN_FRAME(OpenGLBeginFrame)
{
	return OpenGLOsBeginFrame(renderer->data, width, height, scaleFactor);
}

static RENDERER_END_FRAME(OpenGLEndFrame)
{
	OpenGLOsEndFrame(renderer->data);
}

static RENDERER_PRESENT(OpenGLPresent)
{
	OpenGLOsPresent(renderer->data);
}

static RENDERER_CLEAR(OpenGLClear)
{
	const OpenGLRenderer* openGL = renderer->data;
	GLbitfield            mask   = 0;

	if(clearColor)
	{
		mask |= GL_COLOR_BUFFER_BIT;
		openGL->glClearColor((f32)color.r / 255, (f32)color.g / 255, (f32)color.b / 255, (f32)color.a / 255);
	}

	if(clearDepth)
	{
		mask |= GL_DEPTH_BUFFER_BIT;
		openGL->glClearDepth(depth);
	}

	if(clearStencil)
	{
		mask |= GL_STENCIL_BUFFER_BIT;
		openGL->glClearStencil(stencil);
	}

	openGL->glClear(mask);
}

static RENDERER_DEFINE_VERTEX_FORMAT(OpenGLDefineVertexFormat)
{
	OpenGLRenderer*     openGL       = renderer->data;
	OpenGLVertexFormat* vertexFormat = OpenGLGetVertexFormat(openGL, id);

	if(vertexFormat)
	{
		vertexFormat->bufferCount = 0;
		MemoryZero(vertexFormat->componentsByBufferIndex, sizeof(vertexFormat->componentsByBufferIndex));
		OpenGLInitVertexFormat(vertexFormat, desc);
	}
	else
	{
		vertexFormat = OpenGLCreateVertexFormat(openGL, id, desc);
	}
}

static RENDERER_SET_VERTEX_FORMAT(OpenGLSetVertexFormat)
{
	OpenGLRenderer* openGL = renderer->data;
	openGL->currentVertexFormat = OpenGLGetVertexFormat(openGL, id);

	ASSERT(openGL->currentVertexFormat);
}

static RENDERER_VERTEX_BUFFER_DATA(OpenGLVertexBufferData)
{
	OpenGLRenderer*       openGL   = renderer->data;
	const OpenGLResource* resource = OpenGLGetResource(openGL, id);

	if(!resource)
		resource = OpenGLCreateResource(openGL, OpenGLResource_VertexBuffer, id);

	ASSERT(resource->type == OpenGLResource_VertexBuffer);

	openGL->glBindBuffer(GL_ARRAY_BUFFER, resource->handle);
	openGL->glBufferData(GL_ARRAY_BUFFER, (GLsizeiptr)size, data, storage == RenderStorage_Static ? GL_STATIC_DRAW : GL_DYNAMIC_DRAW);
}

static RENDERER_SET_VERTEX_BUFFERS(OpenGLSetVertexBuffers)
{
	OpenGLRenderer* openGL = renderer->data;

	for(u32 i = 0; i < count; ++i)
	{
		OpenGLResource* resource = OpenGLGetResource(openGL, ids[i]);

		ASSERT(resource && resource->type == OpenGLResource_VertexBuffer);

		openGL->currentVertexBuffers[i] = resource->handle;
	}

	openGL->currentVertexBufferCount = count;
}

static RENDERER_INDEX_BUFFER_DATA(OpenGLIndexBufferData)
{
	OpenGLRenderer*       openGL   = renderer->data;
	const OpenGLResource* resource = OpenGLGetResource(openGL, id);

	if(!resource)
		resource = OpenGLCreateResource(openGL, OpenGLResource_VertexBuffer, id);

	ASSERT(resource->type == OpenGLResource_VertexBuffer);

	openGL->glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, resource->handle);
	openGL->glBufferData(GL_ELEMENT_ARRAY_BUFFER, (GLsizeiptr)size, data, storage == RenderStorage_Static ? GL_STATIC_DRAW : GL_DYNAMIC_DRAW);
}

static RENDERER_SET_INDEX_BUFFER(OpenGLSetIndexBuffer)
{
	OpenGLRenderer*       openGL   = renderer->data;
	const OpenGLResource* resource = OpenGLGetResource(openGL, id);

	ASSERT(resource && resource->type == OpenGLResource_VertexBuffer);

	if(openGL->currentIndexBuffer != resource->handle)
	{
		openGL->glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, resource->handle);
		openGL->currentIndexBuffer = resource->handle;
	}

	openGL->currentIndexBufferType = type;
}

static RENDERER_TEXTURE_DATA(OpenGLTextureData)
{
	OpenGLRenderer*       openGL   = renderer->data;
	const OpenGLResource* resource = OpenGLGetResource(openGL, id);

	if(!resource)
		resource = OpenGLCreateResource(openGL, OpenGLResource_Texture, id);

	ASSERT(resource->type == OpenGLResource_Texture);

	GLint  internalFormat;
	GLenum glFormat;
	GLenum glType;

	if(format == TextureFormat_L8)
	{
		internalFormat = GL_LUMINANCE8;
		glFormat       = GL_LUMINANCE;
		glType         = GL_UNSIGNED_BYTE;
	}
	else if(format == TextureFormat_RGB5)
	{
		internalFormat = GL_RGB5;
		glFormat       = GL_RGBA;
		glType         = GL_UNSIGNED_SHORT_5_5_5_1;
	}
	else if(format == TextureFormat_RGB8)
	{
		internalFormat = GL_RGB8;
		glFormat       = GL_RGB;
		glType         = GL_UNSIGNED_BYTE;
	}
	else
	{
		ASSERT(format == TextureFormat_RGBA8);
		internalFormat = GL_RGBA8;
		glFormat       = GL_RGBA;
		glType         = GL_UNSIGNED_BYTE;
	}

	openGL->glBindTexture(GL_TEXTURE_2D, resource->handle);
	openGL->glTexImage2D(GL_TEXTURE_2D, 0, internalFormat, (GLsizei)width, (GLsizei)height, 0, glFormat, glType, data);
	openGL->glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
	openGL->glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
}

static RENDERER_SET_TRANSFORM(OpenGLSetTransform)
{
	const OpenGLRenderer* openGL = renderer->data;
	openGL->glMatrixMode(GL_PROJECTION);
	openGL->glLoadMatrixf(matrix);
}

static RENDERER_FREE_RESOURCE(OpenGLFreeResource)
{
	OpenGLRenderer* openGL   = renderer->data;
	OpenGLResource* resource = OpenGLGetResource(openGL, id);

	if(!resource)
		return;

	switch(resource->type)
	{
	case OpenGLResource_VertexBuffer:
	case OpenGLResource_IndexBuffer:
		openGL->glDeleteBuffers(1, &resource->handle);

		for(u32 i = 0; i < MAX_VERTEX_BUFFERS; ++i)
		{
			if(openGL->currentVertexBuffers[i] == resource->handle)
				openGL->currentVertexBuffers[i] = GL_NONE;
		}

		if(openGL->currentIndexBuffer == resource->handle)
			openGL->currentIndexBuffer = GL_NONE;

		break;
	case OpenGLResource_Texture:
		openGL->glDeleteTextures(1, &resource->handle);
		break;
	default:
		ASSERT(!"Invalid resource type");
	}

	u32 lookupIndex = ResourceLookupIndexFromId(id);

	for(OpenGLResource** r = &openGL->resourceLookup[lookupIndex]; *r; r = &(*r)->next)
	{
		if(*r == resource)
		{
			*r = resource->next;
			resource->next = openGL->firstFreeResource;
			openGL->firstFreeResource = resource;
			break;
		}
	}
}

static RENDERER_SET_MATERIAL(OpenGLSetMaterial)
{
	OpenGLRenderer* openGL = renderer->data;
	openGL->currentMaterial = *material;

	if(material->colorSource == MaterialColorSource_Texture)
	{
		OpenGLResource* texture = OpenGLGetResource(openGL, material->texture);

		if(texture && texture->type == OpenGLResource_Texture)
			openGL->currentTexture = texture->handle;
	}
	else
	{
		openGL->currentTexture = GL_NONE;
	}
}

static void OpenGLCommitRenderState(OpenGLRenderer* openGL)
{
	ASSERT(openGL->currentVertexFormat);
	ASSERT(openGL->currentVertexFormat->bufferCount <= openGL->currentVertexBufferCount);

	b8 state[OpenGLState_MAX]             = {0};
	b8 clientState[OpenGLClientState_MAX] = {0};
	b8 useTexture      = false;
	b8 useVertexColor  = false;

	for(u32 bufferIndex = 0; bufferIndex < openGL->currentVertexFormat->bufferCount; ++bufferIndex)
	{
		openGL->glBindBuffer(GL_ARRAY_BUFFER, openGL->currentVertexBuffers[bufferIndex]);
		const OpenGLVertexFormat* v = openGL->currentVertexFormat;

		for(u32 componentIndex = 0; componentIndex < v->componentsByBufferIndex[bufferIndex].componentCount; ++componentIndex)
		{
			const OpenGLVertexComponent* component = &v->componentsByBufferIndex[bufferIndex].components[componentIndex];
			const void*                  offset    = (void*)(uptr)component->offset;
			const GLsizei                stride    = (GLsizei)component->stride;

			switch(component->type)
			{
			case VertexComponent_Position:
				openGL->glVertexPointer(3, GL_FLOAT, stride, offset);
				clientState[OpenGLClientState_VertexArray] = true;
				break;
			case VertexComponent_Normal:
				openGL->glNormalPointer(3, GL_FLOAT, stride, offset);
				clientState[OpenGLClientState_NormalArray] = true;
				break;
			case VertexComponent_Color:
				useVertexColor = openGL->currentMaterial.colorSource == MaterialColorSource_Vertex;

				if(useVertexColor)
				{
					openGL->glColorPointer(4, GL_UNSIGNED_BYTE, stride, offset);
					clientState[OpenGLClientState_ColorArray] = true;
				}

				break;
			case VertexComponent_TexCoord2D:
				useTexture = openGL->currentMaterial.colorSource == MaterialColorSource_Texture && openGL->currentTexture != GL_NONE;

				if(useTexture)
				{
					openGL->glTexCoordPointer(2, GL_FLOAT, stride, offset);
					clientState[OpenGLClientState_TexCoordArray] = true;
					openGL->glColor4ub(255, 255, 255, 255);
				}

				break;
			case VertexComponent_TexCoord3D:
				useTexture = openGL->currentMaterial.colorSource == MaterialColorSource_Texture && openGL->currentTexture != GL_NONE;

				if(useTexture)
				{
					openGL->glTexCoordPointer(3, GL_FLOAT, stride, offset);
					clientState[OpenGLClientState_TexCoordArray] = true;
					openGL->glColor4ub(255, 255, 255, 255);
				}

				break;
			default:
				ASSERT(!"Invalid vertex component");
				break;
			}
		}
	}

	const b8 useAlphaBlending = openGL->currentMaterial.blending == MaterialBlending_AlphaBlend;

	state[OpenGLState_Texture2D] = useTexture;
	state[OpenGLState_Blend]     = useAlphaBlending;

	if(!useTexture && !useVertexColor)
	{
		const RgbaColor color = openGL->currentMaterial.color;
		openGL->glColor4ub(color.r, color.g, color.b, color.a);
	}
	else if(useTexture)
	{
		openGL->glBindTexture(GL_TEXTURE_2D, openGL->currentTexture);
	}

	for(u32 i = 0; i < OpenGLState_MAX; ++i)
	{
		if(openGL->state[i] != state[i])
		{
			const GLenum glState = OpenGLStateToGL((OpenGLState)i);
			openGL->state[i] = state[i];

			if(state[i])
				openGL->glEnable(glState);
			else
				openGL->glDisable(glState);
		}
	}

	for(u32 i = 0; i < OpenGLClientState_MAX; ++i)
	{
		if(openGL->clientState[i] != clientState[i])
		{
			const GLenum glState = OpenGLClientStateToGL((OpenGLClientState)i);
			openGL->clientState[i] = clientState[i];

			if(clientState[i])
				openGL->glEnableClientState(glState);
			else
				openGL->glDisableClientState(glState);
		}
	}

	if(useAlphaBlending)
		openGL->glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
}

static GLenum OpenGLPrimitive(RenderPrimitive primitive)
{
	switch(primitive)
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
	OpenGLRenderer* openGL = renderer->data;
	OpenGLCommitRenderState(openGL);
	openGL->glDrawArrays(OpenGLPrimitive(primitive), (GLint)firstVertex, (GLint)vertexCount);
}

static RENDERER_DRAW_INDEXED(OpenGLDrawIndexed)
{
	OpenGLRenderer* openGL = renderer->data;
	OpenGLCommitRenderState(openGL);
	ASSERT(openGL->currentIndexBuffer != GL_NONE);
	openGL->glDrawElements(
		OpenGLPrimitive(primitive),
		(GLsizei)indexCount,
		openGL->currentIndexBufferType == IndexBuffer_U16 ? GL_UNSIGNED_SHORT : GL_UNSIGNED_INT,
		(void*)(uptr)firstIndex);
}

static RENDERER_QUERY_INTERFACE(OpenGLQueryInterface)
{
	UNUSED(renderer);
	UNUSED(id);
	return NULL;
}

EXPORT INITIALIZE_RENDER_INTERFACE(InitializeRenderInterface)
{
	INITIALIZE_RENDER_INTERFACE_FUNCTIONS(OpenGL, "OpenGL 1.5");
}


#ifndef STATIC_BUILD
#include "lel/memory.c"
#endif
