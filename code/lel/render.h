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

#define INVALID_RENDER_HANDLE 0

ENUM(render_storage_hint, u32){
	RenderStorage_Static,
	RenderStorage_Dynamic
};

/* Index buffer */

ENUM(index_buffer_type, u32){
	IndexBuffer_U16,
	IndexBuffer_U32
};

struct index_buffer;

#define INDEX_BUFFER_GET_DATA(name) void CDECL name(struct index_buffer* Buffer, void* Dest)
typedef INDEX_BUFFER_GET_DATA(index_buffer_get_data);

struct index_buffer{
	render_handle            Handle;
	enum_render_storage_hint Storage;
	u32                      Revision;
	void*                    Data;
	enum_index_buffer_type   Type;
	usize                    Size;
	index_buffer_get_data*   GetData;
};

/* Vertex buffer */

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

struct vertex_buffer;

#define VERTEX_BUFFER_GET_DATA(name) void CALL name(struct vertex_buffer* Buffer, void* Dest)
typedef VERTEX_BUFFER_GET_DATA(vertex_buffer_get_data);

struct vertex_buffer{
	render_handle            Handle;
	enum_render_storage_hint Storage;
	u32                      Revision;
	u32                      Stride;
	usize                    Size;
	void*                    Data;
	vertex_buffer_get_data*  GetData;
};

struct vertex_component{
	enum_vertex_component_type Type;
	u32                        Offset;
	u32                        BufferIndex;
};

struct vertex_buffer_desc{
	render_handle           Handle;
	u32                     BufferCount;
	u32                     ComponentCount;
	struct vertex_component Components[MAX_VERTEX_COMPONENTS];
};

/*
 * Render interface
 */

struct platform_interface;
struct render_interface;

#define RENDERER_STARTUP(name) b32 CALL name(struct render_interface* Renderer, void* PlatformWindow, struct platform_interface* Platform)
typedef RENDERER_STARTUP(renderer_startup);

#define RENDERER_SHUTDOWN(name) void CALL name(struct render_interface* Renderer)
typedef RENDERER_SHUTDOWN(renderer_shutdown);

#define RENDERER_BEGIN_FRAME(name) b32 CALL name(struct render_interface* Renderer)
typedef RENDERER_BEGIN_FRAME(renderer_begin_frame);

#define RENDERER_END_FRAME(name) void CALL name(struct render_interface* Renderer)
typedef RENDERER_END_FRAME(renderer_end_frame);

#define RENDERER_PRESENT(name) void CALL name(struct render_interface* Renderer)
typedef RENDERER_PRESENT(renderer_present);

ENUM(fullscreen_mode, u32){
	Fullscreen_None,
	Fullscreen_Borderless,
	Fullscreen_Exclusive
};

#define RENDERER_GET_FULLSCREEN_MODE(name) enum_fullscreen_mode CALL name(struct render_interface* Renderer)
typedef RENDERER_GET_FULLSCREEN_MODE(renderer_get_fullscreen_mode);

#define RENDERER_SET_FULLSCREEN_MODE(name) void CALL name(struct render_interface* Renderer, enum_fullscreen_mode Mode)
typedef RENDERER_SET_FULLSCREEN_MODE(renderer_set_fullscreen_mode);

#define RENDERER_RESOLUTION(name) void CALL name(struct render_interface* Renderer, u32* Width, u32* Height)
typedef RENDERER_RESOLUTION(renderer_resolution);

#define RENDERER_FLUSH_RESOURCES(name) void CALL name(struct render_interface* Renderer)
typedef RENDERER_FLUSH_RESOURCES(renderer_flush_resources);

#define RENDERER_CLEAR(name) void CALL name(struct render_interface* Renderer, b32 ClearColor, struct rgba_color Color, b32 ClearDepth, f32 Depth, b32 ClearStencil, u8 Stencil)
typedef RENDERER_CLEAR(renderer_clear);

#define RENDERER_SET_INDEX_BUFFER(name) void CALL name(struct render_interface* Renderer, struct index_buffer* IndexBuffer)
typedef RENDERER_SET_INDEX_BUFFER(renderer_set_index_buffer);

#define RENDERER_SET_VERTEX_BUFFERS(name) void CALL name(struct render_interface* Renderer, struct vertex_buffer_desc* Desc, struct vertex_buffer** VertexBuffers)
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

#define INITIALIZE_RENDER_INTERFACE(name) void CDECL name(struct render_interface* Renderer)
typedef INITIALIZE_RENDER_INTERFACE(initialize_render_interface);

struct render_interface{
	void*                         Data;
	struct string                 RendererName;
	renderer_startup*             Startup;
	renderer_shutdown*            Shutdown;
	renderer_begin_frame*         BeginFrame;
	renderer_end_frame*           EndFrame; /* Only called if BeginFrame returns true */
	renderer_present*             Present;
	renderer_get_fullscreen_mode* FullscreenMode;
	renderer_set_fullscreen_mode* SetFullscreenMode;
	renderer_resolution*          Resolution;
	renderer_flush_resources*     FlushResources;
	renderer_clear*               Clear;
	renderer_set_index_buffer*    SetIndexBuffer;
	renderer_set_vertex_buffers*  SetVertexBuffers;
	renderer_draw*                Draw;
	renderer_draw_indexed*        DrawIndexed;
};

#define RendererPresent(renderer) \
	(renderer)->Present(renderer)
#define RendererGetFullscreenMode(renderer) \
	(renderer)->FullscreenMode(renderer)
#define RendererSetFullscreenMode(renderer, mode) \
	(renderer)->SetFullscreenMode((renderer), (mode))
#define RendererFlushResources(renderer) \
	(renderer)->FlushResources(renderer)
#define RendererClear(renderer, clearColor, color, clearDepth, depth, clearStencil, stencil) \
	(renderer)->Clear((renderer), (clearColor), (color), (clearDepth), (depth), (clearStencil), (stencil))
#define RendererSetIndexBuffer(renderer, buffer) \
	(renderer)->SetIndexBuffer((renderer), (buffer))
#define RendererSetVertexBuffers(renderer, desc, buffers) \
	(renderer)->SetVertexBuffers((renderer), (desc), (buffers))
#define RendererDraw(renderer, primitive, vertexCount) \
	(renderer)->Draw((renderer), (primitive), (vertexCount))
#define RendererDrawIndexed(renderer, primitive, indexCount) \
	(renderer)->DrawIndexed((renderer), (primitive), (indexCount))

END_API

#endif /* LEL_RENDER_INCLUDED */
