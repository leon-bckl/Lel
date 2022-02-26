#include "../platform.h"
#include "../memory.h"
#include "../render.h"
#include "../string.h"

BEGIN_IGNORE_WARNINGS
#define COBJMACROS
#include <d3d11.h>
#include <d3dcompiler.h>
END_IGNORE_WARNINGS

static HINSTANCE DllInstance;

#ifndef STATIC_BUILD
int STDCALL DllMain(void* hDllHandle, DWORD dwReason, void* lpReserved){
	DllInstance = hDllHandle;

	return true;
}
#endif

struct ALIGN_TYPE(8) d3d11_handle{
	u32 Id;
	u32 Revision;
};

STATIC_ASSERT(sizeof(struct d3d11_handle) == sizeof(render_handle), D3D11HandleSize);

#define D3D_HANDLE(renderHandle) ((struct d3d11_handle*)&(renderHandle))
#define RENDER_HANDLE(d3dHandle) (*(render_handle*)&(d3dHandle))

static void IncrementHandleRevision(struct d3d11_handle* Handle){
	++Handle->Revision;

	if(Handle->Revision == 0) // Revision must not be zero since that is the default value for invalid handles
		++Handle->Revision;
}

#define VERTEX_SHADER_ENTRY_POINT "vs_main"
#define PIXEL_SHADER_ENTRY_POINT "ps_main"

#define VERTEX_SHADER_VERSION "vs_5_0"
#define PIXEL_SHADER_VERSION "ps_5_0"

// Index buffer

struct d3d11_index_buffer{
	struct d3d11_handle Handle;
	u32                 Revision;
	ID3D11Buffer*       Buffer;
	UINT                Size;
	DXGI_FORMAT         IndexFormat;
};

// Vertex buffer

struct d3d11_vertex_buffer{
	struct d3d11_handle Handle;
	u32                 Revision;
	ID3D11Buffer*       Buffer;
	UINT                Size;
	UINT                Stride;
};

// Input layout

struct d3d11_input_layout{
	struct d3d11_handle Handle;
	ID3D11InputLayout*  Layout;
};

// D3D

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
struct d3d11{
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

	struct d3d11_index_buffer        IndexBuffers[MAX_CACHED_INDEX_BUFFERS];
	u32                              FreeIndexBuffers[MAX_CACHED_INDEX_BUFFERS];
	u32                              FirstFreeIndexBuffer;
	u32                              NextFreeIndexBuffer;

	struct d3d11_vertex_buffer       VertexBuffers[MAX_CACHED_VERTEX_BUFFERS];
	u32                              FreeVertexBuffers[MAX_CACHED_VERTEX_BUFFERS];
	u32                              FirstFreeVertexBuffer;
	u32                              NextFreeVertexBuffer;

	struct d3d11_input_layout        InputLayouts[MAX_CACHED_INPUT_LAYOUTS];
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

static void FreeCachedIndexBuffer(struct d3d11* D3D11, struct d3d11_index_buffer* IndexBuffer){
	ASSERT(D3D11->FirstFreeIndexBuffer > 0);

	// Free D3D index buffer
	ID3D11Buffer_Release(IndexBuffer->Buffer);
	// Add id to free list
	D3D11->FreeIndexBuffers[--D3D11->FirstFreeIndexBuffer] = IndexBuffer->Handle.Id;

	struct d3d11_handle Handle = IndexBuffer->Handle;

	// Invalidate handle by incrementing the revision
	IncrementHandleRevision(&Handle);
	// Zero everything except handle
	memset(IndexBuffer, 0, sizeof(struct d3d11_index_buffer));
	IndexBuffer->Handle = Handle;
}

static struct d3d11_index_buffer* GetCachedIndexBuffer(struct d3d11* D3D11, struct index_buffer* IndexBuffer){
	struct d3d11_handle* Handle = D3D_HANDLE(IndexBuffer->Handle);
	struct d3d11_index_buffer* D3DIndexBuffer = &D3D11->IndexBuffers[Handle->Id];

	if(D3DIndexBuffer->Handle.Revision != Handle->Revision || D3DIndexBuffer->Revision != IndexBuffer->Revision){
		if(D3DIndexBuffer->Handle.Revision != Handle->Revision){ // The existing handle is not valid, so get a new vertex buffer
			if(D3D11->FirstFreeIndexBuffer == MAX_CACHED_INDEX_BUFFERS){
				if(D3D11->NextFreeIndexBuffer >= MAX_CACHED_INDEX_BUFFERS)
					D3D11->NextFreeIndexBuffer = 0;

				FreeCachedIndexBuffer(D3D11, &D3D11->IndexBuffers[D3D11->NextFreeIndexBuffer++]);
			}

			ASSERT(D3D11->FirstFreeVertexBuffer < MAX_CACHED_INDEX_BUFFERS);

			D3DIndexBuffer = &D3D11->IndexBuffers[D3D11->FreeIndexBuffers[D3D11->FirstFreeIndexBuffer++]];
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

			HRESULT Hr = ID3D11Device_CreateBuffer(D3D11->Device, &Desc, NULL, &D3DIndexBuffer->Buffer);
			ASSERT_HR(Hr);
		}

		// Upload index data

		D3D11_MAPPED_SUBRESOURCE MappedResource;

		ID3D11DeviceContext_Map(D3D11->Context, (ID3D11Resource*)D3DIndexBuffer->Buffer, 0, D3D11_MAP_WRITE_DISCARD, 0, &MappedResource);
		IndexBuffer->GetData(IndexBuffer, MappedResource.pData);
		ID3D11DeviceContext_Unmap(D3D11->Context, (ID3D11Resource*)D3DIndexBuffer->Buffer, 0);

		D3DIndexBuffer->Size = IndexBuffer->Size;
		D3DIndexBuffer->Revision = IndexBuffer->Revision;

		switch(IndexBuffer->Type){
		case IndexBuffer_U16:
			D3DIndexBuffer->IndexFormat = DXGI_FORMAT_R16_UINT;
			break;
		case IndexBuffer_U32:
			D3DIndexBuffer->IndexFormat = DXGI_FORMAT_R32_UINT;
			break;
		default:
			ASSERT(!"Invalid index buffer type");
		};

	}

	return D3DIndexBuffer;
}

/*
 * Vertex buffer implementation
 */

static void FreeCachedVertexBuffer(struct d3d11* D3D11, struct d3d11_vertex_buffer* VertexBuffer){
	ASSERT(D3D11->FirstFreeVertexBuffer > 0);

	// Free D3D vertex buffer
	ID3D11Buffer_Release(VertexBuffer->Buffer);
	// Add id to free list
	D3D11->FreeVertexBuffers[--D3D11->FirstFreeVertexBuffer] = VertexBuffer->Handle.Id;

	struct d3d11_handle Handle = VertexBuffer->Handle;

	// Invalidate handle by incrementing the revision
	IncrementHandleRevision(&Handle);
	// Zero everything except handle
	memset(VertexBuffer, 0, sizeof(struct d3d11_vertex_buffer));
	VertexBuffer->Handle = Handle;
}

static struct d3d11_vertex_buffer* GetCachedVertexBuffer(struct d3d11* D3D11, struct vertex_buffer* VertexBuffer){
	struct d3d11_handle* Handle = D3D_HANDLE(VertexBuffer->Handle);
	struct d3d11_vertex_buffer* D3DVertexBuffer = &D3D11->VertexBuffers[Handle->Id];

	if(D3DVertexBuffer->Handle.Revision != Handle->Revision || D3DVertexBuffer->Revision != VertexBuffer->Revision){
		if(D3DVertexBuffer->Handle.Revision != Handle->Revision){ // The existing handle is not valid, so get a new vertex buffer
			if(D3D11->FirstFreeVertexBuffer == MAX_CACHED_VERTEX_BUFFERS){
				if(D3D11->NextFreeVertexBuffer >= MAX_CACHED_VERTEX_BUFFERS)
					D3D11->NextFreeVertexBuffer = 0;

				FreeCachedVertexBuffer(D3D11, &D3D11->VertexBuffers[D3D11->NextFreeVertexBuffer++]);
			}

			ASSERT(D3D11->FirstFreeVertexBuffer < MAX_CACHED_VERTEX_BUFFERS);

			D3DVertexBuffer = &D3D11->VertexBuffers[D3D11->FreeVertexBuffers[D3D11->FirstFreeVertexBuffer++]];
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

			HRESULT Hr = ID3D11Device_CreateBuffer(D3D11->Device, &Desc, NULL, &D3DVertexBuffer->Buffer);
			ASSERT_HR(Hr);
		}

		// Upload vertex data

		D3D11_MAPPED_SUBRESOURCE MappedResource;

		ID3D11DeviceContext_Map(D3D11->Context, (ID3D11Resource*)D3DVertexBuffer->Buffer, 0, D3D11_MAP_WRITE_DISCARD, 0, &MappedResource);
		VertexBuffer->GetData(VertexBuffer, MappedResource.pData);
		ID3D11DeviceContext_Unmap(D3D11->Context, (ID3D11Resource*)D3DVertexBuffer->Buffer, 0);

		D3DVertexBuffer->Size = VertexBuffer->Size;
		D3DVertexBuffer->Stride = VertexBuffer->Stride;
		D3DVertexBuffer->Revision = VertexBuffer->Revision;
	}

	return D3DVertexBuffer;
}

/*
 * Input layout implementation
 */

static void FreeCachedInputLayout(struct d3d11* D3D11, struct d3d11_input_layout* InputLayout){
	ASSERT(D3D11->FirstFreeInputLayout > 0);

	// Free D3D input layout
	ID3D11InputLayout_Release(InputLayout->Layout);
	// Add id to free list
	D3D11->FreeInputLayouts[--D3D11->FirstFreeInputLayout] = InputLayout->Handle.Id;

	struct d3d11_handle Handle = InputLayout->Handle;

	// Invalidate handle by incrementing the revision
	IncrementHandleRevision(&Handle);
	// Zero everything except handle
	memset(InputLayout, 0, sizeof(struct d3d11_input_layout));
	InputLayout->Handle = Handle;
}

static struct d3d11_input_layout* GetCachedInputLayout(struct d3d11* D3D11, struct vertex_buffer_desc* VertexBufferDesc){
	struct d3d11_handle* Handle = D3D_HANDLE(VertexBufferDesc->Handle);
	struct d3d11_input_layout* InputLayout = &D3D11->InputLayouts[Handle->Id];

	ASSERT(VertexBufferDesc->BufferCount <= MAX_VERTEX_BUFFERS);
	ASSERT(VertexBufferDesc->ComponentCount <= MAX_VERTEX_COMPONENTS);
	ASSERT(VertexBufferDesc->ComponentCount > 0);

	if(InputLayout->Handle.Revision != Handle->Revision){
		if(D3D11->FirstFreeInputLayout == MAX_CACHED_INPUT_LAYOUTS){
			if(D3D11->NextFreeInputLayout >= MAX_CACHED_INPUT_LAYOUTS)
				D3D11->NextFreeInputLayout = 0;

			FreeCachedInputLayout(D3D11, &D3D11->InputLayouts[D3D11->NextFreeInputLayout++]);
		}

		ASSERT(D3D11->FirstFreeInputLayout < MAX_CACHED_INPUT_LAYOUTS);

		InputLayout = &D3D11->InputLayouts[D3D11->FreeInputLayouts[D3D11->FirstFreeInputLayout++]];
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

			char NumberBufferData[22];
			struct string_buffer NumberBuffer = MakeStringBuffer(NumberBufferData, sizeof(NumberBufferData));

			ShaderText.Length += PushString(&Arena, TypeName).Length;
			ShaderText.Length += PushString(&Arena, STR_LIT(" var")).Length;
			ShaderText.Length += PushString(&Arena, U64ToString(i, &NumberBuffer)).Length;
			ShaderText.Length += PushString(&Arena, STR_LIT(":")).Length;
			ShaderText.Length += PushString(&Arena, SemanticName).Length;
			NumberBuffer.Used = 0;
			ShaderText.Length += PushString(&Arena, U64ToString(SemanticIndex, &NumberBuffer)).Length;
			ShaderText.Length += PushString(&Arena, STR_LIT(";")).Length;
		}

		ShaderText.Length += PushString(&Arena, STR_LIT("};void vs_main(VS_INPUT input){}")).Length;

		ID3DBlob* Error;
		ID3DBlob* VBlob;

		HRESULT Hr = D3D11->D3DCompile(ShaderText.Data, ShaderText.Length, NULL, NULL, NULL, "vs_main", VERTEX_SHADER_VERSION, 0, 0, &VBlob, &Error);

		if(FAILED(Hr))
			D3D11->Platform->UserMessage(PlatformUserMessage_FatalError, C_STR(ID3D10Blob_GetBufferPointer(Error)));

		if(Error)
			ID3D10Blob_Release(Error);

		ID3D11VertexShader* DummyVShader;

		Hr = ID3D11Device_CreateVertexShader(D3D11->Device,
		                                     ID3D10Blob_GetBufferPointer(VBlob),
		                                     ID3D10Blob_GetBufferSize(VBlob),
		                                     NULL,
		                                     &DummyVShader);
		ASSERT_HR(Hr);

		Hr = ID3D11Device_CreateInputLayout(D3D11->Device,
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

/*
 * D3D compiler dll loader
 */

static HMODULE LoadD3DCompilerDll(const wchar_t* DllName){
	HMODULE Handle = LoadLibraryW(DllName);

	if(!Handle){
		wchar_t Buffer[MAX_PATH];
		DWORD PathLen = GetModuleFileNameW(DllInstance ? DllInstance : GetModuleHandleW(NULL), Buffer, ARRAY_COUNT(Buffer));
		DWORD NameLen = 0;

		for(const wchar_t* P = DllName; *P; ++P)
			++NameLen;

		if(PathLen + NameLen + 2 < ARRAY_COUNT(Buffer)){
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

static RENDERER_STARTUP(D3D11Startup){
	ASSERT(ALIGNOF(struct d3d11_handle) == ALIGNOF(render_handle)); // Can't be a static assert because the ALIGNOF macro is not constexpr
	ASSERT(!Renderer->Data); // Already initialized

	if(!PlatformWindow)
		return false;

	struct d3d11* D3D11 = Platform->ReserveMemory(sizeof(struct d3d11));

	if(!D3D11)
		return false;

	Platform->CommitMemory(D3D11, sizeof(struct d3d11));

	D3D11->Platform = Platform;
	D3D11->Window = PlatformWindow;
	Renderer->Data = D3D11;

	// Initialize resource handles

	D3D11->IndexBuffers[0].Handle.Revision = U32_MAX; // Set initial revision to U32_MAX to invalidate all zero handles

	for(u32 i = 0; i < MAX_CACHED_INDEX_BUFFERS; ++i){
		D3D11->IndexBuffers[i].Handle.Id = i;
		D3D11->FreeIndexBuffers[i] = i;
	}

	D3D11->VertexBuffers[0].Handle.Revision = U32_MAX; // Set initial revision to U32_MAX to invalidate all zero handles

	for(u32 i = 0; i < MAX_CACHED_VERTEX_BUFFERS; ++i){
		D3D11->VertexBuffers[i].Handle.Id = i;
		D3D11->FreeVertexBuffers[i] = i;
	}

	D3D11->InputLayouts[0].Handle.Revision = U32_MAX; // Set initial revision to U32_MAX to invalidate all zero handles

	for(u32 i = 0; i < MAX_CACHED_INPUT_LAYOUTS; ++i){
		D3D11->InputLayouts[i].Handle.Id = i;
		D3D11->FreeInputLayouts[i] = i;
	}

	// Load required functions from user32

	HMODULE User32 = GetModuleHandleW(L"user32.dll"); // User32 must always be loaded at this point

	if(!User32){
		D3D11->Platform->UserMessage(PlatformUserMessage_FatalError, STR_LIT("user32.dll not loaded"));
		goto error_cleanup;
	}

#define WIN32_FUNC(name, ret, args) \
	D3D11->name = (ret(WINAPI*)args)GetProcAddress(User32, STRINGIFY(name)); \
	if(!D3D11->name){ \
		D3D11->Platform->UserMessage(PlatformUserMessage_FatalError, STR_LIT("Unable to load required procedures from user32.dll")); \
		goto error_cleanup; \
	}
	USER32_FUNCS
#undef WIN32_FUNC

	// Initialize UUIDs

	D3D11->IID_IDXGIFactory = (GUID){0x7b7166ec, 0x21c7, 0x44ae, {0xb2, 0x1a, 0xc9, 0xae, 0x32, 0x1a, 0xe3, 0x69}};
	D3D11->IID_ID3D11InfoQueue = (GUID){0x6543dbb6, 0x1b48, 0x42f5, {0xab, 0x82, 0xe9, 0x7e, 0xc7, 0x43, 0x26, 0xf6}};
	D3D11->IID_ID3D11Debug = (GUID){0x79cf2233, 0x7536, 0x4948, {0x9d, 0x36, 0x1e, 0x46, 0x92, 0xdc, 0x57, 0x60}};
	D3D11->IID_ID3D11Texture2D = (GUID){0x6f15aaf2, 0xd208, 0x4e89, {0x9a, 0xb4, 0x48, 0x95, 0x35, 0xd3, 0x4f, 0x9c}};

	// Load d3d11.dll

	D3D11->D3D11Dll = LoadLibraryW(L"d3d11.dll");

	if(!D3D11->D3D11Dll){
		D3D11->Platform->UserMessage(PlatformUserMessage_Error, STR_LIT("Unable to load d3d11.dll"));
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

	create_device_and_swap_chain D3D11CreateDeviceAndSwapChain = (create_device_and_swap_chain)GetProcAddress(D3D11->D3D11Dll, "D3D11CreateDeviceAndSwapChain");

	if(!D3D11CreateDeviceAndSwapChain){
		D3D11->Platform->UserMessage(PlatformUserMessage_Error, STR_LIT("Procedure D3DCreateDeviceAndSwapChain not found in d3d11.dll"));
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
	                                   ARRAY_COUNT(FeatureLevels),
	                                   D3D11_SDK_VERSION,
	                                   &SwapChainDesc,
	                                   &D3D11->SwapChain,
	                                   &D3D11->Device,
	                                   NULL,
	                                   &D3D11->Context);

	if(FAILED(Hr)){
		Platform->UserMessage(PlatformUserMessage_Error, STR_LIT("Failed to create D3D11 Device and swap chain"));
		goto error_cleanup;
	}


#if DEBUG
	// Enable debug break on API errors

	ID3D11InfoQueue* Info;

	Hr = ID3D11Device_QueryInterface(D3D11->Device, &D3D11->IID_ID3D11InfoQueue, (void**)&Info);
	ASSERT_HR(Hr);
	Hr = ID3D11InfoQueue_SetBreakOnSeverity(Info, D3D11_MESSAGE_SEVERITY_CORRUPTION, TRUE);
	ASSERT_HR(Hr);
	Hr = ID3D11InfoQueue_SetBreakOnSeverity(Info, D3D11_MESSAGE_SEVERITY_ERROR, TRUE);
	ASSERT_HR(Hr);

	ID3D11InfoQueue_Release(Info);
#endif

	// Disable Alt+Enter

	IDXGIFactory* Factory;

	Hr = IDXGISwapChain_GetParent(D3D11->SwapChain, &D3D11->IID_IDXGIFactory, (void**)&Factory);
	ASSERT_HR(Hr);
	Hr = IDXGIFactory_MakeWindowAssociation(Factory, PlatformWindow, DXGI_MWA_NO_ALT_ENTER);
	ASSERT_HR(Hr);

	IDXGIFactory_Release(Factory);

	// Create default rasterizer state

	D3D11_RASTERIZER_DESC RasterizerDesc = {
		.FillMode = D3D11_FILL_SOLID,
		.CullMode = D3D11_CULL_NONE,
	};

	Hr = ID3D11Device_CreateRasterizerState(D3D11->Device, &RasterizerDesc, &D3D11->RasterizerState);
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

	Hr = ID3D11Device_CreateBlendState(D3D11->Device, &BlendDesc, &D3D11->BlendState);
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

	Hr = ID3D11Device_CreateDepthStencilState(D3D11->Device, &DepthStencilDesc, &D3D11->DepthStencilState);
	ASSERT_HR(Hr);

	// Load shader compiler dll

	D3D11->D3DCompilerDll = LoadD3DCompilerDll(L"D3DCompiler_47.dll");

	if(!D3D11->D3DCompilerDll)
		D3D11->D3DCompilerDll = LoadD3DCompilerDll(L"D3DCompiler_43.dll");

	if(!D3D11->D3DCompilerDll){
		D3D11->Platform->UserMessage(PlatformUserMessage_Error, STR_LIT("Unable to load supported d3dcompiler.dll"));
		goto error_cleanup;
	}

	D3D11->D3DCompile = (d3d_compile)GetProcAddress(D3D11->D3DCompilerDll, "D3DCompile");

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
	Hr = D3D11->D3DCompile(hlsl, sizeof(hlsl), NULL, NULL, NULL, VERTEX_SHADER_ENTRY_POINT, VERTEX_SHADER_VERSION, 0, 0, &VBlob, &Error);

	if(FAILED(Hr)){
		ID3D10Blob_Release(VBlob);
		D3D11->Platform->UserMessage(PlatformUserMessage_Error, C_STR(ID3D10Blob_GetBufferPointer(Error)));
		goto error_cleanup;
	}

	ID3DBlob* PBlob;

	Hr = D3D11->D3DCompile(hlsl, sizeof(hlsl), NULL, NULL, NULL, PIXEL_SHADER_ENTRY_POINT, PIXEL_SHADER_VERSION, 0, 0, &PBlob, &Error);

	if(FAILED(Hr)){
		ID3D10Blob_Release(PBlob);
		D3D11->Platform->UserMessage(PlatformUserMessage_FatalError, C_STR(ID3D10Blob_GetBufferPointer(Error)));
		goto error_cleanup;
	}

	Hr = ID3D11Device_CreateVertexShader(D3D11->Device, ID3D10Blob_GetBufferPointer(VBlob), ID3D10Blob_GetBufferSize(VBlob), NULL, &D3D11->VShader);
	ASSERT_HR(Hr);

	Hr = ID3D11Device_CreatePixelShader(D3D11->Device, ID3D10Blob_GetBufferPointer(PBlob), ID3D10Blob_GetBufferSize(PBlob), NULL, &D3D11->PShader);
	ASSERT_HR(Hr);

	ID3D10Blob_Release(VBlob);
	ID3D10Blob_Release(PBlob);

	return true;

error_cleanup:
	Renderer->Impl.Shutdown(Renderer);

	return false;
}

static RENDERER_SHUTDOWN(D3D11Shutdown){
	struct d3d11* D3D11 = Renderer->Data;

	Renderer->Impl.FlushResources(Renderer);

#if 1
	if(D3D11->VShader)
		ID3D11VertexShader_Release(D3D11->VShader);

	if(D3D11->PShader)
		ID3D11PixelShader_Release(D3D11->PShader);

	if(D3D11->BlendState)
		ID3D11BlendState_Release(D3D11->BlendState);

	if(D3D11->DepthStencilState)
		ID3D11DepthStencilState_Release(D3D11->DepthStencilState);

	if(D3D11->RasterizerState)
		ID3D11RasterizerState_Release(D3D11->RasterizerState);
#endif

	if(D3D11->RenderTargetView)
		ID3D11RenderTargetView_Release(D3D11->RenderTargetView);

	if(D3D11->DepthStencilView)
		ID3D11DepthStencilView_Release(D3D11->DepthStencilView);

	if(D3D11->SwapChain){
		Renderer->Impl.SetFullscreenMode(Renderer, Fullscreen_None);
		IDXGISwapChain_Release(D3D11->SwapChain);
	}

	if(D3D11->Context){
#if DEBUG
		// Clear and flush context to remove objects with Refcount and Intref == 0 from debug output
		ID3D11DeviceContext_ClearState(D3D11->Context);
		ID3D11DeviceContext_Flush(D3D11->Context);
#endif
		ID3D11DeviceContext_Release(D3D11->Context);
	}

	if(D3D11->Device){
#if DEBUG
		ID3D11Debug* DebugDevice;
		HRESULT Hr;

		Hr = ID3D11Device_QueryInterface(D3D11->Device, &D3D11->IID_ID3D11Debug, (void**)&DebugDevice);
		ASSERT_HR(Hr);
		Hr = ID3D11Debug_ReportLiveDeviceObjects(DebugDevice, D3D11_RLDO_DETAIL);
		ASSERT_HR(Hr);

		ID3D11Debug_Release(DebugDevice);
#endif

		ID3D11Device_Release(D3D11->Device);
	}

	if(D3D11->D3DCompilerDll)
		FreeLibrary(D3D11->D3DCompilerDll);

	if(D3D11->D3D11Dll)
		FreeLibrary(D3D11->D3D11Dll);

	D3D11->Platform->FreeMemory(D3D11, sizeof(struct d3d11));

	Renderer->Data = NULL;
}

static RENDERER_BEGIN_FRAME(D3D11BeginFrame){
	struct d3d11* D3D11 = Renderer->Data;

	// Skip rendering if window is minimized
	if(D3D11->IsIconic(D3D11->Window))
		return false;

	RECT Rect;
	LONG Width;
	LONG Height;

	D3D11->GetClientRect(D3D11->Window, &Rect);

	Width = Rect.right - Rect.left;
	Height = Rect.bottom - Rect.top;

	if(Width == 0 || Height == 0)
		return false;

	if(!D3D11->RenderTargetView || Width != D3D11->Width || Height != D3D11->Height){
		if(D3D11->RenderTargetView){
			ID3D11DeviceContext_ClearState(D3D11->Context);
			ID3D11RenderTargetView_Release(D3D11->RenderTargetView);
			ID3D11DepthStencilView_Release(D3D11->DepthStencilView);
			D3D11->RenderTargetView = NULL;
			D3D11->DepthStencilView = NULL;
		}

		HRESULT Hr;

		Hr = IDXGISwapChain_ResizeBuffers(D3D11->SwapChain, 0, Width, Height, DXGI_FORMAT_UNKNOWN, 0);

		if(Hr == DXGI_ERROR_DEVICE_REMOVED || Hr == DXGI_ERROR_DEVICE_RESET){
			HandleD3D11DeviceLost(Renderer);

			return false;
		}

		if(FAILED(Hr))
			D3D11->Platform->UserMessage(PlatformUserMessage_FatalError, STR_LIT("D3D11: Failed to resize swap chain"));

		// Create render target view

		D3D11_RENDER_TARGET_VIEW_DESC RenderTargetViewDesc = {
			.Format = DXGI_FORMAT_R8G8B8A8_UNORM,
			.ViewDimension = D3D11_RTV_DIMENSION_TEXTURE2D
		};

		ID3D11Texture2D* Backbuffer;

		Hr = IDXGISwapChain_GetBuffer(D3D11->SwapChain, 0, &D3D11->IID_ID3D11Texture2D, (void**)&Backbuffer);
		ASSERT_HR(Hr);
		Hr = ID3D11Device_CreateRenderTargetView(D3D11->Device, (ID3D11Resource*)Backbuffer, &RenderTargetViewDesc, &D3D11->RenderTargetView);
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

		Hr = ID3D11Device_CreateTexture2D(D3D11->Device, &DepthDesc, NULL, &DepthStencil);
		ASSERT_HR(Hr);
		Hr = ID3D11Device_CreateDepthStencilView(D3D11->Device, (ID3D11Resource*)DepthStencil, NULL, &D3D11->DepthStencilView);
		ASSERT_HR(Hr);

		ID3D11Texture2D_Release(DepthStencil);

		D3D11->Width = Width;
		D3D11->Height = Height;
	}

	if(D3D11->RenderTargetView)
		ID3D11DeviceContext_OMSetRenderTargets(D3D11->Context, 1, &D3D11->RenderTargetView, D3D11->DepthStencilView);

	D3D11_VIEWPORT Viewport = {0};

	Viewport.Width = Width;
	Viewport.Height = Height;
	Viewport.MaxDepth = 1.0f;

	ID3D11DeviceContext_RSSetState(D3D11->Context, D3D11->RasterizerState);
	ID3D11DeviceContext_OMSetDepthStencilState(D3D11->Context, D3D11->DepthStencilState, 0);
	ID3D11DeviceContext_OMSetBlendState(D3D11->Context, D3D11->BlendState, NULL, 0xFFFFFFFF);
	ID3D11DeviceContext_RSSetViewports(D3D11->Context, 1, &Viewport);

	ID3D11DeviceContext_VSSetShader(D3D11->Context, D3D11->VShader, NULL, 0);
	ID3D11DeviceContext_PSSetShader(D3D11->Context, D3D11->PShader, NULL, 0);

	return true;
}

static RENDERER_END_FRAME(D3D11EndFrame){
	UNUSED(Renderer);
}

static RENDERER_PRESENT(D3D11Present){
	HRESULT Hr = IDXGISwapChain_Present(((struct d3d11*)Renderer->Data)->SwapChain, 1, 0);

	if(Hr == DXGI_ERROR_DEVICE_REMOVED || Hr == DXGI_ERROR_DEVICE_RESET)
		HandleD3D11DeviceLost(Renderer);
}

static RENDERER_GET_FULLSCREEN_MODE(D3D11GetFullscreenMode){
	return ((struct d3d11*)Renderer->Data)->FullscreenMode;
}

static RENDERER_SET_FULLSCREEN_MODE(D3D11SetFullscreenMode){
	struct d3d11*   D3D11 = Renderer->Data;
	fullscreen_mode CurrentMode = D3D11->FullscreenMode;

	if(Mode == CurrentMode)
		return;

	BOOL WindowIsMaximized = D3D11->IsZoomed(D3D11->Window);

	// Backup current window size and position if the window is not in fullscreen and not maximized
	if(!WindowIsMaximized && CurrentMode == Fullscreen_None){
		RECT Rect;

		D3D11->GetWindowRect(D3D11->Window, &Rect);

		D3D11->WindowXPos = Rect.left;
		D3D11->WindowYPos = Rect.top;
		D3D11->WindowWidth = Rect.right - Rect.left;
		D3D11->WindowHeight = Rect.bottom - Rect.top;
	}

	if(Mode == Fullscreen_None){
		if(CurrentMode == Fullscreen_Borderless){
			D3D11->SetWindowLongPtrW(D3D11->Window, GWL_STYLE, WS_VISIBLE | WS_OVERLAPPEDWINDOW);
			D3D11->SetWindowPos(D3D11->Window,
			             NULL,
			             D3D11->WindowXPos,
			             D3D11->WindowYPos,
			             D3D11->WindowWidth,
			             D3D11->WindowHeight,
			             SWP_FRAMECHANGED);

			D3D11->FullscreenMode = Mode;

			if(D3D11->WindowIsMaximized)
				D3D11->ShowWindow(D3D11->Window, SW_SHOWMAXIMIZED);
		}else if(CurrentMode == Fullscreen_Exclusive){
			if(SUCCEEDED(IDXGISwapChain_SetFullscreenState(D3D11->SwapChain, FALSE, NULL)))
				D3D11->FullscreenMode = Mode;
		}
	}else if(Mode == Fullscreen_Borderless){
		D3D11->WindowIsMaximized = !!WindowIsMaximized;
		D3D11->SetWindowLongPtrW(D3D11->Window, GWL_STYLE, WS_VISIBLE | WS_POPUP);
		D3D11->SetWindowPos(D3D11->Window, NULL, 0, 0, D3D11->GetSystemMetrics(SM_CXSCREEN), D3D11->GetSystemMetrics(SM_CYSCREEN), SWP_FRAMECHANGED);
		D3D11->FullscreenMode = Mode;
	}else if(Mode == Fullscreen_Exclusive){
		if(SUCCEEDED(IDXGISwapChain_SetFullscreenState(D3D11->SwapChain, TRUE, NULL)))
			D3D11->FullscreenMode = Mode;
	}
}

static RENDERER_RESOLUTION(D3D11Resolution){
	struct d3d11* D3D11 = Renderer->Data;

	*Width = D3D11->Width;
	*Height = D3D11->Height;
}

static RENDERER_FLUSH_RESOURCES(D3D11FlushResources){
	struct d3d11* D3D11 = Renderer->Data;

	for(u32 i = 0; i < MAX_CACHED_INDEX_BUFFERS; ++i){
		if(D3D11->IndexBuffers[i].Buffer)
			FreeCachedIndexBuffer(D3D11, &D3D11->IndexBuffers[i]);
	}

	for(u32 i = 0; i < MAX_CACHED_VERTEX_BUFFERS; ++i){
		if(D3D11->VertexBuffers[i].Buffer)
			FreeCachedVertexBuffer(D3D11, &D3D11->VertexBuffers[i]);
	}

	for(u32 i = 0; i < MAX_CACHED_INPUT_LAYOUTS; ++i){
		if(D3D11->InputLayouts[i].Layout)
			FreeCachedInputLayout(D3D11, &D3D11->InputLayouts[i]);
	}
}

static RENDERER_CLEAR(D3D11Clear){
	struct d3d11* D3D11 = Renderer->Data;

	if(ClearColor){
		FLOAT RGBA[4];

		RGBA[0] = Color.R / 255.0f;
		RGBA[1] = Color.G / 255.0f;
		RGBA[2] = Color.B / 255.0f;
		RGBA[3] = Color.A / 255.0f;

		ID3D11DeviceContext_ClearRenderTargetView(D3D11->Context, D3D11->RenderTargetView, RGBA);
	}

	UINT ClearFlags = 0;

	if(ClearDepth)
		ClearFlags |= D3D11_CLEAR_DEPTH;

	if(ClearStencil)
		ClearFlags |= D3D11_CLEAR_STENCIL;

	if(ClearFlags != 0)
		ID3D11DeviceContext_ClearDepthStencilView(D3D11->Context, D3D11->DepthStencilView, ClearFlags, Depth, Stencil);
}

static RENDERER_SET_INDEX_BUFFER(D3D11SetIndexBuffer){
	struct d3d11*              D3D11 = Renderer->Data;
	struct d3d11_index_buffer* D3DBuffer = GetCachedIndexBuffer(D3D11, IndexBuffer);

	ID3D11DeviceContext_IASetIndexBuffer(D3D11->Context, D3DBuffer->Buffer, D3DBuffer->IndexFormat, 0);
}

static RENDERER_SET_VERTEX_BUFFERS(D3D11SetVertexBuffers){
	ASSERT(Desc->BufferCount <= MAX_VERTEX_BUFFERS);

	struct d3d11* D3D11 = Renderer->Data;
	ID3D11Buffer* D3DBuffers[MAX_VERTEX_BUFFERS];
	UINT          Strides[MAX_VERTEX_BUFFERS];
	UINT          Offsets[MAX_VERTEX_BUFFERS] = {0}; // Unused

	for(u32 i = 0; i < Desc->BufferCount; ++i){
		struct d3d11_vertex_buffer* D3DVertexBuffer = GetCachedVertexBuffer(D3D11, VertexBuffers[i]);

		D3DBuffers[i] = D3DVertexBuffer->Buffer;
		Strides[i] = D3DVertexBuffer->Stride;
	}

	ID3D11DeviceContext_IASetVertexBuffers(D3D11->Context, 0, Desc->BufferCount, D3DBuffers, Strides, Offsets);
	ID3D11DeviceContext_IASetInputLayout(D3D11->Context, GetCachedInputLayout(D3D11, Desc)->Layout);
}

INLINE D3D11_PRIMITIVE_TOPOLOGY GetD3D11Primitive(render_primitive Primitive){
	switch(Primitive){
	case Render_Points:
		return D3D11_PRIMITIVE_TOPOLOGY_POINTLIST;
	case Render_Lines:
		return D3D11_PRIMITIVE_TOPOLOGY_LINELIST;
	case Render_LineStrip:
		return D3D11_PRIMITIVE_TOPOLOGY_LINESTRIP;
	case Render_Triangles:
		return D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST;
	case Render_TriangleStrip:
		return D3D11_PRIMITIVE_TOPOLOGY_TRIANGLESTRIP;
	default:
		ASSERT(!"Invalid render primitive");
		return D3D11_PRIMITIVE_TOPOLOGY_UNDEFINED;
	}
}

static RENDERER_DRAW(D3D11Draw){
	struct d3d11* D3D11 = Renderer->Data;

	ID3D11DeviceContext_IASetPrimitiveTopology(D3D11->Context, GetD3D11Primitive(Primitive));
	ID3D11DeviceContext_Draw(D3D11->Context, VertexCount, 0);
}

static RENDERER_DRAW_INDEXED(D3D11DrawIndexed){
	struct d3d11* D3D11 = Renderer->Data;

	ID3D11DeviceContext_IASetPrimitiveTopology(D3D11->Context, GetD3D11Primitive(Primitive));
	ID3D11DeviceContext_DrawIndexed(D3D11->Context, IndexCount, 0, 0);
}

EXPORT INITIALIZE_RENDER_INTERFACE(InitializeRenderInterface){
	Interface->Startup           = D3D11Startup;
	Interface->Shutdown          = D3D11Shutdown;
	Interface->BeginFrame        = D3D11BeginFrame;
	Interface->EndFrame          = D3D11EndFrame;
	Interface->Present           = D3D11Present;
	Interface->FullscreenMode    = D3D11GetFullscreenMode;
	Interface->SetFullscreenMode = D3D11SetFullscreenMode;
	Interface->Resolution        = D3D11Resolution;
	Interface->FlushResources    = D3D11FlushResources;
	Interface->Clear             = D3D11Clear;
	Interface->SetIndexBuffer    = D3D11SetIndexBuffer;
	Interface->SetVertexBuffers  = D3D11SetVertexBuffers;
	Interface->Draw              = D3D11Draw;
	Interface->DrawIndexed       = D3D11DrawIndexed;
}

static void HandleD3D11DeviceLost(struct renderer_data* Renderer){
	struct d3d11*                    D3D11 = Renderer->Data;
	const struct platform_interface* Platform = D3D11->Platform;
	HWND                             Window = D3D11->Window;

	D3D11Shutdown(Renderer);
	InitializeRenderInterface(&Renderer->Impl);

	if(!D3D11Startup(Renderer, Window, Platform))
		Platform->UserMessage(PlatformUserMessage_FatalError, STR_LIT("D3D11: Device lost"));
}

#ifndef STATIC_BUILD
#include "../memory.c"
#include "../string.c"
#ifdef NO_CRT
#define USER_DLLMAIN
#include "../crt.c"
#endif

#endif
