#ifndef LEL_GFX_INCLUDED
#define LEL_GFX_INCLUDED

#include "../platform.h"
#include "../memory.h"
#include "../render.h"

#if PLATFORM_MACOS
	#ifdef __OBJC__
		#import <Cocoa/Cocoa.h>
	#else
		typedef void NSWindow;
	#endif

	typedef NSWindow* lelgfx_platform_window;
#elif PLATFORM_WINDOWS
	#include "../win32.h"
	typedef HWND lelgfx_platform_window;
#else
	#error "Unsupported platform"
#endif

FORCE_INLINE u32 ColorToU32(struct rgba_color Color){
	return (u32)Color.A << 24 | (u32)Color.R << 16 | (u32)Color.G << 8 | (u32)Color.B;
}

struct ALIGN_TYPE(8) lelgfx_handle{
	u32 Id;
	u32 Revision;
};

STATIC_ASSERT(sizeof(struct lelgfx_handle) == sizeof(render_handle), LelD3D11HandleSize);

#define LELGFX_HANDLE(renderHandle) ((struct lelgfx_handle*)&(renderHandle))
#define RENDER_HANDLE(d3dHandle) (*(render_handle*)&(d3dHandle))

struct lelgfx_input_layout{
	struct lelgfx_handle Handle;
	i32                  ComponentBufferIndices[MAX_VERTEX_COMPONENTS];
	u32                  ComponentOffsets[MAX_VERTEX_COMPONENTS];
};

struct lelgfx_index_buffer{
	struct lelgfx_handle Handle;
	u32                  Revision;
	u32                  IndexCount;
	index_buffer_type    IndexType;
	void*                Indices;
};

struct lelgfx_vertex_buffer{
	struct lelgfx_handle Handle;
	u32                  Revision;
	u32                  Stride;
	u32                  Count;
	void*                Data;
};

#define MAX_CACHED_INPUT_LAYOUTS  32
#define MAX_CACHED_INDEX_BUFFERS  64
#define MAX_CACHED_VERTEX_BUFFERS 128

struct lel_gfx{
	const struct platform_interface* Platform;
	lelgfx_platform_window           PlatformWindow;
	int                              Width;
	int                              Height;
	u32*                             ColorBuffer;
	struct memory_arena              ResourceMem;
	struct memory_heap               ResourceHeap;

	struct lelgfx_input_layout*      CurrentInputLayout;
	struct lelgfx_index_buffer*      CurrentIndexBuffer;
	struct lelgfx_vertex_buffer*     CurrentVertexBuffers[MAX_VERTEX_BUFFERS];

	struct lelgfx_input_layout       InputLayouts[MAX_CACHED_INPUT_LAYOUTS];
	u32                              FreeInputLayouts[MAX_CACHED_INPUT_LAYOUTS];
	u32                              FirstFreeInputLayout;
	u32                              NextFreeInputLayout;

	struct lelgfx_index_buffer       IndexBuffers[MAX_CACHED_INDEX_BUFFERS];
	u32                              FreeIndexBuffers[MAX_CACHED_INDEX_BUFFERS];
	u32                              FirstFreeIndexBuffer;
	u32                              NextFreeIndexBuffer;

	struct lelgfx_vertex_buffer      VertexBuffers[MAX_CACHED_VERTEX_BUFFERS];
	u32                              FreeVertexBuffers[MAX_CACHED_VERTEX_BUFFERS];
	u32                              FirstFreeVertexBuffer;
	u32                              NextFreeVertexBuffer;
};

#define LELGFX_PLATFORM_INITIALIZE b8 LelGfxPlatformInitialize(struct lel_gfx* LelGfx, void* PlatformWindow)
LELGFX_PLATFORM_INITIALIZE;

#define LELGFX_PLATFORM_SHUTDOWN void LelGfxPlatformShutdown(struct lel_gfx* LelGfx)
LELGFX_PLATFORM_SHUTDOWN;

#define LELGFX_PLATFORM_BEGIN_FRAME b8 LelGfxPlatformBeginFrame(struct lel_gfx* LelGfx)
LELGFX_PLATFORM_BEGIN_FRAME;

#define LELGFX_PLATFORM_END_FRAME void LelGfxPlatformEndFrame(struct lel_gfx* LelGfx)
LELGFX_PLATFORM_END_FRAME;

#define LELGFX_PLATFORM_PRESENT void LelGfxPlatformPresent(struct lel_gfx* LelGfx)
LELGFX_PLATFORM_PRESENT;

#endif // LEL_GFX_INCLUDED
