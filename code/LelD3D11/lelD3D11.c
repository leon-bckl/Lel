#include "../lel.h"

BEGIN_IGNORE_WARNINGS
#define COBJMACROS
#include <d3d11.h>
#include <d3dcompiler.h>
END_IGNORE_WARNINGS

static HINSTANCE LelD3DInstance;

#ifndef STATIC_BUILD
int STDCALL DllMain(void* hDllHandle, DWORD dwReason, void* lpReserved){
	LelD3DInstance = hDllHandle;

	return true;
}
#endif

struct ALIGN_TYPE(8) leld3d11_handle{
	u32 Id;
	u32 Revision;
};

STATIC_ASSERT(sizeof(struct leld3d11_handle) == sizeof(render_handle), LelD3D11HandleSize);

#define LELD3D_HANDLE(renderHandle) ((struct leld3d11_handle*)&(renderHandle))
#define RENDER_HANDLE(d3dHandle) (*(render_handle*)&(d3dHandle))

static void IncrementHandleRevision(struct leld3d11_handle* Handle){
	++Handle->Revision;

	if(Handle->Revision == 0) // Revision must not be zero since that is the default value for invalid handles
		++Handle->Revision;
}

#define VERTEX_SHADER_ENTRY_POINT "vs_main"
#define PIXEL_SHADER_ENTRY_POINT "ps_main"

#define VERTEX_SHADER_VERSION "vs_5_0"
#define PIXEL_SHADER_VERSION "ps_5_0"

// Index buffer

struct leld3d11_index_buffer{
	struct leld3d11_handle Handle;
	u32                     Revision;
	ID3D11Buffer*           Buffer;
	UINT                    Size;
	index_buffer_type       Type;
};

// Vertex buffer

struct leld3d11_vertex_buffer{
	struct leld3d11_handle Handle;
	u32                     Revision;
	ID3D11Buffer*           Buffer;
	UINT                    Size;
	UINT                    Stride;
};

// Input layout

struct leld3d11_input_layout{
	struct leld3d11_handle Handle;
	ID3D11InputLayout*      Layout;
};

// LelD3D

#ifdef SetWindowLongPtrW
	#define WINDOW_LONG LONG
#else
	#define WINDOW_LONG LONG_PTR
#endif

#define USER32_FUNCS \
	WIN32_FUNC(ShowWindow, BOOL, (HWND, int)) \
	WIN32_FUNC(SetWindowPos, BOOL, (HWND, HWND, int, int, int, int, UINT)) \
	WIN32_FUNC(IsZoomed, BOOL, (HWND)) \
	WIN32_FUNC(IsIconic, BOOL, (HWND)) \
	WIN32_FUNC(GetSystemMetrics, int, (int)) \
	WIN32_FUNC(GetClientRect, BOOL, (HWND, RECT*)) \
	WIN32_FUNC(GetWindowRect, BOOL, (HWND, RECT*)) \
	WIN32_FUNC(SetWindowLongPtrW, WINDOW_LONG, (HWND, int, WINDOW_LONG dwNewLong)) \

#define MAX_CACHED_INDEX_BUFFERS 256
#define MAX_CACHED_VERTEX_BUFFERS 256
#define MAX_CACHED_INPUT_LAYOUTS 32

typedef HRESULT(WINAPI*d3d_compile)(const void*,
                                    SIZE_T,
                                    const char*,
                                    const D3D_SHADER_MACRO*,
                                    ID3DInclude*,
                                    const char*,
                                    const char*,
                                    UINT,
                                    UINT,
                                    ID3DBlob**,
                                    ID3DBlob**);
struct lel_d3d11{
	const struct platform_interface* Platform;
	HWND                             Window;
	int                              Width;
	int                              Height;
	int                              WindowXPos;
	int                              WindowYPos;
	int                              WindowWidth;
	int                              WindowHeight;
	fullscreen_mode                  FullscreenMode;
	b32                              WindowIsMaximized;
	IDXGISwapChain*                  SwapChain;
	ID3D11Device*                    Device;
	ID3D11DeviceContext*             Context;
	ID3D11RenderTargetView*          RenderTargetView;
	ID3D11DepthStencilView*          DepthStencilView;
	ID3D11VertexShader*              VShader;
	ID3D11PixelShader*               PShader;
	ID3D11BlendState*                BlendState;
	ID3D11RasterizerState*           RasterizerState;
	ID3D11DepthStencilState*         DepthStencilState;

	struct leld3d11_index_buffer     IndexBuffers[MAX_CACHED_INDEX_BUFFERS];
	u32                              FreeIndexBuffers[MAX_CACHED_INDEX_BUFFERS];
	u32                              FirstFreeIndexBuffer;
	u32                              NextFreeIndexBuffer;

	struct leld3d11_vertex_buffer    VertexBuffers[MAX_CACHED_VERTEX_BUFFERS];
	u32                              FreeVertexBuffers[MAX_CACHED_VERTEX_BUFFERS];
	u32                              FirstFreeVertexBuffer;
	u32                              NextFreeVertexBuffer;

	struct leld3d11_input_layout     InputLayouts[MAX_CACHED_INPUT_LAYOUTS];
	u32                              FreeInputLayouts[MAX_CACHED_INPUT_LAYOUTS];
	u32                              FirstFreeInputLayout;
	u32                              NextFreeInputLayout;

	HMODULE                          D3D11Dll;
	HMODULE                          D3DCompilerDll;
	d3d_compile                      D3DCompile;

#define WIN32_FUNC(name, ret, args) ret(WINAPI*name)args;
	USER32_FUNCS
#undef WIN32_FUNCS

	GUID                             IID_IDXGIFactory;
	GUID                             IID_ID3D11InfoQueue;
	GUID                             IID_ID3D11Debug;
	GUID                             IID_ID3D11Texture2D;
};

#if DEBUG
#define ASSERT_HR(hr) ASSERT(SUCCEEDED(hr))
#else
#define ASSERT_HR(hr) UNUSED(hr)
#endif

static void HandleD3D11DeviceLost(struct renderer_data* Renderer);

/*
 * Index buffer implementation
 */

static void FreeCachedIndexBuffer(struct lel_d3d11* LelD3D11, struct leld3d11_index_buffer* IndexBuffer){
	ASSERT(LelD3D11->FirstFreeIndexBuffer > 0);

	// Free D3D index buffer
	ID3D11Buffer_Release(IndexBuffer->Buffer);
	// Add id to free list
	LelD3D11->FreeIndexBuffers[--LelD3D11->FirstFreeIndexBuffer] = IndexBuffer->Handle.Id;

	struct leld3d11_handle Handle = IndexBuffer->Handle;

	// Invalidate handle by incrementing the revision
	IncrementHandleRevision(&Handle);
	// Zero everything except handle
	memset(IndexBuffer, 0, sizeof(struct leld3d11_index_buffer));
	IndexBuffer->Handle = Handle;
}

static struct leld3d11_index_buffer* GetCachedIndexBuffer(struct lel_d3d11* LelD3D11, struct index_buffer* IndexBuffer){
	struct leld3d11_handle* Handle = LELD3D_HANDLE(IndexBuffer->Handle);
	struct leld3d11_index_buffer* D3DIndexBuffer = &LelD3D11->IndexBuffers[Handle->Id];

	if(D3DIndexBuffer->Handle.Revision != Handle->Revision || D3DIndexBuffer->Revision != IndexBuffer->Revision){
		if(D3DIndexBuffer->Handle.Revision != Handle->Revision){ // The existing handle is not valid, so get a new vertex buffer
			if(LelD3D11->FirstFreeIndexBuffer == MAX_CACHED_INDEX_BUFFERS){
				if(LelD3D11->NextFreeIndexBuffer >= MAX_CACHED_INDEX_BUFFERS)
					LelD3D11->NextFreeIndexBuffer = 0;

				FreeCachedIndexBuffer(LelD3D11, &LelD3D11->IndexBuffers[LelD3D11->NextFreeIndexBuffer++]);
			}

			ASSERT(LelD3D11->FirstFreeVertexBuffer < MAX_CACHED_INDEX_BUFFERS);

			D3DIndexBuffer = &LelD3D11->IndexBuffers[LelD3D11->FreeIndexBuffers[LelD3D11->FirstFreeIndexBuffer++]];
			IncrementHandleRevision(&D3DIndexBuffer->Handle);
			*Handle = D3DIndexBuffer->Handle;
		}

		// Only free old buffer and allocate new one if the old one is not big enough
		if(!D3DIndexBuffer->Buffer || IndexBuffer->Size > D3DIndexBuffer->Size){
			if(D3DIndexBuffer->Buffer){
				ID3D11Buffer_Release(D3DIndexBuffer->Buffer);
				D3DIndexBuffer->Buffer = NULL;
			}

			D3D11_BUFFER_DESC Desc = {0};

			Desc.Usage = D3D11_USAGE_DYNAMIC;
			Desc.ByteWidth = IndexBuffer->Size;
			Desc.BindFlags = D3D11_BIND_INDEX_BUFFER;
			Desc.CPUAccessFlags = D3D11_CPU_ACCESS_WRITE;

			HRESULT Hr = ID3D11Device_CreateBuffer(LelD3D11->Device, &Desc, NULL, &D3DIndexBuffer->Buffer);
			ASSERT_HR(Hr);
		}

		// Upload vertex data

		D3D11_MAPPED_SUBRESOURCE MappedResource;

		ID3D11DeviceContext_Map(LelD3D11->Context, (ID3D11Resource*)D3DIndexBuffer->Buffer, 0, D3D11_MAP_WRITE_DISCARD, 0, &MappedResource);
		IndexBuffer->GetData(IndexBuffer, MappedResource.pData);
		ID3D11DeviceContext_Unmap(LelD3D11->Context, (ID3D11Resource*)D3DIndexBuffer->Buffer, 0);

		D3DIndexBuffer->Size = IndexBuffer->Size;
		D3DIndexBuffer->Type = IndexBuffer->Type;
		D3DIndexBuffer->Revision = IndexBuffer->Revision;
	}

	return D3DIndexBuffer;
}

/*
 * Vertex buffer implementation
 */

static void FreeCachedVertexBuffer(struct lel_d3d11* LelD3D11, struct leld3d11_vertex_buffer* VertexBuffer){
	ASSERT(LelD3D11->FirstFreeVertexBuffer > 0);

	// Free D3D vertex buffer
	ID3D11Buffer_Release(VertexBuffer->Buffer);
	// Add id to free list
	LelD3D11->FreeVertexBuffers[--LelD3D11->FirstFreeVertexBuffer] = VertexBuffer->Handle.Id;

	struct leld3d11_handle Handle = VertexBuffer->Handle;

	// Invalidate handle by incrementing the revision
	IncrementHandleRevision(&Handle);
	// Zero everything except handle
	memset(VertexBuffer, 0, sizeof(struct leld3d11_vertex_buffer));
	VertexBuffer->Handle = Handle;
}

static struct leld3d11_vertex_buffer* GetCachedVertexBuffer(struct lel_d3d11* LelD3D11, struct vertex_buffer* VertexBuffer){
	struct leld3d11_handle* Handle = LELD3D_HANDLE(VertexBuffer->Handle);
	struct leld3d11_vertex_buffer* D3DVertexBuffer = &LelD3D11->VertexBuffers[Handle->Id];

	if(D3DVertexBuffer->Handle.Revision != Handle->Revision || D3DVertexBuffer->Revision != VertexBuffer->Revision){
		if(D3DVertexBuffer->Handle.Revision != Handle->Revision){ // The existing handle is not valid, so get a new vertex buffer
			if(LelD3D11->FirstFreeVertexBuffer == MAX_CACHED_VERTEX_BUFFERS){
				if(LelD3D11->NextFreeVertexBuffer >= MAX_CACHED_VERTEX_BUFFERS)
					LelD3D11->NextFreeVertexBuffer = 0;

				FreeCachedVertexBuffer(LelD3D11, &LelD3D11->VertexBuffers[LelD3D11->NextFreeVertexBuffer++]);
			}

			ASSERT(LelD3D11->FirstFreeVertexBuffer < MAX_CACHED_VERTEX_BUFFERS);

			D3DVertexBuffer = &LelD3D11->VertexBuffers[LelD3D11->FreeVertexBuffers[LelD3D11->FirstFreeVertexBuffer++]];
			IncrementHandleRevision(&D3DVertexBuffer->Handle);
			*Handle = D3DVertexBuffer->Handle;
		}

		// Only free old buffer and allocate new one if the old one is not big enough
		if(!D3DVertexBuffer->Buffer || VertexBuffer->Size > D3DVertexBuffer->Size){
			if(D3DVertexBuffer->Buffer){
				ID3D11Buffer_Release(D3DVertexBuffer->Buffer);
				D3DVertexBuffer->Buffer = NULL;
			}

			D3D11_BUFFER_DESC Desc = {0};

			Desc.Usage = D3D11_USAGE_DYNAMIC;
			Desc.ByteWidth = VertexBuffer->Size;
			Desc.BindFlags = D3D11_BIND_VERTEX_BUFFER;
			Desc.CPUAccessFlags = D3D11_CPU_ACCESS_WRITE;

			HRESULT Hr = ID3D11Device_CreateBuffer(LelD3D11->Device, &Desc, NULL, &D3DVertexBuffer->Buffer);
			ASSERT_HR(Hr);
		}

		// Upload vertex data

		D3D11_MAPPED_SUBRESOURCE MappedResource;

		ID3D11DeviceContext_Map(LelD3D11->Context, (ID3D11Resource*)D3DVertexBuffer->Buffer, 0, D3D11_MAP_WRITE_DISCARD, 0, &MappedResource);
		VertexBuffer->GetData(VertexBuffer, MappedResource.pData);
		ID3D11DeviceContext_Unmap(LelD3D11->Context, (ID3D11Resource*)D3DVertexBuffer->Buffer, 0);

		D3DVertexBuffer->Size = VertexBuffer->Size;
		D3DVertexBuffer->Stride = VertexBuffer->Stride;
		D3DVertexBuffer->Revision = VertexBuffer->Revision;
	}

	return D3DVertexBuffer;
}

/*
 * Input layout implementation
 */

static void FreeCachedInputLayout(struct lel_d3d11* LelD3D11, struct leld3d11_input_layout* InputLayout){
	ASSERT(LelD3D11->FirstFreeInputLayout > 0);

	// Free D3D input layout
	ID3D11InputLayout_Release(InputLayout->Layout);
	// Add id to free list
	LelD3D11->FreeInputLayouts[--LelD3D11->FirstFreeInputLayout] = InputLayout->Handle.Id;

	struct leld3d11_handle Handle = InputLayout->Handle;

	// Invalidate handle by incrementing the revision
	IncrementHandleRevision(&Handle);
	// Zero everything except handle
	memset(InputLayout, 0, sizeof(struct leld3d11_input_layout));
	InputLayout->Handle = Handle;
}

static struct leld3d11_input_layout* GetCachedInputLayout(struct lel_d3d11* LelD3D11, struct vertex_buffer_desc* VertexBufferDesc){
	struct leld3d11_handle* Handle = LELD3D_HANDLE(VertexBufferDesc->Handle);
	struct leld3d11_input_layout* InputLayout = &LelD3D11->InputLayouts[Handle->Id];

	ASSERT(VertexBufferDesc->BufferCount <= MAX_VERTEX_BUFFERS);
	ASSERT(VertexBufferDesc->ComponentCount <= MAX_VERTEX_COMPONENTS);
	ASSERT(VertexBufferDesc->ComponentCount > 0);

	if(InputLayout->Handle.Revision != Handle->Revision){
		if(LelD3D11->FirstFreeInputLayout == MAX_CACHED_INPUT_LAYOUTS){
			if(LelD3D11->NextFreeInputLayout >= MAX_CACHED_INPUT_LAYOUTS)
				LelD3D11->NextFreeInputLayout = 0;

			FreeCachedInputLayout(LelD3D11, &LelD3D11->InputLayouts[LelD3D11->NextFreeInputLayout++]);
		}

		ASSERT(LelD3D11->FirstFreeInputLayout < MAX_CACHED_INPUT_LAYOUTS);

		InputLayout = &LelD3D11->InputLayouts[LelD3D11->FreeInputLayouts[LelD3D11->FirstFreeInputLayout++]];
		IncrementHandleRevision(&InputLayout->Handle);
		*Handle = InputLayout->Handle;

		// Sort vertex components by type to allow the shader to assume a specific order

		u32 FinalIndex = VertexBufferDesc->ComponentCount - 1;

		for(u32 i = 0; i < FinalIndex; ++i){
			if(VertexBufferDesc->Components[FinalIndex].Type < VertexBufferDesc->Components[i].Type){
				struct vertex_component Temp = VertexBufferDesc->Components[i];

				VertexBufferDesc->Components[i] = VertexBufferDesc->Components[FinalIndex];
				VertexBufferDesc->Components[FinalIndex] = Temp;
			}

			if(VertexBufferDesc->Components[i].Type > VertexBufferDesc->Components[i + 1].Type){
				struct vertex_component Temp = VertexBufferDesc->Components[i];

				VertexBufferDesc->Components[i] = VertexBufferDesc->Components[i + 1];
				VertexBufferDesc->Components[i + 1] = Temp;
			}
		}

		// Assemble a dummy vertex shader to create an input layout that can be used with other vertex shaders that share the same inputs

		char TempBuffer[4096] = {0};
		struct memory_arena Arena;

		InitializeStaticArena(&Arena, TempBuffer, sizeof(TempBuffer));

		struct string ShaderText = PushString(&Arena, STR_LIT("struct VS_INPUT{"));
		D3D11_INPUT_ELEMENT_DESC InputDesc[MAX_VERTEX_COMPONENTS];

		for(u32 i = 0; i < VertexBufferDesc->ComponentCount; ++i){
			struct string SemanticName = {0};
			UINT          SemanticIndex = 0;
			DXGI_FORMAT   Format = DXGI_FORMAT_UNKNOWN;
			struct string TypeName = {0};

			switch(VertexBufferDesc->Components[i].Type){
			case VertexComponent_Position:
				SemanticName = STR_LIT("POSITION");
				Format = DXGI_FORMAT_R32G32B32_FLOAT;
				TypeName = STR_LIT("float3");
				break;
			case VertexComponent_Normal:
				SemanticName = STR_LIT("NORMAL");
				Format = DXGI_FORMAT_R32G32B32_FLOAT;
				TypeName = STR_LIT("float3");
				break;
			case VertexComponent_Color:
				SemanticName = STR_LIT("COLOR");
				Format = DXGI_FORMAT_R8G8B8A8_UNORM;
				TypeName = STR_LIT("float4");
				break;
			case VertexComponent_TexCoord2D_0:
				SemanticName = STR_LIT("TEXCOORD2D");
				SemanticIndex = 0;
				Format = DXGI_FORMAT_R32G32_FLOAT;
				TypeName = STR_LIT("float2");
				break;
			case VertexComponent_TexCoord2D_1:
				SemanticName = STR_LIT("TEXCOORD2D");
				SemanticIndex = 1;
				Format = DXGI_FORMAT_R32G32_FLOAT;
				TypeName = STR_LIT("float2");
				break;
			case VertexComponent_TexCoord2D_2:
				SemanticName = STR_LIT("TEXCOORD2D");
				SemanticIndex = 2;
				Format = DXGI_FORMAT_R32G32_FLOAT;
				TypeName = STR_LIT("float2");
				break;
			case VertexComponent_TexCoord2D_3:
				SemanticName = STR_LIT("TEXCOORD2D");
				SemanticIndex = 3;
				Format = DXGI_FORMAT_R32G32_FLOAT;
				TypeName = STR_LIT("float2");
				break;
			case VertexComponent_TexCoord3D_0:
				SemanticName = STR_LIT("TEXCOORD3D");
				SemanticIndex = 0;
				Format = DXGI_FORMAT_R32G32B32_FLOAT;
				TypeName = STR_LIT("float3");
				break;
			case VertexComponent_TexCoord3D_1:
				SemanticName = STR_LIT("TEXCOORD3D");
				SemanticIndex = 1;
				Format = DXGI_FORMAT_R32G32B32_FLOAT;
				TypeName = STR_LIT("float3");
				break;
			case VertexComponent_TexCoord3D_2:
				SemanticName = STR_LIT("TEXCOORD3D");
				SemanticIndex = 2;
				Format = DXGI_FORMAT_R32G32B32_FLOAT;
				TypeName = STR_LIT("float3");
				break;
			case VertexComponent_TexCoord3D_3:
				SemanticName = STR_LIT("TEXCOORD3D");
				SemanticIndex = 3;
				Format = DXGI_FORMAT_R32G32B32_FLOAT;
				TypeName = STR_LIT("float3");
				break;
			default:
				ASSERT(!"Invalid vertex component function");
			}

			InputDesc[i].SemanticName = SemanticName.Data;
			InputDesc[i].SemanticIndex = SemanticIndex;
			InputDesc[i].Format = Format;
			InputDesc[i].InputSlot = VertexBufferDesc->Components[i].BufferIndex;
			InputDesc[i].AlignedByteOffset = VertexBufferDesc->Components[i].Offset;
			InputDesc[i].InputSlotClass = D3D11_INPUT_PER_VERTEX_DATA;
			InputDesc[i].InstanceDataStepRate = 0;

			char NumberBuffer[22];

			ShaderText.Size += PushString(&Arena, TypeName).Size;
			ShaderText.Size += PushString(&Arena, STR_LIT(" var")).Size;
			ShaderText.Size += PushString(&Arena, U64ToString(i, NumberBuffer)).Size;
			ShaderText.Size += PushString(&Arena, STR_LIT(":")).Size;
			ShaderText.Size += PushString(&Arena, SemanticName).Size;
			ShaderText.Size += PushString(&Arena, U64ToString(SemanticIndex, NumberBuffer)).Size;
			ShaderText.Size += PushString(&Arena, STR_LIT(";")).Size;
		}

		ShaderText.Size += PushString(&Arena, STR_LIT("};void vs_main(VS_INPUT input){}")).Size;

		ID3DBlob* Error;
		ID3DBlob* VBlob;

		HRESULT Hr = LelD3D11->D3DCompile(ShaderText.Data, ShaderText.Size, NULL, NULL, NULL, "vs_main", VERTEX_SHADER_VERSION, 0, 0, &VBlob, &Error);

		if(FAILED(Hr))
			LelD3D11->Platform->ReportError(Platform_Error_Fatal, ID3D10Blob_GetBufferPointer(Error));

		if(Error)
			ID3D10Blob_Release(Error);

		ID3D11VertexShader* DummyVShader;

		Hr = ID3D11Device_CreateVertexShader(LelD3D11->Device,
		                                     ID3D10Blob_GetBufferPointer(VBlob),
		                                     ID3D10Blob_GetBufferSize(VBlob),
		                                     NULL,
		                                     &DummyVShader);
		ASSERT_HR(Hr);

		Hr = ID3D11Device_CreateInputLayout(LelD3D11->Device,
		                                    InputDesc,
		                                    VertexBufferDesc->ComponentCount,
		                                    ID3D10Blob_GetBufferPointer(VBlob),
		                                    ID3D10Blob_GetBufferSize(VBlob),
		                                    &InputLayout->Layout);
		ASSERT_HR(Hr);

		ID3D11VertexShader_Release(DummyVShader);
		ID3D10Blob_Release(VBlob);
	}

	return InputLayout;
}

static HMODULE LoadD3DCompilerDll(const wchar_t* DllName){
	HMODULE Handle = LoadLibraryW(DllName);

	if(!Handle){
		wchar_t Buffer[MAX_PATH];
		DWORD PathLen = GetModuleFileNameW(LelD3DInstance ? LelD3DInstance : GetModuleHandleW(NULL), Buffer, ARRAY_SIZE(Buffer));
		DWORD NameLen = 0;

		for(const wchar_t* P = DllName; *P; ++P)
			++NameLen;

		if(PathLen + NameLen + 2 < ARRAY_SIZE(Buffer)){
			Buffer[PathLen] = L'\\';
			CopyMemory(Buffer + PathLen + 1, DllName, NameLen);
			Buffer[PathLen + 1 + NameLen] = '\0';
			Handle = LoadLibraryW(Buffer);
		}
	}

	return Handle;
}

/*
 * Render interface implementation
 */

static RENDERER_INITIALIZE(LelD3D11Initialize){
	ASSERT(ALIGNOF(struct leld3d11_handle) == ALIGNOF(render_handle)); // Can't be a static assert because the ALIGNOF macro is not constexpr
	ASSERT(!Renderer->Data); // Already initialized

	if(!PlatformWindow)
		return false;

	struct lel_d3d11* LelD3D11 = Platform->ReserveMemory(sizeof(struct lel_d3d11));

	if(!LelD3D11)
		return false;

	Platform->CommitMemory(LelD3D11, sizeof(struct lel_d3d11));

	LelD3D11->Platform = Platform;
	LelD3D11->Window = PlatformWindow;
	Renderer->Data = LelD3D11;

	// Initialize resource handles

	for(u32 i = 0; i < MAX_CACHED_INDEX_BUFFERS; ++i){
		LelD3D11->IndexBuffers[i].Handle.Id = i;
		LelD3D11->IndexBuffers[i].Handle.Revision = U32_MAX; // Set initial revision to U32_MAX to invalidate all zero handles
		LelD3D11->FreeIndexBuffers[i] = i;
	}

	for(u32 i = 0; i < MAX_CACHED_VERTEX_BUFFERS; ++i){
		LelD3D11->VertexBuffers[i].Handle.Id = i;
		LelD3D11->VertexBuffers[i].Handle.Revision = U32_MAX; // Set initial revision to U32_MAX to invalidate all zero handles
		LelD3D11->FreeVertexBuffers[i] = i;
	}

	for(u32 i = 0; i < MAX_CACHED_INPUT_LAYOUTS; ++i){
		LelD3D11->InputLayouts[i].Handle.Id = i;
		LelD3D11->InputLayouts[i].Handle.Revision = U32_MAX; // Set initial revision to U32_MAX to invalidate all zero handles
		LelD3D11->FreeInputLayouts[i] = i;
	}

	// Load required functions from user32

	HMODULE User32 = GetModuleHandleW(L"user32.dll"); // User32 must always be loaded at this point

	if(!User32){
		LelD3D11->Platform->ReportError(Platform_Error_Fatal, "user32.dll not loaded");
		goto error_cleanup;
	}

#define WIN32_FUNC(name, ret, args) \
	LelD3D11->name = (ret(WINAPI*)args)GetProcAddress(User32, STRINGIFY(name)); \
	if(!LelD3D11->name){ \
		LelD3D11->Platform->ReportError(Platform_Error_NonFatal, "Unable to load required procedures from user32.dll"); \
		goto error_cleanup; \
	}
	USER32_FUNCS
#undef WIN32_FUNC

	// Initialize UUIDs

	LelD3D11->IID_IDXGIFactory = (GUID){0x7b7166ec, 0x21c7, 0x44ae, {0xb2, 0x1a, 0xc9, 0xae, 0x32, 0x1a, 0xe3, 0x69}};
	LelD3D11->IID_ID3D11InfoQueue = (GUID){0x6543dbb6, 0x1b48, 0x42f5, {0xab, 0x82, 0xe9, 0x7e, 0xc7, 0x43, 0x26, 0xf6}};
	LelD3D11->IID_ID3D11Debug = (GUID){0x79cf2233, 0x7536, 0x4948, {0x9d, 0x36, 0x1e, 0x46, 0x92, 0xdc, 0x57, 0x60}};
	LelD3D11->IID_ID3D11Texture2D = (GUID){0x6f15aaf2, 0xd208, 0x4e89, {0x9a, 0xb4, 0x48, 0x95, 0x35, 0xd3, 0x4f, 0x9c}};

	// Load d3d11.dll

	LelD3D11->D3D11Dll = LoadLibraryW(L"d3d11.dll");

	if(!LelD3D11->D3D11Dll){
		LelD3D11->Platform->ReportError(Platform_Error_NonFatal, "Unable to load d3d11.dll");
		goto error_cleanup;
	}

	HRESULT Hr;

	typedef HRESULT(WINAPI*create_device_and_swap_chain)(IDXGIAdapter*,
	                                                     D3D_DRIVER_TYPE,
	                                                     HMODULE,
	                                                     UINT,
	                                                     const D3D_FEATURE_LEVEL*,
	                                                     UINT,
	                                                     UINT,
	                                                     const DXGI_SWAP_CHAIN_DESC*,
	                                                     IDXGISwapChain**,
	                                                     ID3D11Device**,
	                                                     D3D_FEATURE_LEVEL*,
	                                                     ID3D11DeviceContext**);

	create_device_and_swap_chain D3D11CreateDeviceAndSwapChain = (create_device_and_swap_chain)GetProcAddress(LelD3D11->D3D11Dll, "D3D11CreateDeviceAndSwapChain");

	if(!D3D11CreateDeviceAndSwapChain){
		LelD3D11->Platform->ReportError(Platform_Error_NonFatal, "Procedure D3DCreateDeviceAndSwapChain not found in d3d11.dll");
		goto error_cleanup;
	}

	// Create swap chain, device and context

	DXGI_SWAP_CHAIN_DESC SwapChainDesc = {
		.BufferDesc.Format = DXGI_FORMAT_R8G8B8A8_UNORM,
		.SampleDesc = {1, 0},
		.BufferUsage = DXGI_USAGE_RENDER_TARGET_OUTPUT,
		.BufferCount = 2,
		.OutputWindow = PlatformWindow,
		.Windowed = TRUE,
		.SwapEffect = DXGI_SWAP_EFFECT_FLIP_DISCARD,
		.Flags = DXGI_SWAP_CHAIN_FLAG_ALLOW_MODE_SWITCH
	};

	HMODULE NtDll = GetModuleHandleW(L"ntdll.dll");
	ASSERT(NtDll);

	typedef NTSTATUS(WINAPI*rtl_get_version)(RTL_OSVERSIONINFOW* lpVersionInformation);

	rtl_get_version RtlGetVersion = (rtl_get_version)GetProcAddress(NtDll, "RtlGetVersion");
	ASSERT(RtlGetVersion);

	OSVERSIONINFOW VersionInfo = {0};

	if(RtlGetVersion(&VersionInfo) == 0){
		if(VersionInfo.dwMajorVersion == 6){
			if(VersionInfo.dwMinorVersion >= 2) // Windows 8
				SwapChainDesc.SwapEffect = DXGI_SWAP_EFFECT_FLIP_SEQUENTIAL;
			else // Windows 7 or Vista
				SwapChainDesc.SwapEffect = DXGI_SWAP_EFFECT_DISCARD;
		}else if(VersionInfo.dwMajorVersion < 6){ // Windows versions lower than 6 do not support d3d11 and we shouldn't even have gotten this far
			SwapChainDesc.SwapEffect = DXGI_SWAP_EFFECT_DISCARD;
		}
	}

	D3D_FEATURE_LEVEL FeatureLevels[] = {D3D_FEATURE_LEVEL_11_0};

	Hr = D3D11CreateDeviceAndSwapChain(NULL,
	                                   D3D_DRIVER_TYPE_HARDWARE,
	                                   NULL,
	                                   DEBUG ? D3D11_CREATE_DEVICE_DEBUG : 0,
	                                   FeatureLevels,
	                                   ARRAY_SIZE(FeatureLevels),
	                                   D3D11_SDK_VERSION,
	                                   &SwapChainDesc,
	                                   &LelD3D11->SwapChain,
	                                   &LelD3D11->Device,
	                                   NULL,
	                                   &LelD3D11->Context);

	if(FAILED(Hr)){
		Platform->ReportError(Platform_Error_NonFatal, "Failed to create D3D11 Device and swap chain");
		goto error_cleanup;
	}


#if DEBUG
	// Enable debug break on API errors

	ID3D11InfoQueue* Info;

	Hr = ID3D11Device_QueryInterface(LelD3D11->Device, &LelD3D11->IID_ID3D11InfoQueue, (void**)&Info);
	ASSERT_HR(Hr);
	Hr = ID3D11InfoQueue_SetBreakOnSeverity(Info, D3D11_MESSAGE_SEVERITY_CORRUPTION, TRUE);
	ASSERT_HR(Hr);
	Hr = ID3D11InfoQueue_SetBreakOnSeverity(Info, D3D11_MESSAGE_SEVERITY_ERROR, TRUE);
	ASSERT_HR(Hr);

	ID3D11InfoQueue_Release(Info);
#endif

	// Disable Alt+Enter

	IDXGIFactory* Factory;

	Hr = IDXGISwapChain_GetParent(LelD3D11->SwapChain, &LelD3D11->IID_IDXGIFactory, (void**)&Factory);
	ASSERT_HR(Hr);
	Hr = IDXGIFactory_MakeWindowAssociation(Factory, PlatformWindow, DXGI_MWA_NO_ALT_ENTER);
	ASSERT_HR(Hr);

	IDXGIFactory_Release(Factory);

	// Create default rasterizer state

	D3D11_RASTERIZER_DESC RasterizerDesc = {
		.FillMode = D3D11_FILL_SOLID,
		.CullMode = D3D11_CULL_NONE,
	};

	Hr = ID3D11Device_CreateRasterizerState(LelD3D11->Device, &RasterizerDesc, &LelD3D11->RasterizerState);
	ASSERT_HR(Hr);

	// Create default blend state

	D3D11_BLEND_DESC BlendDesc = {
		.RenderTarget[0] = {
			.BlendEnable = TRUE,
			.SrcBlend = D3D11_BLEND_SRC_ALPHA,
			.DestBlend = D3D11_BLEND_INV_SRC_ALPHA,
			.BlendOp = D3D11_BLEND_OP_ADD,
			.SrcBlendAlpha = D3D11_BLEND_SRC_ALPHA,
			.DestBlendAlpha = D3D11_BLEND_INV_SRC_ALPHA,
			.BlendOpAlpha = D3D11_BLEND_OP_ADD,
			.RenderTargetWriteMask = D3D11_COLOR_WRITE_ENABLE_ALL,
		}
	};

	Hr = ID3D11Device_CreateBlendState(LelD3D11->Device, &BlendDesc, &LelD3D11->BlendState);
	ASSERT_HR(Hr);

	// Create default depth stencil state

	D3D11_DEPTH_STENCIL_DESC DepthStencilDesc = {
		.DepthEnable = FALSE,
		.DepthWriteMask = D3D11_DEPTH_WRITE_MASK_ALL,
		.DepthFunc = D3D11_COMPARISON_LESS,
		.StencilEnable = FALSE,
		.StencilReadMask = D3D11_DEFAULT_STENCIL_READ_MASK,
		.StencilWriteMask = D3D11_DEFAULT_STENCIL_WRITE_MASK,
		// .FrontFace = ...
		// .BackFace = ...
	};

	Hr = ID3D11Device_CreateDepthStencilState(LelD3D11->Device, &DepthStencilDesc, &LelD3D11->DepthStencilState);
	ASSERT_HR(Hr);

	// Load shader compiler dll

	LelD3D11->D3DCompilerDll = LoadD3DCompilerDll(L"D3DCompiler_47.dll");

	if(!LelD3D11->D3DCompilerDll)
		LelD3D11->D3DCompilerDll = LoadD3DCompilerDll(L"D3DCompiler_43.dll");

	if(!LelD3D11->D3DCompilerDll){
		LelD3D11->Platform->ReportError(Platform_Error_NonFatal, "Unable to load supported d3dcompiler.dll");
		goto error_cleanup;
	}

	LelD3D11->D3DCompile = (d3d_compile)GetProcAddress(LelD3D11->D3DCompilerDll, "D3DCompile");

	// Create default vertex and pixel shaders

	const char hlsl[] =
		"#line " STRINGIFY(__LINE__) "                       \n\n" // actual line number in this file for nicer error messages
		"                                                      \n"
		"struct VS_INPUT                                       \n"
		"{                                                     \n"
		"     float3 pos   : POSITION;                         \n" // these names must match D3D11_INPUT_ELEMENT_DESC array
		"     float4 color : COLOR;                            \n"
		"};                                                    \n"
		"                                                      \n"
		"struct PS_INPUT                                       \n"
		"{                                                     \n"
		"  float4 pos   : SV_POSITION;                         \n" // these names do not matter, except SV_... ones
		"  float4 color : COLOR;                               \n"
		"};                                                    \n"
		"                                                      \n"
		"PS_INPUT vs_main(VS_INPUT input)                      \n"
		"{                                                     \n"
		"    PS_INPUT output;                                  \n"
		"    output.pos = float4(input.pos, 1.0f);             \n"
		"    output.color = float4(input.color);               \n"
		"    return output;                                    \n"
		"}                                                     \n"
		"                                                      \n"
		"float4 ps_main(PS_INPUT input) : SV_TARGET            \n"
		"{                                                     \n"
		"    return input.color;                               \n"
		"}                                                     \n";

	ID3DBlob* Error;
	ID3DBlob* VBlob;
	Hr = LelD3D11->D3DCompile(hlsl, sizeof(hlsl), NULL, NULL, NULL, VERTEX_SHADER_ENTRY_POINT, VERTEX_SHADER_VERSION, 0, 0, &VBlob, &Error);

	if(FAILED(Hr)){
		ID3D10Blob_Release(VBlob);
		LelD3D11->Platform->ReportError(Platform_Error_NonFatal, ID3D10Blob_GetBufferPointer(Error));
		goto error_cleanup;
	}

	ID3DBlob* PBlob;

	Hr = LelD3D11->D3DCompile(hlsl, sizeof(hlsl), NULL, NULL, NULL, PIXEL_SHADER_ENTRY_POINT, PIXEL_SHADER_VERSION, 0, 0, &PBlob, &Error);

	if(FAILED(Hr)){
		ID3D10Blob_Release(PBlob);
		LelD3D11->Platform->ReportError(Platform_Error_NonFatal, ID3D10Blob_GetBufferPointer(Error));
		goto error_cleanup;
	}

	Hr = ID3D11Device_CreateVertexShader(LelD3D11->Device, ID3D10Blob_GetBufferPointer(VBlob), ID3D10Blob_GetBufferSize(VBlob), NULL, &LelD3D11->VShader);
	ASSERT_HR(Hr);

	Hr = ID3D11Device_CreatePixelShader(LelD3D11->Device, ID3D10Blob_GetBufferPointer(PBlob), ID3D10Blob_GetBufferSize(PBlob), NULL, &LelD3D11->PShader);
	ASSERT_HR(Hr);

	ID3D10Blob_Release(VBlob);
	ID3D10Blob_Release(PBlob);

	return true;

error_cleanup:
	Renderer->Impl.Shutdown(Renderer);

	return false;
}

static RENDERER_SHUTDOWN(LelD3D11Shutdown){
	struct lel_d3d11* LelD3D11 = Renderer->Data;

	Renderer->Impl.FlushResources(Renderer);

#if 1
	if(LelD3D11->VShader)
		ID3D11VertexShader_Release(LelD3D11->VShader);

	if(LelD3D11->PShader)
		ID3D11PixelShader_Release(LelD3D11->PShader);

	if(LelD3D11->BlendState)
		ID3D11BlendState_Release(LelD3D11->BlendState);

	if(LelD3D11->DepthStencilState)
		ID3D11DepthStencilState_Release(LelD3D11->DepthStencilState);

	if(LelD3D11->RasterizerState)
		ID3D11RasterizerState_Release(LelD3D11->RasterizerState);
#endif

	if(LelD3D11->RenderTargetView)
		ID3D11RenderTargetView_Release(LelD3D11->RenderTargetView);

	if(LelD3D11->DepthStencilView)
		ID3D11DepthStencilView_Release(LelD3D11->DepthStencilView);

	if(LelD3D11->SwapChain){
		Renderer->Impl.SetFullscreenMode(Renderer, Fullscreen_None);
		IDXGISwapChain_Release(LelD3D11->SwapChain);
	}

	if(LelD3D11->Context){
#if DEBUG
		// Clear and flush context to remove objects with Refcount and Intref == 0 from debug output
		ID3D11DeviceContext_ClearState(LelD3D11->Context);
		ID3D11DeviceContext_Flush(LelD3D11->Context);
#endif
		ID3D11DeviceContext_Release(LelD3D11->Context);
	}

	if(LelD3D11->Device){
#if DEBUG
		ID3D11Debug* DebugDevice;
		HRESULT Hr;

		Hr = ID3D11Device_QueryInterface(LelD3D11->Device, &LelD3D11->IID_ID3D11Debug, (void**)&DebugDevice);
		ASSERT_HR(Hr);
		Hr = ID3D11Debug_ReportLiveDeviceObjects(DebugDevice, D3D11_RLDO_DETAIL);
		ASSERT_HR(Hr);

		ID3D11Debug_Release(DebugDevice);
#endif

		ID3D11Device_Release(LelD3D11->Device);
	}

	if(LelD3D11->D3DCompilerDll)
		FreeLibrary(LelD3D11->D3DCompilerDll);

	if(LelD3D11->D3D11Dll)
		FreeLibrary(LelD3D11->D3D11Dll);

	LelD3D11->Platform->FreeMemory(LelD3D11, sizeof(struct lel_d3d11));

	Renderer->Data = NULL;
}

static RENDERER_BEGIN_FRAME(LelD3D11BeginFrame){
	struct lel_d3d11* LelD3D11 = Renderer->Data;

	// Skip rendering if window is minimized
	if(LelD3D11->IsIconic(LelD3D11->Window))
		return false;

	RECT Rect;
	LONG Width;
	LONG Height;

	LelD3D11->GetClientRect(LelD3D11->Window, &Rect);

	Width = Rect.right - Rect.left;
	Height = Rect.bottom - Rect.top;

	if(Width == 0 || Height == 0)
		return false;

	if(!LelD3D11->RenderTargetView || Width != LelD3D11->Width || Height != LelD3D11->Height){
		if(LelD3D11->RenderTargetView){
			ID3D11DeviceContext_ClearState(LelD3D11->Context);
			ID3D11RenderTargetView_Release(LelD3D11->RenderTargetView);
			ID3D11DepthStencilView_Release(LelD3D11->DepthStencilView);
			LelD3D11->RenderTargetView = NULL;
			LelD3D11->DepthStencilView = NULL;
		}

		HRESULT Hr;

		Hr = IDXGISwapChain_ResizeBuffers(LelD3D11->SwapChain, 0, Width, Height, DXGI_FORMAT_UNKNOWN, 0);

		if(Hr == DXGI_ERROR_DEVICE_REMOVED || Hr == DXGI_ERROR_DEVICE_RESET){
			HandleD3D11DeviceLost(Renderer);

			return false;
		}

		if(FAILED(Hr))
			LelD3D11->Platform->ReportError(Platform_Error_Fatal, "D3D11: Failed to resize swap chain");

		// Create render target view

		D3D11_RENDER_TARGET_VIEW_DESC RenderTargetViewDesc = {
			.Format = DXGI_FORMAT_R8G8B8A8_UNORM,
			.ViewDimension = D3D11_RTV_DIMENSION_TEXTURE2D
		};

		ID3D11Texture2D* Backbuffer;

		Hr = IDXGISwapChain_GetBuffer(LelD3D11->SwapChain, 0, &LelD3D11->IID_ID3D11Texture2D, (void**)&Backbuffer);
		ASSERT_HR(Hr);
		Hr = ID3D11Device_CreateRenderTargetView(LelD3D11->Device, (ID3D11Resource*)Backbuffer, &RenderTargetViewDesc, &LelD3D11->RenderTargetView);
		ASSERT_HR(Hr);

		ID3D11Texture2D_Release(Backbuffer);

		// Create depth stencil view

		D3D11_TEXTURE2D_DESC DepthDesc = {
			.Width = Width,
			.Height = Height,
			.MipLevels = 1,
			.ArraySize = 1,
			.Format = DXGI_FORMAT_D24_UNORM_S8_UINT,
			.SampleDesc = {1, 0},
			.Usage = D3D11_USAGE_DEFAULT,
			.BindFlags = D3D11_BIND_DEPTH_STENCIL
		};

		ID3D11Texture2D* DepthStencil;

		Hr = ID3D11Device_CreateTexture2D(LelD3D11->Device, &DepthDesc, NULL, &DepthStencil);
		ASSERT_HR(Hr);
		Hr = ID3D11Device_CreateDepthStencilView(LelD3D11->Device, (ID3D11Resource*)DepthStencil, NULL, &LelD3D11->DepthStencilView);
		ASSERT_HR(Hr);

		ID3D11Texture2D_Release(DepthStencil);

		LelD3D11->Width = Width;
		LelD3D11->Height = Height;
	}

	if(LelD3D11->RenderTargetView)
		ID3D11DeviceContext_OMSetRenderTargets(LelD3D11->Context, 1, &LelD3D11->RenderTargetView, LelD3D11->DepthStencilView);

	D3D11_VIEWPORT Viewport = {0};

	Viewport.Width = Width;
	Viewport.Height = Height;
	Viewport.MaxDepth = 1.0f;

	ID3D11DeviceContext_RSSetState(LelD3D11->Context, LelD3D11->RasterizerState);
	ID3D11DeviceContext_OMSetDepthStencilState(LelD3D11->Context, LelD3D11->DepthStencilState, 0);
	ID3D11DeviceContext_OMSetBlendState(LelD3D11->Context, LelD3D11->BlendState, NULL, 0xFFFFFFFF);
	ID3D11DeviceContext_RSSetViewports(LelD3D11->Context, 1, &Viewport);

	ID3D11DeviceContext_VSSetShader(LelD3D11->Context, LelD3D11->VShader, NULL, 0);
	ID3D11DeviceContext_PSSetShader(LelD3D11->Context, LelD3D11->PShader, NULL, 0);

	return true;
}

static RENDERER_END_FRAME(LelD3D11EndFrame){
	UNUSED(Renderer);
}

static RENDERER_PRESENT(LelD3D11Present){
	HRESULT Hr = IDXGISwapChain_Present(((struct lel_d3d11*)Renderer->Data)->SwapChain, 1, 0);

	if(Hr == DXGI_ERROR_DEVICE_REMOVED || Hr == DXGI_ERROR_DEVICE_RESET)
		HandleD3D11DeviceLost(Renderer);
}

static RENDERER_GET_FULLSCREEN_MODE(LelD3D11FullscreenMode){
	return ((struct lel_d3d11*)Renderer->Data)->FullscreenMode;
}

static RENDERER_SET_FULLSCREEN_MODE(LelD3D11SetFullscreenMode){
	struct lel_d3d11* LelD3D11 = Renderer->Data;
	fullscreen_mode CurrentMode = LelD3D11->FullscreenMode;

	if(Mode == CurrentMode)
		return;

	BOOL WindowIsMaximized = LelD3D11->IsZoomed(LelD3D11->Window);

	// Backup current window size and position if the window is not in fullscreen and not maximized
	if(!WindowIsMaximized && CurrentMode == Fullscreen_None){
		RECT Rect;

		LelD3D11->GetWindowRect(LelD3D11->Window, &Rect);

		LelD3D11->WindowXPos = Rect.left;
		LelD3D11->WindowYPos = Rect.top;
		LelD3D11->WindowWidth = Rect.right - Rect.left;
		LelD3D11->WindowHeight = Rect.bottom - Rect.top;
	}

	if(Mode == Fullscreen_None){
		if(CurrentMode == Fullscreen_Borderless){
			LelD3D11->SetWindowLongPtrW(LelD3D11->Window, GWL_STYLE, WS_VISIBLE | WS_OVERLAPPEDWINDOW);
			LelD3D11->SetWindowPos(LelD3D11->Window,
			             NULL,
			             LelD3D11->WindowXPos,
			             LelD3D11->WindowYPos,
			             LelD3D11->WindowWidth,
			             LelD3D11->WindowHeight,
			             SWP_FRAMECHANGED);

			LelD3D11->FullscreenMode = Mode;

			if(LelD3D11->WindowIsMaximized)
				LelD3D11->ShowWindow(LelD3D11->Window, SW_SHOWMAXIMIZED);
		}else if(CurrentMode == Fullscreen_Exclusive){
			if(SUCCEEDED(IDXGISwapChain_SetFullscreenState(LelD3D11->SwapChain, FALSE, NULL)))
				LelD3D11->FullscreenMode = Mode;
		}
	}else if(Mode == Fullscreen_Borderless){
		LelD3D11->WindowIsMaximized = !!WindowIsMaximized;
		LelD3D11->SetWindowLongPtrW(LelD3D11->Window, GWL_STYLE, WS_VISIBLE | WS_POPUP);
		LelD3D11->SetWindowPos(LelD3D11->Window, NULL, 0, 0, LelD3D11->GetSystemMetrics(SM_CXSCREEN), LelD3D11->GetSystemMetrics(SM_CYSCREEN), SWP_FRAMECHANGED);
		LelD3D11->FullscreenMode = Mode;
	}else if(Mode == Fullscreen_Exclusive){
		if(SUCCEEDED(IDXGISwapChain_SetFullscreenState(LelD3D11->SwapChain, TRUE, NULL)))
			LelD3D11->FullscreenMode = Mode;
	}
}

static RENDERER_RESOLUTION(LelD3D11Resolution){
	struct lel_d3d11* LelD3D11 = Renderer->Data;

	*Width = LelD3D11->Width;
	*Height = LelD3D11->Height;
}

static RENDERER_FLUSH_RESOURCES(LelD3D11FlushResources){
	struct lel_d3d11* LelD3D11 = Renderer->Data;

	for(u32 i = 0; i < MAX_CACHED_INDEX_BUFFERS; ++i){
		if(LelD3D11->IndexBuffers[i].Buffer)
			FreeCachedIndexBuffer(LelD3D11, &LelD3D11->IndexBuffers[i]);
	}

	for(u32 i = 0; i < MAX_CACHED_VERTEX_BUFFERS; ++i){
		if(LelD3D11->VertexBuffers[i].Buffer)
			FreeCachedVertexBuffer(LelD3D11, &LelD3D11->VertexBuffers[i]);
	}

	for(u32 i = 0; i < MAX_CACHED_INPUT_LAYOUTS; ++i){
		if(LelD3D11->InputLayouts[i].Layout)
			FreeCachedInputLayout(LelD3D11, &LelD3D11->InputLayouts[i]);
	}
}

static RENDERER_CLEAR(LelD3D11Clear){
	struct lel_d3d11* LelD3D11 = Renderer->Data;

	if(ClearColor){
		FLOAT RGBA[4];

		RGBA[0] = Color.R / 255.0f;
		RGBA[1] = Color.G / 255.0f;
		RGBA[2] = Color.B / 255.0f;
		RGBA[3] = Color.A / 255.0f;

		ID3D11DeviceContext_ClearRenderTargetView(LelD3D11->Context, LelD3D11->RenderTargetView, RGBA);
	}

	UINT ClearFlags = 0;

	if(ClearDepth)
		ClearFlags |= D3D11_CLEAR_DEPTH;

	if(ClearStencil)
		ClearFlags |= D3D11_CLEAR_STENCIL;

	if(ClearFlags != 0)
		ID3D11DeviceContext_ClearDepthStencilView(LelD3D11->Context, LelD3D11->DepthStencilView, ClearFlags, Depth, Stencil);
}

static RENDERER_SET_INDEX_BUFFER(LelD3D11SetIndexBuffer){
	struct lel_d3d11* LelD3D11 = Renderer->Data;
	struct leld3d11_index_buffer* D3DBuffer = GetCachedIndexBuffer(LelD3D11, IndexBuffer);
	DXGI_FORMAT IndexFormat = DXGI_FORMAT_UNKNOWN;

	switch(D3DBuffer->Type){
	case IndexBuffer_U16:
		IndexFormat = DXGI_FORMAT_R16_UINT;
		break;
	case IndexBuffer_U32:
		IndexFormat = DXGI_FORMAT_R32_UINT;
		break;
	default:
		ASSERT(!"Invalid index buffer type");
	};

	ID3D11DeviceContext_IASetIndexBuffer(LelD3D11->Context, D3DBuffer->Buffer, IndexFormat, 0);
}

static RENDERER_SET_VERTEX_BUFFERS(LelD3D11SetVertexBuffers){
	ASSERT(Desc->BufferCount <= MAX_VERTEX_BUFFERS);

	struct lel_d3d11* LelD3D11 = Renderer->Data;
	ID3D11Buffer* D3DBuffers[MAX_VERTEX_BUFFERS];
	UINT          Strides[MAX_VERTEX_BUFFERS];
	UINT          Offsets[MAX_VERTEX_BUFFERS] = {0}; // Unused

	for(u32 i = 0; i < Desc->BufferCount; ++i){
		struct leld3d11_vertex_buffer* D3DVertexBuffer = GetCachedVertexBuffer(LelD3D11, VertexBuffers[i]);

		D3DBuffers[i] = D3DVertexBuffer->Buffer;
		Strides[i] = D3DVertexBuffer->Stride;
	}

	ID3D11DeviceContext_IASetVertexBuffers(LelD3D11->Context, 0, Desc->BufferCount, D3DBuffers, Strides, Offsets);
	ID3D11DeviceContext_IASetInputLayout(LelD3D11->Context, GetCachedInputLayout(LelD3D11, Desc)->Layout);
}

static RENDERER_DRAW(LelD3D11Draw){
	struct lel_d3d11*      LelD3D11 = Renderer->Data;
	D3D_PRIMITIVE_TOPOLOGY Topology = D3D11_PRIMITIVE_TOPOLOGY_UNDEFINED;

	switch(Primitive){
	case Render_Points:
		Topology = D3D11_PRIMITIVE_TOPOLOGY_POINTLIST;
		break;
	case Render_Lines:
		Count *= 2;
		Topology = D3D11_PRIMITIVE_TOPOLOGY_LINELIST;
		break;
	case Render_LineStrip:
		Count += 1;
		Topology = D3D11_PRIMITIVE_TOPOLOGY_LINESTRIP;
		break;
	case Render_Triangles:
		Count *= 3;
		Topology = D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST;
		break;
	case Render_TriangleStrip:
		Count += 2;
		Topology = D3D11_PRIMITIVE_TOPOLOGY_TRIANGLESTRIP;
		break;
	default:
		ASSERT(!"Invalid render primitive");
	}

	ID3D11DeviceContext_IASetPrimitiveTopology(LelD3D11->Context, Topology);
	ID3D11DeviceContext_Draw(LelD3D11->Context, Count, 0);
}

static RENDERER_DRAW_INDEXED(LelD3D11DrawIndexed){
	struct lel_d3d11*      LelD3D11 = Renderer->Data;
	D3D_PRIMITIVE_TOPOLOGY Topology = D3D11_PRIMITIVE_TOPOLOGY_UNDEFINED;

	switch(Primitive){
	case Render_Points:
		Topology = D3D11_PRIMITIVE_TOPOLOGY_POINTLIST;
		break;
	case Render_Lines:
		Topology = D3D11_PRIMITIVE_TOPOLOGY_LINELIST;
		break;
	case Render_LineStrip:
		Topology = D3D11_PRIMITIVE_TOPOLOGY_LINESTRIP;
		break;
	case Render_Triangles:
		Topology = D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST;
		break;
	case Render_TriangleStrip:
		Topology = D3D11_PRIMITIVE_TOPOLOGY_TRIANGLESTRIP;
		break;
	default:
		ASSERT(!"Invalid render primitive");
	}

	ID3D11DeviceContext_IASetPrimitiveTopology(LelD3D11->Context, Topology);
	ID3D11DeviceContext_DrawIndexed(LelD3D11->Context, IndexCount, FirstIndex, 0);
}

EXPORT INITIALIZE_RENDER_INTERFACE(InitializeRenderInterface){
	Interface->Initialize        = LelD3D11Initialize;
	Interface->Shutdown          = LelD3D11Shutdown;
	Interface->BeginFrame        = LelD3D11BeginFrame;
	Interface->EndFrame          = LelD3D11EndFrame;
	Interface->Present           = LelD3D11Present;
	Interface->FullscreenMode    = LelD3D11FullscreenMode;
	Interface->SetFullscreenMode = LelD3D11SetFullscreenMode;
	Interface->Resolution        = LelD3D11Resolution;
	Interface->FlushResources    = LelD3D11FlushResources;
	Interface->Clear             = LelD3D11Clear;
	Interface->SetIndexBuffer    = LelD3D11SetIndexBuffer;
	Interface->SetVertexBuffers  = LelD3D11SetVertexBuffers;
	Interface->Draw              = LelD3D11Draw;
	Interface->DrawIndexed       = LelD3D11DrawIndexed;
}

static void HandleD3D11DeviceLost(struct renderer_data* Renderer){
	struct lel_d3d11*                LelD3D11 = Renderer->Data;
	const struct platform_interface* Platform = LelD3D11->Platform;
	HWND                             Window = LelD3D11->Window;

	LelD3D11Shutdown(Renderer);
	InitializeRenderInterface(&Renderer->Impl);

	if(!LelD3D11Initialize(Renderer, Window, Platform))
		Platform->ReportError(Platform_Error_Fatal, "D3D11: Device lost");
}

#ifndef STATIC_BUILD
#include "../memory.c"
#include "../string.c"
#ifdef NO_CRT
#define USER_DLLMAIN
#include "../crt.c"
#endif

#endif
