#include "lel/gfx.h"
#include "lel/os.h"

#include "render_opengl_1.5.h"

static void* opengl_mem_push(OpenGLRenderer* openGL, usize size, usize alignment)
{
	ASSERT(IS_POW2(alignment));
	void* result = arena_push_aligned(&openGL->memory, size, alignment);

	if(!result && openGL->memory.size < openGL->maxMemory)
	{
		usize newMemorySize = ALIGN_UP(openGL->memory.size + size, openGL->os->pageSize);
		newMemorySize = MIN(newMemorySize, openGL->maxMemory);

		if(os_mem_commit(openGL->os, (u8*)openGL->memory.mem + openGL->memory.size, newMemorySize - openGL->memory.size))
		{
			openGL->memory.size = newMemorySize;
			result = arena_push_aligned(&openGL->memory, size, alignment);
		}
		else
		{
			os_msg_user(openGL->os, OsMsg_Fatal, STR("OpenGL renderer failed to commit memory"));
		}
	}

	if(!result)
		os_msg_user(openGL->os, OsMsg_Fatal, STR("OpenGL renderer out of memory"));

	return result;
}

#define OPENGL_PUSH_TYPE(opengl, type) \
	opengl_mem_push(opengl, sizeof(type), ALIGNOF(type))

#define OPENGL_PUSH_ARRAY(opengl, type, size) \
	opengl_mem_push(opengl, sizeof(type) * (size), ALIGNOF(type))

static void opengl_vtx_fmt_init(OpenGLVtxFmt* format, const GfxVtxBufDesc* desc)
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

static OpenGLVtxFmt* opengl_vtx_fmt_get(const OpenGLRenderer* openGL, GfxResId id)
{
	for(OpenGLVtxFmt* v = openGL->vertexFormatLookup[id & (VERTEX_FORMAT_LOOKUP_SIZE - 1)]; v; v = v->next)
	{
		if(v->id == id)
			return v;
	}

	return NULL;
}

#define VERTEX_FORMAT_POOL_SIZE 16

static OpenGLVtxFmt* opengl_vtx_fmt_create(OpenGLRenderer* openGL, GfxResId id, const GfxVtxBufDesc* desc)
{
	ASSERT(!opengl_vtx_fmt_get(openGL, id));

	if(!openGL->firstFreeVertexFormat)
	{
		OpenGLVtxFmt* v = OPENGL_PUSH_ARRAY(openGL, OpenGLVtxFmt, VERTEX_FORMAT_POOL_SIZE);

		for(u32 i = 0; i < VERTEX_FORMAT_POOL_SIZE - 1; ++i)
			v[i].next = &v[i + 1];

		openGL->firstFreeVertexFormat = v;
	}

	OpenGLVtxFmt* vertexFormat        = openGL->firstFreeVertexFormat;
	openGL->firstFreeVertexFormat     = vertexFormat->next;
	vertexFormat->id                  = id;
	u32 lookupIndex                   = id & (VERTEX_FORMAT_LOOKUP_SIZE - 1);
	vertexFormat->next                = openGL->vertexFormatLookup[lookupIndex];
	openGL->vertexFormatLookup[lookupIndex] = vertexFormat;

	opengl_vtx_fmt_init(vertexFormat, desc);

	return vertexFormat;
}

static u32 opengl_resource_index_from_id(GfxResId id)
{
	return id & (RESOURCE_LOOKUP_SIZE - 1);
}

static OpenGLResource* opengl_resource_get(const OpenGLRenderer* openGL, GfxResId id)
{
	for(OpenGLResource* r = openGL->resourceLookup[opengl_resource_index_from_id(id)]; r; r = r->next)
	{
		if(r->id == id)
			return r;
	}

	return NULL;
}

#define RESOURCE_POOL_SIZE 64

static OpenGLResource* opengl_resource_create(OpenGLRenderer* openGL, OpenGLResourceType type, GfxResId id)
{
	ASSERT(!opengl_resource_get(openGL, id));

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

static GFX_INIT(opengl_init)
{
	const usize initialCommit = ALIGN_UP(sizeof(OpenGLRenderer), os->pageSize);

	if(initialCommit > memorySize)
	{
		if(error)
			*error = STR("Insufficient memory for OpenGL renderer");

		return false;
	}

	if(!os_mem_commit(os, memory, initialCommit))
	{
		if(error)
			*error = STR("Failed to commit memory for OpenGL renderer");

		return false;
	}

	Arena initArena           = make_arena(memory, initialCommit);
	OpenGLRenderer* openGL    = ARENA_PUSH_TYPE(&initArena, OpenGLRenderer);
	ASSERT(openGL);

	openGL->os        = os;
	openGL->memory    = initArena;
	openGL->maxMemory = memorySize;
	gfx->data         = openGL;

	const b32 success = opengl_os_init(openGL, osWindow, error);

	if(success)
	{
		openGL->glMatrixMode(GL_TEXTURE);
		openGL->glScalef(1.0f, -1.0f, 1.0f);
	}

	return success;
}

static GFX_SHUTDOWN(opengl_shutdown)
{
	opengl_os_shutdown(gfx->data);
}

static GFX_BEGIN_FRAME(opengl_begin_frame)
{
	return opengl_os_begin_frame(gfx->data, width, height, scaleFactor);
}

static GFX_END_FRAME(opengl_end_frame)
{
	opengl_os_end_frame(gfx->data);
}

static GFX_PRESENT(opengl_present)
{
	opengl_os_present(gfx->data);
}

static GFX_CLEAR(opengl_clear)
{
	const OpenGLRenderer* openGL = gfx->data;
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

static GFX_VTX_FMT_DEFINE(opengl_vtx_fmt_define)
{
	OpenGLRenderer*     openGL       = gfx->data;
	OpenGLVtxFmt* vertexFormat = opengl_vtx_fmt_get(openGL, id);

	if(vertexFormat)
	{
		vertexFormat->bufferCount = 0;
		mem_zero(vertexFormat->componentsByBufferIndex, sizeof(vertexFormat->componentsByBufferIndex));
		opengl_vtx_fmt_init(vertexFormat, desc);
	}
	else
	{
		vertexFormat = opengl_vtx_fmt_create(openGL, id, desc);
	}
}

static GFX_SET_VTX_FMT(opengl_set_vtx_fmt)
{
	OpenGLRenderer* openGL = gfx->data;
	openGL->currentVertexFormat = opengl_vtx_fmt_get(openGL, id);

	ASSERT(openGL->currentVertexFormat);
}

static GFX_VTX_BUF_DATA(opengl_vtx_buf_data)
{
	OpenGLRenderer*       openGL   = gfx->data;
	const OpenGLResource* resource = opengl_resource_get(openGL, id);

	if(!resource)
		resource = opengl_resource_create(openGL, OpenGLResource_VertexBuffer, id);

	ASSERT(resource->type == OpenGLResource_VertexBuffer);

	openGL->glBindBuffer(GL_ARRAY_BUFFER, resource->handle);
	openGL->glBufferData(GL_ARRAY_BUFFER, (GLsizeiptr)size, data, storage == GfxStorage_Static ? GL_STATIC_DRAW : GL_DYNAMIC_DRAW);
}

static GFX_SET_VTX_BUFS(opengl_set_vtx_bufs)
{
	OpenGLRenderer* openGL = gfx->data;

	for(u32 i = 0; i < count; ++i)
	{
		OpenGLResource* resource = opengl_resource_get(openGL, ids[i]);

		ASSERT(resource && resource->type == OpenGLResource_VertexBuffer);

		openGL->currentVertexBuffers[i] = resource->handle;
	}

	openGL->currentVertexBufferCount = count;
}

static GFX_IDX_BUF_DATA(opengl_idx_buf_data)
{
	OpenGLRenderer*       openGL   = gfx->data;
	const OpenGLResource* resource = opengl_resource_get(openGL, id);

	if(!resource)
		resource = opengl_resource_create(openGL, OpenGLResource_VertexBuffer, id);

	ASSERT(resource->type == OpenGLResource_VertexBuffer);

	openGL->glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, resource->handle);
	openGL->glBufferData(GL_ELEMENT_ARRAY_BUFFER, (GLsizeiptr)size, data, storage == GfxStorage_Static ? GL_STATIC_DRAW : GL_DYNAMIC_DRAW);
}

static GFX_SET_IDX_BUF(opengl_set_idx_buf)
{
	OpenGLRenderer*       openGL   = gfx->data;
	const OpenGLResource* resource = opengl_resource_get(openGL, id);

	ASSERT(resource && resource->type == OpenGLResource_VertexBuffer);

	if(openGL->currentIndexBuffer != resource->handle)
	{
		openGL->glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, resource->handle);
		openGL->currentIndexBuffer = resource->handle;
	}

	openGL->currentIndexBufferType = type;
}

static GFX_TEX_DATA(opengl_tex_data)
{
	OpenGLRenderer*       openGL   = gfx->data;
	const OpenGLResource* resource = opengl_resource_get(openGL, id);

	if(!resource)
		resource = opengl_resource_create(openGL, OpenGLResource_Texture, id);

	ASSERT(resource->type == OpenGLResource_Texture);

	GLint  internalFormat;
	GLenum glFormat;
	GLenum glType;

	if(format == GfxTexFmt_L8)
	{
		internalFormat = GL_LUMINANCE8;
		glFormat       = GL_LUMINANCE;
		glType         = GL_UNSIGNED_BYTE;
	}
	else if(format == GfxTexFmt_RGB5)
	{
		internalFormat = GL_RGB5;
		glFormat       = GL_RGBA;
		glType         = GL_UNSIGNED_SHORT_5_5_5_1;
	}
	else if(format == GfxTexFmt_RGB8)
	{
		internalFormat = GL_RGB8;
		glFormat       = GL_RGB;
		glType         = GL_UNSIGNED_BYTE;
	}
	else
	{
		ASSERT(format == GfxTexFmt_RGBA8);
		internalFormat = GL_RGBA8;
		glFormat       = GL_RGBA;
		glType         = GL_UNSIGNED_BYTE;
	}

	openGL->glBindTexture(GL_TEXTURE_2D, resource->handle);
	openGL->glTexImage2D(GL_TEXTURE_2D, 0, internalFormat, (GLsizei)width, (GLsizei)height, 0, glFormat, glType, data);
	openGL->glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
	openGL->glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
}

static GFX_SET_TRANSFORM(opengl_set_transform)
{
	const OpenGLRenderer* openGL = gfx->data;
	openGL->glMatrixMode(GL_PROJECTION);
	openGL->glLoadMatrixf(matrix);
}

static GFX_RES_FREE(opengl_res_free)
{
	OpenGLRenderer* openGL   = gfx->data;
	OpenGLResource* resource = opengl_resource_get(openGL, id);

	if(!resource)
		return;

	switch(resource->type)
	{
	case OpenGLResource_VertexBuffer:
	case OpenGLResource_IndexBuffer:
		openGL->glDeleteBuffers(1, &resource->handle);

		for(u32 i = 0; i < GFX_MAX_VTX_BUFS; ++i)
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

	u32 lookupIndex = opengl_resource_index_from_id(id);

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

static GFX_SET_MATERIAL(opengl_set_material)
{
	OpenGLRenderer* openGL = gfx->data;
	openGL->currentMaterial = *material;

	if(material->colorSource == GfxMaterialColorSrc_Texture)
	{
		OpenGLResource* texture = opengl_resource_get(openGL, material->texture);

		if(texture && texture->type == OpenGLResource_Texture)
			openGL->currentTexture = texture->handle;
	}
	else
	{
		openGL->currentTexture = GL_NONE;
	}
}

static void opengl_commit_state(OpenGLRenderer* openGL)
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
		const OpenGLVtxFmt* v = openGL->currentVertexFormat;

		for(u32 componentIndex = 0; componentIndex < v->componentsByBufferIndex[bufferIndex].componentCount; ++componentIndex)
		{
			const OpenGLVertexComponent* component = &v->componentsByBufferIndex[bufferIndex].components[componentIndex];
			const void*                  offset    = (void*)(uptr)component->offset;
			const GLsizei                stride    = (GLsizei)component->stride;

			switch(component->type)
			{
			case GfxVtxComp_Position:
				openGL->glVertexPointer(3, GL_FLOAT, stride, offset);
				clientState[OpenGLClientState_VertexArray] = true;
				break;
			case GfxVtxComp_Normal:
				openGL->glNormalPointer(3, GL_FLOAT, stride, offset);
				clientState[OpenGLClientState_NormalArray] = true;
				break;
			case GfxVtxComp_Color:
				useVertexColor = openGL->currentMaterial.colorSource == GfxMaterialColorSrc_Vertex;

				if(useVertexColor)
				{
					openGL->glColorPointer(4, GL_UNSIGNED_BYTE, stride, offset);
					clientState[OpenGLClientState_ColorArray] = true;
				}

				break;
			case GfxVtxComp_TexCoord2D:
				useTexture = openGL->currentMaterial.colorSource == GfxMaterialColorSrc_Texture && openGL->currentTexture != GL_NONE;

				if(useTexture)
				{
					openGL->glTexCoordPointer(2, GL_FLOAT, stride, offset);
					clientState[OpenGLClientState_TexCoordArray] = true;
					openGL->glColor4ub(255, 255, 255, 255);
				}

				break;
			case GfxVtxComp_TexCoord3D:
				useTexture = openGL->currentMaterial.colorSource == GfxMaterialColorSrc_Texture && openGL->currentTexture != GL_NONE;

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

	const b8 useAlphaBlending = openGL->currentMaterial.blending == GfxMaterialBlending_AlphaBlend;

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
			const GLenum glState = opengl_state_to_gl((OpenGLState)i);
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
			const GLenum glState = opengl_client_state_to_gl((OpenGLClientState)i);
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

static GLenum opengl_primitive(GfxPrim primitive)
{
	switch(primitive)
	{
	case GfxPrim_Points:
		return GL_POINTS;
		break;
	case GfxPrim_Lines:
		return GL_LINES;
		break;
	case GfxPrim_LineStrip:
		return GL_LINE_STRIP;
		break;
	case GfxPrim_Triangles:
		return GL_TRIANGLES;
		break;
	case GfxPrim_TriangleStrip:
		return GL_TRIANGLE_STRIP;
		break;
	default:
		ASSERT(!"Invalid render primitive");
		return GL_NONE;
	}
}

static GFX_DRAW(opengl_draw)
{
	OpenGLRenderer* openGL = gfx->data;
	opengl_commit_state(openGL);
	openGL->glDrawArrays(opengl_primitive(primitive), (GLint)firstVertex, (GLint)vertexCount);
}

static GFX_DRAW_INDEXED(opengl_draw_indexed)
{
	OpenGLRenderer* openGL = gfx->data;
	opengl_commit_state(openGL);
	ASSERT(openGL->currentIndexBuffer != GL_NONE);
	openGL->glDrawElements(
		opengl_primitive(primitive),
		(GLsizei)indexCount,
		openGL->currentIndexBufferType == GfxIdx_U16 ? GL_UNSIGNED_SHORT : GL_UNSIGNED_INT,
		(void*)(uptr)firstIndex);
}

static GFX_QUERY_INTERFACE(opengl_query_interface)
{
	UNUSED(gfx);
	UNUSED(id);
	return NULL;
}

EXPORT GFX_INTERFACE_INIT(gfx_interface_init)
{
	GFX_INTERFACE_INIT_FUNCTIONS(opengl, "OpenGL 1.5");
}


#ifndef STATIC_BUILD
#include "lel/mem.c"
#endif
