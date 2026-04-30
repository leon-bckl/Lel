#ifndef LEL_RENDER_H
#define LEL_RENDER_H

#include "global.h"

BEGIN_API

typedef struct ALIGN_TYPE(4) RgbaColor{
	u8 r;
	u8 g;
	u8 b;
	u8 a;
} RgbaColor;

STATIC_ASSERT(sizeof(RgbaColor) == sizeof(u32), RgbaColorSize);

/*
 * Render resources
 */

ENUM(RenderStorageHint, u32){
	RenderStorage_Static,
	RenderStorage_Dynamic
};

typedef u32 RenderResourceId; /* Must be unique across all resource types */

/*
 * Render interface
 */

typedef struct OsInterface OsInterface;
typedef struct RenderInterface RenderInterface;

#define RENDERER_INITIALIZE(name) b32 CALL name(RenderInterface* renderer, void* osWindow, void* memory, usize memorySize, OsInterface* os, String* error)
typedef RENDERER_INITIALIZE(RendererInitialize);

#define RENDERER_SHUTDOWN(name) void CALL name(RenderInterface* renderer)
typedef RENDERER_SHUTDOWN(RendererShutdown);

#define RENDERER_BEGIN_FRAME(name) b32 CALL name(RenderInterface* renderer, u32 width, u32 height, f32 scaleFactor)
typedef RENDERER_BEGIN_FRAME(RendererBeginFrame);

#define RENDERER_END_FRAME(name) void CALL name(RenderInterface* renderer)
typedef RENDERER_END_FRAME(RendererEndFrame);

#define RENDERER_PRESENT(name) void CALL name(RenderInterface* renderer)
typedef RENDERER_PRESENT(RendererPresent);

#define RENDERER_CLEAR(name) void CALL name(RenderInterface* renderer, b32 clearColor, RgbaColor color, b32 clearDepth, f32 depth, b32 clearStencil, u8 stencil)
typedef RENDERER_CLEAR(RendererClear);

ENUM(VertexComponentType, u32){
	VertexComponent_Position,   /* vec3 */
	VertexComponent_Normal,     /* vec3 */
	VertexComponent_Color,      /* RgbaColor */
	VertexComponent_TexCoord2D, /* vec2 */
	VertexComponent_TexCoord3D, /* vec3 */
	VertexComponent_MAX
};

#define MAX_VERTEX_BUFFERS 8

typedef struct VertexComponent{
	VertexComponentType type;
	u32                 offset;
	u32                 stride;
	u32                 bufferIndex;
} VertexComponent;

typedef struct VertexBufferDesc{
	u32             componentCount;
	VertexComponent components[VertexComponent_MAX];
} VertexBufferDesc;

#define RENDERER_DEFINE_VERTEX_FORMAT(name) void CALL name(RenderInterface* renderer, RenderResourceId id, VertexBufferDesc* desc)
typedef RENDERER_DEFINE_VERTEX_FORMAT(RendererDefineVertexFormat);

#define RENDERER_SET_VERTEX_FORMAT(name) void CALL name(RenderInterface* renderer, RenderResourceId id)
typedef RENDERER_SET_VERTEX_FORMAT(RendererSetVertexFormat);

#define RENDERER_VERTEX_BUFFER_DATA(name) void CALL name(RenderInterface* renderer, RenderResourceId id, const void* data, usize size, RenderStorageHint storage)
typedef RENDERER_VERTEX_BUFFER_DATA(RendererVertexBufferData);

#define RENDERER_SET_VERTEX_BUFFERS(name) void CALL name(RenderInterface* renderer, const RenderResourceId* ids, u32 count)
typedef RENDERER_SET_VERTEX_BUFFERS(RendererSetVertexBuffers);

ENUM(RenderIndexBufferType, u32){
	IndexBuffer_U16,
	IndexBuffer_U32
};

#define RENDERER_INDEX_BUFFER_DATA(name) void CALL name(RenderInterface* renderer, RenderResourceId id, const void* data, usize size, RenderStorageHint storage)
typedef RENDERER_INDEX_BUFFER_DATA(RendererIndexBufferData);

#define RENDERER_SET_INDEX_BUFFER(name) void CALL name(RenderInterface* renderer, RenderResourceId id, RenderIndexBufferType type)
typedef RENDERER_SET_INDEX_BUFFER(RendererSetIndexBuffer);

/* NOTE: Keep in sync with BitmapFormat in bitmap.h */
ENUM(RenderTextureFormat, u32){
	TextureFormat_L8,
	TextureFormat_RGB5,
	TextureFormat_RGB8,
	TextureFormat_RGBA8
};

#define RENDERER_TEXTURE_DATA(name) void CALL name(RenderInterface* renderer, RenderResourceId id, u32 width, u32 height, RenderTextureFormat format, const void* data)
typedef RENDERER_TEXTURE_DATA(RendererTextureData);

#define RENDERER_FREE_RESOURCE(name) void CALL name(RenderInterface* renderer, RenderResourceId id)
typedef RENDERER_FREE_RESOURCE(RendererFreeResource);

#define RENDERER_SET_TRANSFORM(name) void CALL name(RenderInterface* renderer, const f32* matrix)
typedef RENDERER_SET_TRANSFORM(RendererSetTransform);

ENUM(RenderMaterialColorSource, u32){
	MaterialColorSource_Vertex,
	MaterialColorSource_Material,
	MaterialColorSource_Texture
};

ENUM(RenderMaterialBlending, u32){
	MaterialBlending_Overwrite,
	MaterialBlending_AlphaBlend
};

typedef struct RenderMaterial{
	RenderMaterialColorSource colorSource;
	RgbaColor                 color;
	RenderResourceId          texture;
	RenderMaterialBlending    blending;
} RenderMaterial;

#define RENDERER_SET_MATERIAL(name) void CALL name(RenderInterface* renderer, const RenderMaterial* material)
typedef RENDERER_SET_MATERIAL(RendererSetMaterial);

ENUM(RenderPrimitive, u32){
	RenderPrimitive_Points,
	RenderPrimitive_Lines,
	RenderPrimitive_LineStrip,
	RenderPrimitive_Triangles,
	RenderPrimitive_TriangleStrip
};

#define RENDERER_DRAW(name) void CALL name(RenderInterface* renderer, RenderPrimitive primitive, u32 firstVertex, u32 vertexCount)
typedef RENDERER_DRAW(RendererDraw);

#define RENDERER_DRAW_INDEXED(name) void CALL name(RenderInterface* renderer, RenderPrimitive primitive, u32 firstIndex, u32 indexCount)
typedef RENDERER_DRAW_INDEXED(RendererDrawIndexed);

#define RENDERER_QUERY_INTERFACE(name) void* CALL name(RenderInterface* renderer, u64 id)
typedef RENDERER_QUERY_INTERFACE(RendererQueryInterface);

/* Function that is exported from a dll and initializes all fields of a RenderInterface struct */

#define INITIALIZE_RENDER_INTERFACE(name) void CDECL name(RenderInterface* renderer)
typedef INITIALIZE_RENDER_INTERFACE(InitializeRenderInterfaceFn);

typedef struct RenderInterface{
	void*                    data;
	b32                      wasReloaded; /* Set by the os layer when the module was reloaded */
	String                   rendererName;
	RendererInitialize*      initialize; /* Called by os layer */
	RendererShutdown*        shutdown; /* Called by os layer */
	RendererBeginFrame*      beginFrame; /* Called by the os layer */
	RendererEndFrame*        endFrame; /* Called by the os layer only if beginFrame returned true */
	RendererPresent*         present;
	RendererClear*           clear;
	RendererDefineVertexFormat* defineVertexFormat;
	RendererSetVertexFormat* setVertexFormat;
	RendererVertexBufferData* vertexBufferData;
	RendererSetVertexBuffers* setVertexBuffers;
	RendererIndexBufferData* indexBufferData;
	RendererSetIndexBuffer*  setIndexBuffer;
	RendererTextureData*     textureData;
	RendererFreeResource*    freeResource;
	RendererSetTransform*    setTransform;
	RendererSetMaterial*     setMaterial;
	RendererDraw*            draw;
	RendererDrawIndexed*     drawIndexed;
	RendererQueryInterface*  queryInterface;
} RenderInterface;

#define RendererPresent(renderer) \
	((renderer)->present((renderer)))
#define RendererClear(renderer, clearColor, color, clearDepth, depth, clearStencil, stencil) \
	((renderer)->clear((renderer), (clearColor), (color), (clearDepth), (depth), (clearStencil), (stencil)))
#define RendererDefineVertexFormat(renderer, id, desc) \
	((renderer)->defineVertexFormat((renderer), (id), (desc)))
#define RendererSetVertexFormat(renderer, id) \
	((renderer)->setVertexFormat((renderer), (id)))
#define RendererVertexBufferData(renderer, id, data, size, storage) \
	((renderer)->vertexBufferData((renderer), (id), (data), (size), (storage)))
#define RendererSetVertexBuffers(renderer, ids, count) \
	((renderer)->setVertexBuffers((renderer), (ids), (count)))
#define RendererIndexBufferData(renderer, id, data, size, storage) \
	((renderer)->indexBufferData((renderer), (id), (data), (size), (storage)))
#define RendererSetIndexBuffer(renderer, id, type) \
	((renderer)->setIndexBuffer((renderer), (id), (type)))
#define RendererTextureData(renderer, id, width, height, format, data) \
	((renderer)->textureData((renderer), (id), (width), (height), (format), (data)))
#define RendererFreeResource(renderer, id) \
	((renderer)->freeResource((renderer), (id)))
#define RendererSetTransform(renderer, matrix) \
	((renderer)->setTransform((renderer), (matrix)))
#define RendererSetMaterial(renderer, material) \
	((renderer)->setMaterial((renderer), (material)))
#define RendererDraw(renderer, primitive, firstVertex, vertexCount) \
	((renderer)->draw((renderer), (primitive), (firstVertex), (vertexCount)))
#define RendererDrawIndexed(renderer, primitive, firstIndex, indexCount) \
	((renderer)->drawIndexed((renderer), (primitive), (firstIndex), (indexCount)))
#define RendererQueryInterface(renderer, id) \
	((renderer)->queryInterface((renderer), (id)))

#define INITIALIZE_RENDER_INTERFACE_FUNCTIONS(prefix, name) \
	renderer->rendererName       = STR(name); \
	renderer->initialize         = prefix ## Initialize; \
	renderer->shutdown           = prefix ## Shutdown; \
	renderer->beginFrame         = prefix ## BeginFrame; \
	renderer->endFrame           = prefix ## EndFrame; \
	renderer->present            = prefix ## Present; \
	renderer->clear              = prefix ## Clear; \
	renderer->defineVertexFormat = prefix ## DefineVertexFormat; \
	renderer->setVertexFormat    = prefix ## SetVertexFormat; \
	renderer->vertexBufferData   = prefix ## VertexBufferData; \
	renderer->setVertexBuffers   = prefix ## SetVertexBuffers; \
	renderer->indexBufferData    = prefix ## IndexBufferData; \
	renderer->setIndexBuffer     = prefix ## SetIndexBuffer; \
	renderer->textureData        = prefix ## TextureData; \
	renderer->setTransform       = prefix ## SetTransform; \
	renderer->freeResource       = prefix ## FreeResource; \
	renderer->setMaterial        = prefix ## SetMaterial; \
	renderer->draw               = prefix ## Draw; \
	renderer->drawIndexed        = prefix ## DrawIndexed; \
	renderer->queryInterface     = prefix ## QueryInterface;

END_API

#endif /* LEL_RENDER_H */
