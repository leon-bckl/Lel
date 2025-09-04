#ifndef LEL_RENDER_INCLUDED
#define LEL_RENDER_INCLUDED

#include "global.h"

BEGIN_API

struct ALIGN_TYPE(4) rgba_color{
	u8 R;
	u8 G;
	u8 B;
	u8 A;
};

STATIC_ASSERT(sizeof(struct rgba_color) == sizeof(u32), RgbaColorSize);

/*
 * Render resources
 */

ENUM(render_storage_hint, u32){
	RenderStorage_Static,
	RenderStorage_Dynamic
};

typedef u32 render_resource_id; /* Must be unique across all resource types */

/*
 * Render interface
 */

struct os_interface;
struct render_interface;

#define RENDERER_INITIALIZE(name) b32 CALL name(struct render_interface* Renderer, void* OsWindow, void* Memory, usize MemorySize, struct os_interface* Os, struct string* Error)
typedef RENDERER_INITIALIZE(renderer_initialize);

#define RENDERER_SHUTDOWN(name) void CALL name(struct render_interface* Renderer)
typedef RENDERER_SHUTDOWN(renderer_shutdown);

#define RENDERER_BEGIN_FRAME(name) b32 CALL name(struct render_interface* Renderer, u32 Width, u32 Height, f32 ScaleFactor)
typedef RENDERER_BEGIN_FRAME(renderer_begin_frame);

#define RENDERER_END_FRAME(name) void CALL name(struct render_interface* Renderer)
typedef RENDERER_END_FRAME(renderer_end_frame);

#define RENDERER_PRESENT(name) void CALL name(struct render_interface* Renderer)
typedef RENDERER_PRESENT(renderer_present);

#define RENDERER_CLEAR(name) void CALL name(struct render_interface* Renderer, b32 ClearColor, struct rgba_color Color, b32 ClearDepth, f32 Depth, b32 ClearStencil, u8 Stencil)
typedef RENDERER_CLEAR(renderer_clear);

ENUM(vertex_component_type, u32){
	VertexComponent_Position,   /* vec3 */
	VertexComponent_Normal,     /* vec3 */
	VertexComponent_Color,      /* rgba_color */
	VertexComponent_TexCoord2D, /* vec2 */
	VertexComponent_TexCoord3D, /* vec3 */
	VertexComponent_MAX
};

#define MAX_VERTEX_BUFFERS 8

struct vertex_component{
	enum_vertex_component_type Type;
	u32                        Offset;
	u32                        Stride;
	u32                        BufferIndex;
};

struct vertex_buffer_desc{
	u32                     ComponentCount;
	struct vertex_component Components[VertexComponent_MAX];
};

#define RENDERER_DEFINE_VERTEX_FORMAT(name) void CALL name(struct render_interface* Renderer, render_resource_id Id, struct vertex_buffer_desc* Desc)
typedef RENDERER_DEFINE_VERTEX_FORMAT(renderer_define_vertex_format);

#define RENDERER_SET_VERTEX_FORMAT(name) void CALL name(struct render_interface* Renderer, render_resource_id Id)
typedef RENDERER_SET_VERTEX_FORMAT(renderer_set_vertex_format);

#define RENDERER_VERTEX_BUFFER_DATA(name) void CALL name(struct render_interface* Renderer, render_resource_id Id, const void* Data, usize Size, enum_render_storage_hint Storage)
typedef RENDERER_VERTEX_BUFFER_DATA(renderer_vertex_buffer_data);

#define RENDERER_SET_VERTEX_BUFFERS(name) void CALL name(struct render_interface* Renderer, const render_resource_id* Ids, u32 Count)
typedef RENDERER_SET_VERTEX_BUFFERS(renderer_set_vertex_buffers);

ENUM(render_index_buffer_type, u32){
	IndexBuffer_U16,
	IndexBuffer_U32
};

#define RENDERER_INDEX_BUFFER_DATA(name) void CALL name(struct render_interface* Renderer, render_resource_id Id, const void* Data, usize Size, enum_render_storage_hint Storage)
typedef RENDERER_INDEX_BUFFER_DATA(renderer_index_buffer_data);

#define RENDERER_SET_INDEX_BUFFER(name) void CALL name(struct render_interface* Renderer, render_resource_id Id, enum_render_index_buffer_type Type)
typedef RENDERER_SET_INDEX_BUFFER(renderer_set_index_buffer);

/* NOTE: Keep in sync with bitmap_format in bitmap.h */
ENUM(render_texture_format, u32){
	TextureFormat_L8,
	TextureFormat_RGB5,
	TextureFormat_RGB8,
	TextureFormat_RGBA8
};

#define RENDERER_TEXTURE_DATA(name) void CALL name(struct render_interface* Renderer, render_resource_id Id, u32 Width, u32 Height, enum_render_texture_format Format, const void* Data)
typedef RENDERER_TEXTURE_DATA(renderer_texture_data);

#define RENDERER_FREE_RESOURCE(name) void CALL name(struct render_interface* Renderer, render_resource_id Id)
typedef RENDERER_FREE_RESOURCE(renderer_free_resource);

#define RENDERER_SET_TRANSFORM(name) void CALL name(struct render_interface* Renderer, const f32* Matrix)
typedef RENDERER_SET_TRANSFORM(renderer_set_transform);

ENUM(render_material_color_source, u32){
	MaterialColorSource_Vertex,
	MaterialColorSource_Material,
	MaterialColorSource_Texture
};

ENUM(render_material_blending, u32){
	MaterialBlending_Overwrite,
	MaterialBlending_AlphaBlend
};

struct render_material{
	enum_render_material_color_source ColorSource;
	struct rgba_color                 Color;
	render_resource_id                Texture;
	enum_render_material_blending     Blending;
};

#define RENDERER_SET_MATERIAL(name) void CALL name(struct render_interface* Renderer, const struct render_material* Material)
typedef RENDERER_SET_MATERIAL(renderer_set_material);

ENUM(render_primitive, u32){
	RenderPrimitive_Points,
	RenderPrimitive_Lines,
	RenderPrimitive_LineStrip,
	RenderPrimitive_Triangles,
	RenderPrimitive_TriangleStrip
};

#define RENDERER_DRAW(name) void CALL name(struct render_interface* Renderer, enum_render_primitive Primitive, u32 FirstVertex, u32 VertexCount)
typedef RENDERER_DRAW(renderer_draw);

#define RENDERER_DRAW_INDEXED(name) void CALL name(struct render_interface* Renderer, enum_render_primitive Primitive, u32 FirstIndex, u32 IndexCount)
typedef RENDERER_DRAW_INDEXED(renderer_draw_indexed);

#define RENDERER_QUERY_INTERFACE(name) void* CALL name(struct render_interface* Renderer, u64 Id)
typedef RENDERER_QUERY_INTERFACE(renderer_query_interface);

/* Function that is exported from a dll and initializes all fields of a render_interface struct */

#define INITIALIZE_RENDER_INTERFACE(name) void CDECL name(struct render_interface* Renderer)
typedef INITIALIZE_RENDER_INTERFACE(initialize_render_interface);

struct render_interface{
	void*                          Data;
	b32                            WasReloaded; /* Set by the os layer when the module was reloaded */
	struct string                  RendererName;
	renderer_initialize*           Initialize; /* Called by os layer */
	renderer_shutdown*             Shutdown; /* Called by os layer */
	renderer_begin_frame*          BeginFrame; /* Called by the os layer */
	renderer_end_frame*            EndFrame; /* Called by the os layer only if BeginFrame returned true */
	renderer_present*              Present;
	renderer_clear*                Clear;
	renderer_define_vertex_format* DefineVertexFormat;
	renderer_set_vertex_format*    SetVertexFormat;
	renderer_vertex_buffer_data*   VertexBufferData;
	renderer_set_vertex_buffers*   SetVertexBuffers;
	renderer_index_buffer_data*    IndexBufferData;
	renderer_set_index_buffer*     SetIndexBuffer;
	renderer_texture_data*         TextureData;
	renderer_free_resource*        FreeResource;
	renderer_set_transform*        SetTransform;
	renderer_set_material*         SetMaterial;
	renderer_draw*                 Draw;
	renderer_draw_indexed*         DrawIndexed;
	renderer_query_interface*      QueryInterface;
};

#define RendererPresent(renderer) \
	((renderer)->Present((renderer)))
#define RendererClear(renderer, clearColor, color, clearDepth, depth, clearStencil, stencil) \
	((renderer)->Clear((renderer), (clearColor), (color), (clearDepth), (depth), (clearStencil), (stencil)))
#define RendererDefineVertexFormat(renderer, id, desc) \
	((renderer)->DefineVertexFormat((renderer), (id), (desc)))
#define RendererSetVertexFormat(renderer, id) \
	((renderer)->SetVertexFormat((renderer), (id)))
#define RendererVertexBufferData(renderer, id, data, size, storage) \
	((renderer)->VertexBufferData((renderer), (id), (data), (size), (storage)))
#define RendererSetVertexBuffers(renderer, ids, count) \
	((renderer)->SetVertexBuffers((renderer), (ids), (count)))
#define RendererIndexBufferData(renderer, id, data, size, storage) \
	((renderer)->IndexBufferData((renderer), (id), (data), (size), (storage)))
#define RendererSetIndexBuffer(renderer, id, type) \
	((renderer)->SetIndexBuffer((renderer), (id), (type)))
#define RendererTextureData(renderer, id, width, height, format, data) \
	((renderer)->TextureData((renderer), (id), (width), (height), (format), (data)))
#define RendererFreeResource(renderer, id) \
	((renderer)->FreeResource((renderer), (id)))
#define RendererSetTransform(renderer, matrix) \
	((renderer)->SetTransform((renderer), (matrix)))
#define RendererSetMaterial(renderer, material) \
	((renderer)->SetMaterial((renderer), (material)))
#define RendererDraw(renderer, primitive, firstVertex, vertexCount) \
	((renderer)->Draw((renderer), (primitive), (firstVertex), (vertexCount)))
#define RendererDrawIndexed(renderer, primitive, firstIndex, indexCount) \
	((renderer)->DrawIndexed((renderer), (primitive), (firstIndex), (indexCount)))
#define RendererQueryInterface(renderer, id) \
	((renderer)->QueryInterface((renderer), (id)))

#define INITIALIZE_RENDER_INTERFACE_FUNCTIONS(prefix, name) \
	Renderer->RendererName       = STR(name); \
	Renderer->Initialize         = prefix ## Initialize; \
	Renderer->Shutdown           = prefix ## Shutdown; \
	Renderer->BeginFrame         = prefix ## BeginFrame; \
	Renderer->EndFrame           = prefix ## EndFrame; \
	Renderer->Present            = prefix ## Present; \
	Renderer->Clear              = prefix ## Clear; \
	Renderer->DefineVertexFormat = prefix ## DefineVertexFormat; \
	Renderer->SetVertexFormat    = prefix ## SetVertexFormat; \
	Renderer->VertexBufferData   = prefix ## VertexBufferData; \
	Renderer->SetVertexBuffers   = prefix ## SetVertexBuffers; \
	Renderer->IndexBufferData    = prefix ## IndexBufferData; \
	Renderer->SetIndexBuffer     = prefix ## SetIndexBuffer; \
	Renderer->TextureData        = prefix ## TextureData; \
	Renderer->SetTransform       = prefix ## SetTransform; \
	Renderer->FreeResource       = prefix ## FreeResource; \
	Renderer->SetMaterial        = prefix ## SetMaterial; \
	Renderer->Draw               = prefix ## Draw; \
	Renderer->DrawIndexed        = prefix ## DrawIndexed; \
	Renderer->QueryInterface     = prefix ## QueryInterface;

END_API

#endif /* LEL_RENDER_INCLUDED */
