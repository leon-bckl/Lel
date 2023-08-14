#ifndef LEL_RENDER_INCLUDED
#define LEL_RENDER_INCLUDED

#include "global.h"

BEGIN_API

struct renderer_descriptor{
	struct string Name;
	usize         MemoryRequirement;
};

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

#define INVALID_RENDER_HANDLE 0

ENUM(render_storage_hint, u32){
	RenderStorage_Static,
	RenderStorage_Dynamic
};

typedef u64 render_handle;

/* Index buffer */

typedef render_handle index_buffer;

ENUM(index_buffer_type, u32){
	IndexBuffer_U16,
	IndexBuffer_U32
};

struct index_buffer_desc{
	enum_index_buffer_type Type;
	usize                  Size;
};

/* Vertex buffer */

typedef render_handle vertex_format;
typedef render_handle vertex_buffer;

ENUM(vertex_component_type, u32){
	VertexComponent_Position,     /* vec3 */
	VertexComponent_Normal,       /* vec3 */
	VertexComponent_Color,        /* rgba_color */
	VertexComponent_TexCoord2D_0, /* vec2 */
	VertexComponent_TexCoord2D_1,
	VertexComponent_TexCoord2D_2,
	VertexComponent_TexCoord2D_3,
	VertexComponent_TexCoord3D_0, /* vec3 */
	VertexComponent_TexCoord3D_1,
	VertexComponent_TexCoord3D_2,
	VertexComponent_TexCoord3D_3,
	MAX_VERTEX_COMPONENTS
};

#define MAX_VERTEX_BUFFERS 8

struct vertex_component{
	enum_vertex_component_type Type;
	u32                        Offset;
	u32                        BufferIndex;
};

struct vertex_buffer_desc{
	u32                     BufferCount;
	u32                     ComponentCount;
	struct vertex_component Components[MAX_VERTEX_COMPONENTS];
};

/*
 * Render interface
 */

struct platform_interface;
struct render_interface;

#define RENDERER_INITIALIZE(name) b32 CALL name(struct render_interface* Renderer, void* PlatformWindow, void* Memory, usize MemorySize, struct string* Error)
typedef RENDERER_INITIALIZE(renderer_initialize);

#define RENDERER_SHUTDOWN(name) void CALL name(struct render_interface* Renderer)
typedef RENDERER_SHUTDOWN(renderer_shutdown);

#define RENDERER_BEGIN_FRAME(name) b32 CALL name(struct render_interface* Renderer)
typedef RENDERER_BEGIN_FRAME(renderer_begin_frame);

#define RENDERER_END_FRAME(name) void CALL name(struct render_interface* Renderer)
typedef RENDERER_END_FRAME(renderer_end_frame);

#define RENDERER_PRESENT(name) void CALL name(struct render_interface* Renderer)
typedef RENDERER_PRESENT(renderer_present);

#define RENDERER_CLEAR(name) void CALL name(struct render_interface* Renderer, b32 ClearColor, struct rgba_color Color, b32 ClearDepth, f32 Depth, b32 ClearStencil, u8 Stencil)
typedef RENDERER_CLEAR(renderer_clear);

#define RENDERER_INDEX_BUFFER_DATA(name) void CALL name(struct render_interface* Renderer, index_buffer Id, const struct index_buffer_desc* Desc, void* Data, usize Size)
typedef RENDERER_INDEX_BUFFER_DATA(renderer_index_buffer_data);

#define RENDERER_SET_INDEX_BUFFER(name) void CALL name(struct render_interface* Renderer, index_buffer Id)
typedef RENDERER_SET_INDEX_BUFFER(renderer_set_index_buffer);

#define RENDERER_DEFINE_VERTEX_FORMAT(name) void CALL name(struct render_interface* Renderer, vertex_format Id, const struct vertex_buffer_desc* Desc)
typedef RENDERER_DEFINE_VERTEX_FORMAT(renderer_define_vertex_format);

#define RENDERER_SET_VERTEX_FORMAT(name) void CALL name(struct render_interface* Renderer, vertex_format Id)
typedef RENDERER_SET_VERTEX_FORMAT(renderer_set_vertex_format);

#define RENDERER_VERTEX_BUFFER_DATA(name) void CALL name(struct render_interface* Renderer, vertex_buffer Id, u32 Stride, void* Data, usize Size)
typedef RENDERER_VERTEX_BUFFER_DATA(renderer_vertex_buffer_data);

#define RENDERER_SET_VERTEX_BUFFERS(name) void CALL name(struct render_interface* Renderer, const vertex_buffer* Ids, u32 Count)
typedef RENDERER_SET_VERTEX_BUFFERS(renderer_set_vertex_buffers);

#define RENDERER_SET_VERTEX_BUFFERS(name) void CALL name(struct render_interface* Renderer, const vertex_buffer* Ids, u32 Count)
typedef RENDERER_SET_VERTEX_BUFFERS(renderer_set_vertex_buffers);

ENUM(render_primitive, u32){
	Render_Points,
	Render_Lines,
	Render_LineStrip,
	Render_Triangles,
	Render_TriangleStrip
};

#define RENDERER_DRAW(name) void CALL name(struct render_interface* Renderer, enum_render_primitive Primitive, u32 VertexCount)
typedef RENDERER_DRAW(renderer_draw);

#define RENDERER_DRAW_INDEXED(name) void CALL name(struct render_interface* Renderer, enum_render_primitive Primitive, u32 IndexCount)
typedef RENDERER_DRAW_INDEXED(renderer_draw_indexed);

#define RENDERER_QUERY_INTERFACE(name) void* CALL name(struct render_interface* Renderer, u64 Id)
typedef RENDERER_QUERY_INTERFACE(renderer_query_interface);

/* Function that is exported from a dll and initializes all fields of a render_interface struct */

#define INITIALIZE_RENDER_INTERFACE(name) void CDECL name(struct render_interface* Renderer)
typedef INITIALIZE_RENDER_INTERFACE(initialize_render_interface);

struct render_interface{
	void*                          Data;
	struct string                  RendererName;
	renderer_initialize*           Initialize; /* Called by platform layer */
	renderer_shutdown*             Shutdown; /* Called by platform layer */
	renderer_begin_frame*          BeginFrame;
	renderer_end_frame*            EndFrame; /* Must only be called if BeginFrame returned true */
	renderer_present*              Present;
	renderer_clear*                Clear;
	renderer_index_buffer_data*    IndexBufferData;
	renderer_set_index_buffer*     SetIndexBuffer;
	renderer_define_vertex_format* DefineVertexFormat;
	renderer_set_vertex_format*    SetVertexFormat;
	renderer_vertex_buffer_data*   VertexBufferData;
	renderer_set_vertex_buffers*   SetVertexBuffers;
	renderer_draw*                 Draw;
	renderer_draw_indexed*         DrawIndexed;
	renderer_query_interface*      QueryInterface;
};

#define RendererInitialize(renderer, window, memory, memorySize, error) \
	((renderer)->Initialize((renderer), (window), (memory), (memorySize), (error)))
#define RendererShutdown(renderer) \
	((renderer)->Shutdown((renderer)))
#define RendererBeginFrame(renderer) \
	((renderer)->BeginFrame((renderer)))
#define RendererEndFrame(renderer) \
	((renderer)->EndFrame((renderer)))
#define RendererPresent(renderer) \
	((renderer)->Present((renderer)))
#define RendererClear(renderer, clearColor, color, clearDepth, depth, clearStencil, stencil) \
	((renderer)->Clear((renderer), (clearColor), (color), (clearDepth), (depth), (clearStencil), (stencil)))
#define RendererIndexBufferData(renderer, id, desc, data, size) \
	((renderer)->IndexBufferData((renderer), (id), (desc), (data), (size)))
#define RendererSetIndexBuffer(renderer, id) \
	((renderer)->SetIndexBuffer((renderer), (id)))
#define RendererDefineVertexFormat(renderer, id, desc) \
	((renderer)->DefineVertexFormat((renderer), (id), (desc)))
#define RendererSetVertexFormat(renderer, id) \
	((renderer)->SetVertexFormat((renderer), (id)))
#define RendererVertexBufferData(renderer, id, stride, data, size) \
	((renderer)->VertexBufferData((renderer), (id), (stride), (data), (size)))
#define RendererSetVertexBuffers(renderer, ids, count) \
	((renderer)->SetVertexBuffers((renderer), (ids), (count)))
#define RendererDraw(renderer, primitive, vertexCount) \
	((renderer)->Draw((renderer), (primitive), (vertexCount)))
#define RendererDrawIndexed(renderer, primitive, indexCount) \
	((renderer)->DrawIndexed((renderer), (primitive), (indexCount)))
#define RendererQueryInterface(renderer, id) \
	((renderer)->QueryInterface((renderer), (id)))

END_API

#endif /* LEL_RENDER_INCLUDED */
