#include "render_lelgfx.h"

#define RESOURCE_MEMORY MEGABYTES(256) // TODO: Make this configurable

/*
 * Resources
 */

static void IncrementHandleRevision(struct lelgfx_handle* Handle){
	++Handle->Revision;

	if(Handle->Revision == 0) // Revision must not be zero since that is the default value for invalid handles
		++Handle->Revision;
}

// Input layout

static void FreeCachedInputLayout(struct lel_gfx* LelGfx, struct lelgfx_input_layout* InputLayout){
	ASSERT(LelGfx->FirstFreeInputLayout > 0);

	// Add id to free list
	LelGfx->FreeInputLayouts[--LelGfx->FirstFreeInputLayout] = InputLayout->Handle.Id;

	// Invalidate handle by incrementing the revision
	struct lelgfx_handle Handle = InputLayout->Handle;
	IncrementHandleRevision(&Handle);
	// Zero everything except handle
	ZeroMemory(InputLayout, sizeof(struct lelgfx_input_layout));
	InputLayout->Handle = Handle;
}

static struct lelgfx_input_layout* GetCachedInputLayout(struct lel_gfx* LelGfx, struct vertex_buffer_desc* VertexBufferDesc){
	struct lelgfx_handle* Handle = LELGFX_HANDLE(VertexBufferDesc->Handle);
	struct lelgfx_input_layout* InputLayout = &LelGfx->InputLayouts[Handle->Id];

	if(InputLayout->Handle.Revision != Handle->Revision){
		if(LelGfx->FirstFreeInputLayout == MAX_CACHED_INPUT_LAYOUTS){
			if(LelGfx->NextFreeInputLayout >= MAX_CACHED_INPUT_LAYOUTS)
				LelGfx->NextFreeInputLayout = 0;

			FreeCachedInputLayout(LelGfx, &LelGfx->InputLayouts[LelGfx->NextFreeInputLayout++]);
		}

		ASSERT(LelGfx->FirstFreeInputLayout < MAX_CACHED_INPUT_LAYOUTS);

		InputLayout = &LelGfx->InputLayouts[LelGfx->FreeInputLayouts[LelGfx->FirstFreeInputLayout++]];
		IncrementHandleRevision(&InputLayout->Handle);
		*Handle = InputLayout->Handle;

		for(u32 i = 0; i < MAX_VERTEX_COMPONENTS; ++i)
			InputLayout->ComponentBufferIndices[i] = INVALID_INDEX;

		for(u32 i = 0; i < VertexBufferDesc->ComponentCount; ++i){
			InputLayout->ComponentBufferIndices[VertexBufferDesc->Components[i].Type] = VertexBufferDesc->Components[i].BufferIndex;
			InputLayout->ComponentOffsets[i] = VertexBufferDesc->Components[i].Offset;
		}
	}

	return InputLayout;
}

// Index buffer

static void FreeCachedIndexBuffer(struct lel_gfx* LelGfx, struct lelgfx_index_buffer* IndexBuffer){
	ASSERT(LelGfx->FirstFreeIndexBuffer > 0);

	// Add id to free list
	LelGfx->FreeIndexBuffers[--LelGfx->FirstFreeIndexBuffer] = IndexBuffer->Handle.Id;

	// Free memory
	FreeHeapMemory(&LelGfx->ResourceHeap, IndexBuffer->Indices);

	// Invalidate handle by incrementing the revision
	struct lelgfx_handle Handle = IndexBuffer->Handle;
	IncrementHandleRevision(&Handle);
	// Zero everything except handle
	ZeroMemory(IndexBuffer, sizeof(struct lelgfx_index_buffer));
	IndexBuffer->Handle = Handle;
}

static struct lelgfx_index_buffer* GetCachedIndexBuffer(struct lel_gfx* LelGfx, struct index_buffer* IndexBuffer){
	struct lelgfx_handle* Handle = LELGFX_HANDLE(IndexBuffer->Handle);
	struct lelgfx_index_buffer* LelGfxBuffer = &LelGfx->IndexBuffers[Handle->Id];

	if(LelGfxBuffer->Handle.Revision != Handle->Revision){
		if(LelGfx->FirstFreeIndexBuffer == MAX_CACHED_INDEX_BUFFERS){
			if(LelGfx->NextFreeIndexBuffer >= MAX_CACHED_INDEX_BUFFERS)
				LelGfx->NextFreeIndexBuffer = 0;

			FreeCachedIndexBuffer(LelGfx, &LelGfx->IndexBuffers[LelGfx->NextFreeIndexBuffer++]);
		}

		ASSERT(LelGfx->FirstFreeInputLayout < MAX_CACHED_INPUT_LAYOUTS);

		LelGfxBuffer = &LelGfx->IndexBuffers[LelGfx->FreeIndexBuffers[LelGfx->FirstFreeIndexBuffer++]];
		IncrementHandleRevision(&LelGfxBuffer->Handle);
		*Handle = LelGfxBuffer->Handle;
		LelGfxBuffer->Revision = !IndexBuffer->Revision; // Make sure revisions are different so the buffer is updated
	}

	if(LelGfxBuffer->Revision != IndexBuffer->Revision || !LelGfxBuffer->Indices){
		u32 IndexSize = 0;

		if(IndexBuffer->Type == IndexBuffer_U16)
			IndexSize = sizeof(u16);
		else if(IndexBuffer->Type == IndexBuffer_U32)
			IndexSize = sizeof(u32);

		ASSERT(IndexSize > 0);

		LelGfxBuffer->Revision = IndexBuffer->Revision;
		LelGfxBuffer->IndexCount = (u32)(IndexBuffer->Size / IndexSize);
		LelGfxBuffer->IndexType = IndexBuffer->Type;
		LelGfxBuffer->Indices = ReallocateHeapMemory(&LelGfx->ResourceHeap, LelGfxBuffer->Indices, IndexBuffer->Size);

		if(!LelGfxBuffer->Indices) // TODO: Free old resources to make room
			LelGfx->Platform->UserMessage(PlatformUserMessage_FatalError, STR("LelGfx: Unable to allocate enough memory for index buffer"));

		IndexBuffer->GetData(IndexBuffer, LelGfxBuffer->Indices);
	}

	return LelGfxBuffer;
}

// Vertex buffer

static void FreeCachedVertexBuffer(struct lel_gfx* LelGfx, struct lelgfx_vertex_buffer* VertexBuffer){
	ASSERT(LelGfx->FirstFreeVertexBuffer > 0);

	// Add id to free list
	LelGfx->FreeVertexBuffers[--LelGfx->FirstFreeVertexBuffer] = VertexBuffer->Handle.Id;

	// Free memory
	FreeHeapMemory(&LelGfx->ResourceHeap, VertexBuffer->Data);

	// Invalidate handle by incrementing the revision
	struct lelgfx_handle Handle = VertexBuffer->Handle;
	IncrementHandleRevision(&Handle);
	// Zero everything except handle
	ZeroMemory(VertexBuffer, sizeof(struct lelgfx_index_buffer));
	VertexBuffer->Handle = Handle;
}

static struct lelgfx_vertex_buffer* GetCachedVertexBuffer(struct lel_gfx* LelGfx, struct vertex_buffer* VertexBuffer){
	struct lelgfx_handle* Handle = LELGFX_HANDLE(VertexBuffer->Handle);
	struct lelgfx_vertex_buffer* LelGfxBuffer = &LelGfx->VertexBuffers[Handle->Id];

	if(LelGfxBuffer->Handle.Revision != Handle->Revision){
		if(LelGfx->FirstFreeVertexBuffer == MAX_CACHED_VERTEX_BUFFERS){
			if(LelGfx->NextFreeVertexBuffer >= MAX_CACHED_VERTEX_BUFFERS)
				LelGfx->NextFreeVertexBuffer = 0;

			FreeCachedVertexBuffer(LelGfx, &LelGfx->VertexBuffers[LelGfx->NextFreeVertexBuffer++]);
		}

		ASSERT(LelGfx->FirstFreeInputLayout < MAX_CACHED_INPUT_LAYOUTS);

		LelGfxBuffer = &LelGfx->VertexBuffers[LelGfx->FreeVertexBuffers[LelGfx->FirstFreeVertexBuffer++]];
		IncrementHandleRevision(&LelGfxBuffer->Handle);
		*Handle = LelGfxBuffer->Handle;
		LelGfxBuffer->Revision = !VertexBuffer->Revision; // Make sure revisions are different so the buffer is updated
	}

	if(LelGfxBuffer->Revision != VertexBuffer->Revision || !LelGfxBuffer->Data){
		LelGfxBuffer->Revision = VertexBuffer->Revision;
		LelGfxBuffer->Stride = VertexBuffer->Stride;
		LelGfxBuffer->Count = (u32)(VertexBuffer->Size / VertexBuffer->Stride);
		LelGfxBuffer->Data = ReallocateHeapMemory(&LelGfx->ResourceHeap, LelGfxBuffer->Data, VertexBuffer->Size);

		if(!LelGfxBuffer->Data) // TODO: Free old resources to make room
			LelGfx->Platform->UserMessage(PlatformUserMessage_FatalError, STR("LelGfx: Unable to allocate enough memory for vertex buffer"));

		VertexBuffer->GetData(VertexBuffer, LelGfxBuffer->Data);
	}

	return LelGfxBuffer;
}

/*
 * Drawing
 */
#if 0
static void DrawLine(struct lel_gfx* LelGfx, i32 X1, i32 Y1, i32 X2, i32 Y2, struct rgba_color Color){
	i32 Dx = X2 - X1;
	i32 Dy = Y2 - Y1;
	i32 XStep = 1;
	i32 YStep = 1;
	u32 ColorU32 = ColorToU32(Color);

	if(Dx < 0){
		Dx = -Dx;
		XStep = -1;
	}

	if(Dy < 0){
		Dy = -Dy;
		YStep = -1;
	}

	Dx <<= 1;
	Dy <<= 1;

	if(Dx >= Dy){
		i32 Err = Dx >> 1;

		while(X1 != X2){
			if(X1 >= 0 && X1 < (i32)LelGfx->Width && Y1 >= 0 && Y1 < (i32)LelGfx->Height)
				LelGfx->ColorBuffer[X1 + Y1 * LelGfx->Width] = ColorU32;
			Err -= Dy;

			if(Err < 0){
				Err += Dx;
				Y1 += YStep;
			}

			X1 += XStep;
		}
	}else{
		i32 Err = Dy >> 1;

		while(Y1 != Y2){
			if(X1 >= 0 && X1 < (i32)LelGfx->Width && Y1 >= 0 && Y1 < (i32)LelGfx->Height)
				LelGfx->ColorBuffer[X1 + Y1 * LelGfx->Width] = ColorU32;
			Err -= Dx;

			if(Err < 0){
				Err += Dy;
				X1 += XStep;
			}

			Y1 += YStep;
		}
	}

	if(X2 >= 0 && X2 < (i32)LelGfx->Width && Y2 >= 0 && Y2 < (i32)LelGfx->Height)
		LelGfx->ColorBuffer[X2 + Y2 * LelGfx->Width] = ColorU32;
}

static void DrawPoint(struct lel_gfx* LelGfx, struct vec3 P){
	i32 HalfWidth = LelGfx->Width / 2;
	i32 HalfHeight = LelGfx->Height / 2;
	u32 X = (u32)(P.X * HalfWidth + HalfWidth);
	u32 Y = (u32)(P.Y * -HalfHeight + HalfHeight);

	LelGfx->ColorBuffer[X + Y * LelGfx->Width] = 0xFFFFFFFF;
}
#endif

FORCE_INLINE int EdgeFunction(int X0, int Y0, int X1, int Y1, int PX, int PY){
	int VX = X1 - X0;
	int VY = Y1 - Y0;
	int VPX = PX - X0;
	int VPY = PY - Y0;

	return VX * VPY - VY * VPX;
}

static void DrawTriangle(struct lel_gfx* LelGfx, struct vec3 P1, struct vec3 P2, struct vec3 P3){
	int HalfWidth = LelGfx->Width / 2;
	int HalfHeight = LelGfx->Height / 2;
	int X1 = (int)(P1.X * HalfWidth + HalfWidth);
	int Y1 = (int)(P1.Y * -HalfHeight + HalfHeight);
	int X2 = (int)(P2.X * HalfWidth + HalfWidth);
	int Y2 = (int)(P2.Y * -HalfHeight + HalfHeight);
	int X3 = (int)(P3.X * HalfWidth + HalfWidth);
	int Y3 = (int)(P3.Y * -HalfHeight + HalfHeight);
	int MinX = MAX(MIN(X1, MIN(X2, X3)), 0);
	int MaxX = MIN(MAX(X1, MAX(X2, X3)), LelGfx->Width);
	int MinY = MAX(MIN(Y1, MIN(Y2, Y3)), 0);
	int MaxY = MIN(MAX(Y1, MAX(Y2, Y3)), LelGfx->Height);

	for(int Y = MinY; Y < MaxY; ++Y){
		for(int X = MinX; X < MaxX; ++X){
			b32 Inside = true;

			Inside &= EdgeFunction(X1, Y1, X2, Y2, X, Y) < 0;
			Inside &= EdgeFunction(X2, Y2, X3, Y3, X, Y) < 0;
			Inside &= EdgeFunction(X3, Y3, X1, Y1, X, Y) < 0;

			if(Inside)
				LelGfx->ColorBuffer[X + Y * LelGfx->Width] = 0xFFFFFFFF;
		}
	}
}

/*
 * Render interface implementation
 */

static RENDERER_STARTUP(LelGfxStartup){
	if(!PlatformWindow)
		return false;

	struct lel_gfx* LelGfx = Platform->ReserveMemory(sizeof(struct lel_gfx));

	if(!LelGfx)
		return false;

	Platform->CommitMemory(LelGfx, sizeof(struct lel_gfx));

	LelGfx->Platform = Platform;
	InitializeDynamicCommitArena(&LelGfx->ResourceMem, RESOURCE_MEMORY, Platform);
	InitializeHeap(&LelGfx->ResourceHeap, &LelGfx->ResourceMem, RESOURCE_MEMORY, 0);

	LelGfx->InputLayouts[0].Handle.Revision = U32_MAX; // Set initial revision to U32_MAX to invalidate all zero handles

	for(u32 i = 0; i < MAX_CACHED_INPUT_LAYOUTS; ++i){
		LelGfx->InputLayouts[i].Handle.Id = i;
		LelGfx->FreeInputLayouts[i] = i;
	}

	LelGfx->IndexBuffers[0].Handle.Revision = U32_MAX; // Set initial revision to U32_MAX to invalidate all zero handles

	for(u32 i = 0; i < MAX_CACHED_INDEX_BUFFERS; ++i){
		LelGfx->IndexBuffers[i].Handle.Id = i;
		LelGfx->FreeIndexBuffers[i] = i;
	}

	LelGfx->VertexBuffers[0].Handle.Revision = U32_MAX; // Set initial revision to U32_MAX to invalidate all zero handles

	for(u32 i = 0; i < MAX_CACHED_VERTEX_BUFFERS; ++i){
		LelGfx->VertexBuffers[i].Handle.Id = i;
		LelGfx->FreeVertexBuffers[i] = i;
	}

	if(!LelGfxPlatformInitialize(LelGfx, PlatformWindow)){
		Platform->FreeMemory(LelGfx, sizeof(struct lel_gfx));

		return false;
	}

	Renderer->Data = LelGfx;

	return true;
}

static RENDERER_SHUTDOWN(LelGfxShutdown){
	struct lel_gfx* LelGfx = Renderer->Data;

	LelGfxPlatformShutdown(LelGfx);
	FreeArena(&LelGfx->ResourceMem);
	LelGfx->Platform->FreeMemory(LelGfx, sizeof(struct lel_gfx));
}

static RENDERER_BEGIN_FRAME(LelGfxBeginFrame){
	struct lel_gfx* LelGfx = Renderer->Data;
	int Width = LelGfx->Width;
	int Height = LelGfx->Height;
	b8 Render = LelGfxPlatformBeginFrame(Renderer->Data);

	if(LelGfx->ColorBuffer && (Width != LelGfx->Width || Height != LelGfx->Height)){
		LelGfx->Platform->FreeMemory(LelGfx->ColorBuffer, Width * Height * sizeof(u32));
		LelGfx->ColorBuffer = NULL;
	}

	if(Render && !LelGfx->ColorBuffer && LelGfx->Width > 0 && LelGfx->Height > 0){
		usize BufferSize = LelGfx->Width * LelGfx->Height * sizeof(u32);

		LelGfx->ColorBuffer = LelGfx->Platform->ReserveMemory(BufferSize);

		if(LelGfx->ColorBuffer)
			LelGfx->Platform->CommitMemory(LelGfx->ColorBuffer, BufferSize);
	}

	return LelGfx->ColorBuffer != NULL && LelGfx->Width > 0 && LelGfx->Height > 0;
}

static RENDERER_END_FRAME(LelGfxEndFrame){
	LelGfxPlatformEndFrame(Renderer->Data);
}

static RENDERER_PRESENT(LelGfxPresent){
	LelGfxPlatformPresent(Renderer->Data);
}

static RENDERER_GET_FULLSCREEN_MODE(LelGfxGetFullscreenMode){
	UNUSED(Renderer);
	return Fullscreen_None;
}

static RENDERER_SET_FULLSCREEN_MODE(LelGfxSetFullscreenMode){
	UNUSED(Renderer);
	UNUSED(Mode);
}

static RENDERER_RESOLUTION(LelGfxResolution){
	struct lel_gfx* LelGfx = Renderer->Data;

	*Width = LelGfx->Width;
	*Height = LelGfx->Height;
}

static RENDERER_FLUSH_RESOURCES(LelGfxFlushResources){
	UNUSED(Renderer);
}

static RENDERER_CLEAR(LelGfxClear){
	struct lel_gfx* LelGfx = Renderer->Data;

	if(ClearColor){
		u32  U32Color = ColorToU32(Color);
		u32* Dest = LelGfx->ColorBuffer;
		u32  Count = LelGfx->Width * LelGfx->Height;

		while(Count > 0){
			*Dest = U32Color;
			++Dest;
			--Count;
		}
	}

	UNUSED(ClearDepth);
	UNUSED(Depth);
	UNUSED(ClearStencil);
	UNUSED(Stencil);
}

static RENDERER_SET_INDEX_BUFFER(LelGfxSetIndexBuffer){
	struct lel_gfx* LelGfx = Renderer->Data;

	LelGfx->CurrentIndexBuffer = GetCachedIndexBuffer(LelGfx, IndexBuffer);
}

static RENDERER_SET_VERTEX_BUFFERS(LelGfxSetVertexBuffers){
	struct lel_gfx* LelGfx = Renderer->Data;
	struct lelgfx_input_layout* InputLayout = GetCachedInputLayout(LelGfx, Desc);

	LelGfx->CurrentInputLayout = InputLayout;

	for(u32 i = 0; i < Desc->BufferCount; ++i)
		LelGfx->CurrentVertexBuffers[i] = GetCachedVertexBuffer(LelGfx, VertexBuffers[i]);
}

static RENDERER_DRAW(LelGfxDraw){
	struct lel_gfx* LelGfx = Renderer->Data;
	i32 PositionBufferIndex = LelGfx->CurrentInputLayout->ComponentBufferIndices[VertexComponent_Position];

	if(PositionBufferIndex == INVALID_INDEX)
		return; // We cannot draw anything without a position input

	struct lelgfx_vertex_buffer* PosBuffer = LelGfx->CurrentVertexBuffers[PositionBufferIndex];
	u32                          PosStride = PosBuffer->Stride;
	u8*                          Pos = (u8*)PosBuffer->Data + LelGfx->CurrentInputLayout->ComponentOffsets[VertexComponent_Position];

	switch(Primitive){
	case Render_Points:
		break;
	case Render_Lines:
		break;
	case Render_LineStrip:
		break;
	case Render_Triangles:
		{
			for(u32 i = 0; i < VertexCount / 3; ++i){
				DrawTriangle(LelGfx, *(struct vec3*)Pos, *(struct vec3*)(Pos + PosStride), *(struct vec3*)(Pos + PosStride * 2));
				Pos += PosStride * 3;
			}

			break;
		}
	case Render_TriangleStrip:
		break;
	default:
		ASSERT(!"Invalid render primitive");
	}
}

static RENDERER_DRAW_INDEXED(LelGfxDrawIndexed){
	struct lel_gfx* LelGfx = Renderer->Data;

	if(LelGfx->CurrentInputLayout->ComponentBufferIndices[VertexComponent_Position] == INVALID_INDEX)
		return; // We cannot draw anything without a position input

	UNUSED(Primitive);
	UNUSED(IndexCount);
}

EXPORT INITIALIZE_RENDER_INTERFACE(InitializeRenderInterface){
	Interface->Name              = STR("LelGFX software renderer");
	Interface->Startup           = LelGfxStartup;
	Interface->Shutdown          = LelGfxShutdown;
	Interface->BeginFrame        = LelGfxBeginFrame;
	Interface->EndFrame          = LelGfxEndFrame;
	Interface->Present           = LelGfxPresent;
	Interface->FullscreenMode    = LelGfxGetFullscreenMode;
	Interface->SetFullscreenMode = LelGfxSetFullscreenMode;
	Interface->Resolution        = LelGfxResolution;
	Interface->FlushResources    = LelGfxFlushResources;
	Interface->Clear             = LelGfxClear;
	Interface->SetIndexBuffer    = LelGfxSetIndexBuffer;
	Interface->SetVertexBuffers  = LelGfxSetVertexBuffers;
	Interface->Draw              = LelGfxDraw;
	Interface->DrawIndexed       = LelGfxDrawIndexed;
}

#ifndef STATIC_BUILD
#include "lel/memory.c"
#ifdef NO_CRT
#include "lel/crt.c"
#endif
#endif
