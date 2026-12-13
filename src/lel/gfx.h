#ifndef LEL_GFX_H
#define LEL_GFX_H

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
 * Gfx resources
 */

ENUM(GfxStorageHint, u32){
	GfxStorage_Static,
	GfxStorage_Dynamic
};

typedef u32 GfxResId; /* Must be unique across all resource types */

/*
 * Gfx interface
 */

typedef struct OsInterface OsInterface;
typedef struct GfxInterface GfxInterface;

#define GFX_INIT(name) b32 CALL name(GfxInterface* gfx, void* osWindow, void* memory, usize memorySize, OsInterface* os, Str* error)
typedef GFX_INIT(GfxInit);

#define GFX_SHUTDOWN(name) void CALL name(GfxInterface* gfx)
typedef GFX_SHUTDOWN(GfxShutdown);

#define GFX_BEGIN_FRAME(name) b32 CALL name(GfxInterface* gfx, u32 width, u32 height, f32 scaleFactor)
typedef GFX_BEGIN_FRAME(GfxBeginFrame);

#define GFX_END_FRAME(name) void CALL name(GfxInterface* gfx)
typedef GFX_END_FRAME(GfxEndFrame);

#define GFX_PRESENT(name) void CALL name(GfxInterface* gfx)
typedef GFX_PRESENT(GfxPresent);

#define GFX_CLEAR(name) void CALL name(GfxInterface* gfx, b32 clearColor, RgbaColor color, b32 clearDepth, f32 depth, b32 clearStencil, u8 stencil)
typedef GFX_CLEAR(GfxClear);

ENUM(GfxVtxCompType, u32){
	GfxVtxComp_Position,   /* vec3 */
	GfxVtxComp_Normal,     /* vec3 */
	GfxVtxComp_Color,      /* RgbaColor */
	GfxVtxComp_TexCoord2D, /* vec2 */
	GfxVtxComp_TexCoord3D, /* vec3 */
	GfxVtxComp_MAX
};

#define GFX_MAX_VTX_BUFS 8

typedef struct GfxVtxComp{
	GfxVtxCompType type;
	u32            offset;
	u32            stride;
	u32            bufferIndex;
} GfxVtxComp;

typedef struct GfxVtxBufDesc{
	u32        componentCount;
	GfxVtxComp components[GfxVtxComp_MAX];
} GfxVtxBufDesc;

#define GFX_VTX_FMT_DEFINE(name) void CALL name(GfxInterface* gfx, GfxResId id, GfxVtxBufDesc* desc)
typedef GFX_VTX_FMT_DEFINE(GfxVtxFmtDefine);

#define GFX_SET_VTX_FMT(name) void CALL name(GfxInterface* gfx, GfxResId id)
typedef GFX_SET_VTX_FMT(GfxSetVtxFmt);

#define GFX_VTX_BUF_DATA(name) void CALL name(GfxInterface* gfx, GfxResId id, const void* data, usize size, GfxStorageHint storage)
typedef GFX_VTX_BUF_DATA(GfxVtxBufData);

#define GFX_SET_VTX_BUFS(name) void CALL name(GfxInterface* gfx, const GfxResId* ids, u32 count)
typedef GFX_SET_VTX_BUFS(GfxSetVtxBufs);

ENUM(GfxIdxType, u32){
	GfxIdx_U16,
	GfxIdx_U32
};

#define GFX_IDX_BUF_DATA(name) void CALL name(GfxInterface* gfx, GfxResId id, const void* data, usize size, GfxStorageHint storage)
typedef GFX_IDX_BUF_DATA(GfxIdxBufData);

#define GFX_SET_IDX_BUF(name) void CALL name(GfxInterface* gfx, GfxResId id, GfxIdxType type)
typedef GFX_SET_IDX_BUF(GfxSetIdxBuf);

/* NOTE: Keep in sync with BitmapFormat in bitmap.h */
ENUM(GfxTexFmt, u32){
	GfxTexFmt_L8,
	GfxTexFmt_RGB5,
	GfxTexFmt_RGB8,
	GfxTexFmt_RGBA8
};

#define GFX_TEX_DATA(name) void CALL name(GfxInterface* gfx, GfxResId id, u32 width, u32 height, GfxTexFmt format, const void* data)
typedef GFX_TEX_DATA(GfxTexData);

#define GFX_RES_FREE(name) void CALL name(GfxInterface* gfx, GfxResId id)
typedef GFX_RES_FREE(GfxResFree);

#define GFX_SET_TRANSFORM(name) void CALL name(GfxInterface* gfx, const f32* matrix)
typedef GFX_SET_TRANSFORM(GfxSetTransform);

ENUM(GfxMaterialColorSrc, u32){
	GfxMaterialColorSrc_Vertex,
	GfxMaterialColorSrc_Material,
	GfxMaterialColorSrc_Texture
};

ENUM(GfxMaterialBlending, u32){
	GfxMaterialBlending_Overwrite,
	GfxMaterialBlending_AlphaBlend
};

typedef struct GfxMaterial{
	GfxMaterialColorSrc colorSource;
	RgbaColor           color;
	GfxResId            texture;
	GfxMaterialBlending blending;
} GfxMaterial;

#define GFX_SET_MATERIAL(name) void CALL name(GfxInterface* gfx, const GfxMaterial* material)
typedef GFX_SET_MATERIAL(GfxSetMaterial);

ENUM(GfxPrim, u32){
	GfxPrim_Points,
	GfxPrim_Lines,
	GfxPrim_LineStrip,
	GfxPrim_Triangles,
	GfxPrim_TriangleStrip
};

#define GFX_DRAW(name) void CALL name(GfxInterface* gfx, GfxPrim primitive, u32 firstVertex, u32 vertexCount)
typedef GFX_DRAW(GfxDraw);

#define GFX_DRAW_INDEXED(name) void CALL name(GfxInterface* gfx, GfxPrim primitive, u32 firstIndex, u32 indexCount)
typedef GFX_DRAW_INDEXED(GfxDrawIndexed);

#define GFX_QUERY_INTERFACE(name) void* CALL name(GfxInterface* gfx, u64 id)
typedef GFX_QUERY_INTERFACE(GfxQueryInterface);

/* Function that is exported from a dll and initializes all fields of a GfxInterface struct */

#define GFX_INTERFACE_INIT(name) void CDECL name(GfxInterface* gfx)
typedef GFX_INTERFACE_INIT(GfxInterfaceInit);

typedef struct GfxInterface{
	void*              data;
	b32                wasReloaded; /* Set by the os layer when the module was reloaded */
	Str                name;
	GfxInit*           init; /* Called by os layer */
	GfxShutdown*       shutdown; /* Called by os layer */
	GfxBeginFrame*     beginFrame; /* Called by the os layer */
	GfxEndFrame*       endFrame; /* Called by the os layer only if beginFrame returned true */
	GfxPresent*        present;
	GfxClear*          clear;
	GfxVtxFmtDefine*   vtxFmtDefine;
	GfxSetVtxFmt*      setVtxFmt;
	GfxVtxBufData*     vtxBufData;
	GfxSetVtxBufs*     setVtxBufs;
	GfxIdxBufData*     idxBufData;
	GfxSetIdxBuf*      setIdxBuf;
	GfxTexData*        texData;
	GfxResFree*        resFree;
	GfxSetTransform*   setTransform;
	GfxSetMaterial*    setMaterial;
	GfxDraw*           draw;
	GfxDrawIndexed*    drawIndexed;
	GfxQueryInterface* queryInterface;
} GfxInterface;

/*
 * Convenience macros for calling interface functions
 */
#define gfx_init(gfx, osWindow, memory, memorySize, os, error) \
	((gfx)->init((gfx), (osWindow), (memory), (memorySize), (os), (error)))
#define gfx_shutdown(gfx) \
	((gfx)->shutdown((gfx)))
#define gfx_begin_frame(gfx, width, height, scaleFactor) \
	((gfx)->beginFrame((gfx), (width), (height), (scaleFactor)))
#define gfx_end_frame(gfx) \
	((gfx)->endFrame((gfx)))
#define gfx_present(gfx) \
	((gfx)->present((gfx)))
#define gfx_clear(gfx, clearColor, color, clearDepth, depth, clearStencil, stencil) \
	((gfx)->clear((gfx), (clearColor), (color), (clearDepth), (depth), (clearStencil), (stencil)))
#define gfx_vtx_fmt_define(gfx, id, desc) \
	((gfx)->vtxFmtDefine((gfx), (id), (desc)))
#define gfx_set_vtx_fmt(gfx, id) \
	((gfx)->setVtxFmt((gfx), (id)))
#define gfx_vtx_buf_data(gfx, id, data, size, storage) \
	((gfx)->vtxBufData((gfx), (id), (data), (size), (storage)))
#define gfx_set_vtx_bufs(gfx, ids, count) \
	((gfx)->setVtxBufs((gfx), (ids), (count)))
#define gfx_idx_buf_data(gfx, id, data, size, storage) \
	((gfx)->idxBufData((gfx), (id), (data), (size), (storage)))
#define gfx_set_idx_buf(gfx, id, type) \
	((gfx)->setIdxBuf((gfx), (id), (type)))
#define gfx_tex_data(gfx, id, width, height, format, data) \
	((gfx)->texData((gfx), (id), (width), (height), (format), (data)))
#define gfx_res_free(gfx, id) \
	((gfx)->resFree((gfx), (id)))
#define gfx_set_transform(gfx, matrix) \
	((gfx)->setTransform((gfx), (matrix)))
#define gfx_set_material(gfx, material) \
	((gfx)->setMaterial((gfx), (material)))
#define gfx_draw(gfx, primitive, firstVertex, vertexCount) \
	((gfx)->draw((gfx), (primitive), (firstVertex), (vertexCount)))
#define gfx_draw_indexed(gfx, primitive, firstIndex, indexCount) \
	((gfx)->drawIndexed((gfx), (primitive), (firstIndex), (indexCount)))
#define gfx_query_interface(gfx, id) \
	((gfx)->queryInterface((gfx), (id)))

#define GFX_INTERFACE_INIT_FUNCTIONS(prefix, displayName) \
	gfx->name           = STR(displayName); \
	gfx->init           = prefix ## _init; \
	gfx->shutdown       = prefix ## _shutdown; \
	gfx->beginFrame     = prefix ## _begin_frame; \
	gfx->endFrame       = prefix ## _end_frame; \
	gfx->present        = prefix ## _present; \
	gfx->clear          = prefix ## _clear; \
	gfx->vtxFmtDefine   = prefix ## _vtx_fmt_define; \
	gfx->setVtxFmt      = prefix ## _set_vtx_fmt; \
	gfx->vtxBufData     = prefix ## _vtx_buf_data; \
	gfx->setVtxBufs     = prefix ## _set_vtx_bufs; \
	gfx->idxBufData     = prefix ## _idx_buf_data; \
	gfx->setIdxBuf      = prefix ## _set_idx_buf; \
	gfx->texData        = prefix ## _tex_data; \
	gfx->setTransform   = prefix ## _set_transform; \
	gfx->resFree        = prefix ## _res_free; \
	gfx->setMaterial    = prefix ## _set_material; \
	gfx->draw           = prefix ## _draw; \
	gfx->drawIndexed    = prefix ## _draw_indexed; \
	gfx->queryInterface = prefix ## _query_interface;

END_API

#endif /* LEL_GFX_H */
