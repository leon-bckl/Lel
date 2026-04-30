#include "lel/platform.h"
#include "lel/memory.h"
#include "lel/render.h"
#include "lel/string.h"

BEGIN_IGNORE_WARNINGS
#define COBJMACROS
#include <d3d11.h> // TODO: Create minimal self-contained header
#include <d3dcompiler.h>
END_IGNORE_WARNINGS

#ifndef STATIC_BUILD
static HINSTANCE dllInstance = NULL;

int STDCALL DllMain(void* hDllHandle, DWORD dwReason, void* lpReserved)
{
	UNUSED(dwReason);
	UNUSED(lpReserved);
	dllInstance = hDllHandle;

	return true;
}
#endif

typedef struct ALIGN_TYPE(8) D3D11Handle
{
	u32 id;
	u32 revision;
} D3D11Handle;

STATIC_ASSERT(sizeof(D3D11Handle) == sizeof(RenderHandle), D3D11HandleSize);

#define D3D_HANDLE(renderHandle) ((D3D11Handle*)&(renderHandle))
#define RENDER_HANDLE(d3dHandle) (*(RenderHandle*)&(d3dHandle))

static void IncrementHandleRevision(D3D11Handle* handle)
{
	++handle->revision;

	if(handle->revision == 0) // Revision must not be zero since that is the default value for invalid handles
		++handle->revision;
}

#define VERTEX_SHADER_ENTRY_POINT "vs_main"
#define PIXEL_SHADER_ENTRY_POINT "ps_main"

#define VERTEX_SHADER_VERSION "vs_5_0"
#define PIXEL_SHADER_VERSION "ps_5_0"

// Index buffer

typedef struct D3D11IndexBuffer{
	D3D11Handle   handle;
	u32           revision;
	ID3D11Buffer* buffer;
	UINT          size;
	DXGI_FORMAT   indexFormat;
} D3D11IndexBuffer;

// Vertex buffer

typedef struct D3D11VertexBuffer{
	D3D11Handle   handle;
	u32           revision;
	ID3D11Buffer* buffer;
	UINT          size;
	UINT          stride;
} D3D11VertexBuffer;

// Input layout

typedef struct D3D11InputLayout{
	D3D11Handle       handle;
	ID3D11InputLayout* layout;
} D3D11InputLayout;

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

#define MAX_CACHED_INDEX_BUFFERS  256
#define MAX_CACHED_VERTEX_BUFFERS 256
#define MAX_CACHED_INPUT_LAYOUTS  32

typedef HRESULT(WINAPI*D3DCompileFn)(const void*,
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

typedef struct D3D11Renderer{
	PlatformInterface*         platform;
	HWND                       window;
	int                        width;
	int                        height;
	int                        windowXPos;
	int                        windowYPos;
	int                        windowWidth;
	int                        windowHeight;
	FullscreenMode             fullscreenMode;
	b32                        windowIsMaximized;
	IDXGISwapChain*            swapChain;
	ID3D11Device*              device;
	ID3D11DeviceContext*       context;
	ID3D11RenderTargetView*    renderTargetView;
	ID3D11DepthStencilView*    depthStencilView;
	ID3D11VertexShader*        vShader;
	ID3D11PixelShader*         pShader;
	ID3D11BlendState*          blendState;
	ID3D11RasterizerState*     rasterizerState;
	ID3D11DepthStencilState*   depthStencilState;

	D3D11IndexBuffer  indexBuffers[MAX_CACHED_INDEX_BUFFERS];
	u32               freeIndexBuffers[MAX_CACHED_INDEX_BUFFERS];
	u32               firstFreeIndexBuffer;
	u32               nextFreeIndexBuffer;

	D3D11VertexBuffer vertexBuffers[MAX_CACHED_VERTEX_BUFFERS];
	u32               freeVertexBuffers[MAX_CACHED_VERTEX_BUFFERS];
	u32               firstFreeVertexBuffer;
	u32               nextFreeVertexBuffer;

	D3D11InputLayout  inputLayouts[MAX_CACHED_INPUT_LAYOUTS];
	u32               freeInputLayouts[MAX_CACHED_INPUT_LAYOUTS];
	u32               firstFreeInputLayout;
	u32               nextFreeInputLayout;

	HMODULE     d3d11Dll;
	HMODULE     d3dCompilerDll;
	D3DCompileFn d3dCompile;

#define WIN32_FUNC(name, ret, args) ret(WINAPI*name)args;
	USER32_FUNCS
#undef WIN32_FUNC

	GUID iidIDXGIFactory;
	GUID iidID3D11InfoQueue;
	GUID iidID3D11Debug;
	GUID iidID3D11Texture2D;
} D3D11Renderer;

#if DEBUG
#define ASSERT_HR(hr) ASSERT(SUCCEEDED(hr))
#else
#define ASSERT_HR(hr) UNUSED(hr)
#endif

static void HandleD3D11DeviceLost(RenderInterface* renderer);

/*
 * Index buffer implementation
 */

static void FreeCachedIndexBuffer(D3D11Renderer* d3d11, D3D11IndexBuffer* indexBuffer)
{
	ASSERT(d3d11->firstFreeIndexBuffer > 0);

	// Free D3D index buffer
	ID3D11Buffer_Release(indexBuffer->buffer);
	// Add id to free list
	d3d11->freeIndexBuffers[--d3d11->firstFreeIndexBuffer] = indexBuffer->handle.id;

	D3D11Handle handle = indexBuffer->handle;

	// Invalidate handle by incrementing the revision
	IncrementHandleRevision(&handle);
	// Zero everything except handle
	memset(indexBuffer, 0, sizeof(D3D11IndexBuffer));
	indexBuffer->handle = handle;
}

static D3D11IndexBuffer* GetCachedIndexBuffer(D3D11Renderer* d3d11, IndexBuffer* indexBuffer)
{
	D3D11Handle*     handle       = D3D_HANDLE(indexBuffer->handle);
	D3D11IndexBuffer* d3dIndexBuffer = &d3d11->indexBuffers[handle->id];

	if(d3dIndexBuffer->handle.revision != handle->revision || d3dIndexBuffer->revision != indexBuffer->revision)
	{
		if(d3dIndexBuffer->handle.revision != handle->revision){ // The existing handle is not valid, so get a new vertex buffer
			if(d3d11->firstFreeIndexBuffer == MAX_CACHED_INDEX_BUFFERS)
			{
				if(d3d11->nextFreeIndexBuffer >= MAX_CACHED_INDEX_BUFFERS)
					d3d11->nextFreeIndexBuffer = 0;

				FreeCachedIndexBuffer(d3d11, &d3d11->indexBuffers[d3d11->nextFreeIndexBuffer++]);
			}

			ASSERT(d3d11->firstFreeVertexBuffer < MAX_CACHED_INDEX_BUFFERS);

			d3dIndexBuffer = &d3d11->indexBuffers[d3d11->freeIndexBuffers[d3d11->firstFreeIndexBuffer++]];
			IncrementHandleRevision(&d3dIndexBuffer->handle);
			*handle = d3dIndexBuffer->handle;
		}

		// Only free old buffer and allocate new one if the old one is not big enough
		if(!d3dIndexBuffer->buffer || indexBuffer->size > d3dIndexBuffer->size)
		{
			if(d3dIndexBuffer->buffer)
			{
				ID3D11Buffer_Release(d3dIndexBuffer->buffer);
				d3dIndexBuffer->buffer = NULL;
			}

			D3D11_BUFFER_DESC desc = {0};

			desc.Usage          = D3D11_USAGE_DYNAMIC;
			desc.ByteWidth      = indexBuffer->size;
			desc.BindFlags      = D3D11_BIND_INDEX_BUFFER;
			desc.CPUAccessFlags = D3D11_CPU_ACCESS_WRITE;

			HRESULT hr = ID3D11Device_CreateBuffer(d3d11->device, &desc, NULL, &d3dIndexBuffer->buffer);
			ASSERT_HR(hr);
		}

		// Upload index data

		D3D11_MAPPED_SUBRESOURCE mappedResource;

		ID3D11DeviceContext_Map(d3d11->context, (ID3D11Resource*)d3dIndexBuffer->buffer, 0, D3D11_MAP_WRITE_DISCARD, 0, &mappedResource);
		indexBuffer->getData(indexBuffer, mappedResource.pData);
		ID3D11DeviceContext_Unmap(d3d11->context, (ID3D11Resource*)d3dIndexBuffer->buffer, 0);

		d3dIndexBuffer->size     = indexBuffer->size;
		d3dIndexBuffer->revision = indexBuffer->revision;

		switch(indexBuffer->type)
		{
		case IndexBuffer_U16:
			d3dIndexBuffer->indexFormat = DXGI_FORMAT_R16_UINT;
			break;
		case IndexBuffer_U32:
			d3dIndexBuffer->indexFormat = DXGI_FORMAT_R32_UINT;
			break;
		default:
			ASSERT(!"Invalid index buffer type");
		};

	}

	return d3dIndexBuffer;
}

/*
 * Vertex buffer implementation
 */

static void FreeCachedVertexBuffer(D3D11Renderer* d3d11, D3D11VertexBuffer* vertexBuffer)
{
	ASSERT(d3d11->firstFreeVertexBuffer > 0);

	// Free D3D vertex buffer
	ID3D11Buffer_Release(vertexBuffer->buffer);
	// Add id to free list
	d3d11->freeVertexBuffers[--d3d11->firstFreeVertexBuffer] = vertexBuffer->handle.id;

	D3D11Handle handle = vertexBuffer->handle;

	// Invalidate handle by incrementing the revision
	IncrementHandleRevision(&handle);
	// Zero everything except handle
	memset(vertexBuffer, 0, sizeof(D3D11VertexBuffer));
	vertexBuffer->handle = handle;
}

static D3D11VertexBuffer* GetCachedVertexBuffer(D3D11Renderer* d3d11, VertexBuffer* vertexBuffer)
{
	D3D11Handle*      handle          = D3D_HANDLE(vertexBuffer->handle);
	D3D11VertexBuffer* d3dVertexBuffer = &d3d11->vertexBuffers[handle->id];

	if(d3dVertexBuffer->handle.revision != handle->revision || d3dVertexBuffer->revision != vertexBuffer->revision)
	{
		if(d3dVertexBuffer->handle.revision != handle->revision){ // The existing handle is not valid, so get a new vertex buffer
			if(d3d11->firstFreeVertexBuffer == MAX_CACHED_VERTEX_BUFFERS)
			{
				if(d3d11->nextFreeVertexBuffer >= MAX_CACHED_VERTEX_BUFFERS)
					d3d11->nextFreeVertexBuffer = 0;

				FreeCachedVertexBuffer(d3d11, &d3d11->vertexBuffers[d3d11->nextFreeVertexBuffer++]);
			}

			ASSERT(d3d11->firstFreeVertexBuffer < MAX_CACHED_VERTEX_BUFFERS);

			d3dVertexBuffer = &d3d11->vertexBuffers[d3d11->freeVertexBuffers[d3d11->firstFreeVertexBuffer++]];
			IncrementHandleRevision(&d3dVertexBuffer->handle);
			*handle = d3dVertexBuffer->handle;
		}

		// Only free old buffer and allocate new one if the old one is not big enough
		if(!d3dVertexBuffer->buffer || vertexBuffer->size > d3dVertexBuffer->size)
		{
			if(d3dVertexBuffer->buffer)
			{
				ID3D11Buffer_Release(d3dVertexBuffer->buffer);
				d3dVertexBuffer->buffer = NULL;
			}

			D3D11_BUFFER_DESC desc = {0};

			desc.Usage          = D3D11_USAGE_DYNAMIC;
			desc.ByteWidth      = vertexBuffer->size;
			desc.BindFlags      = D3D11_BIND_VERTEX_BUFFER;
			desc.CPUAccessFlags = D3D11_CPU_ACCESS_WRITE;

			HRESULT hr = ID3D11Device_CreateBuffer(d3d11->device, &desc, NULL, &d3dVertexBuffer->buffer);
			ASSERT_HR(hr);
		}

		// Upload vertex data

		D3D11_MAPPED_SUBRESOURCE mappedResource;

		ID3D11DeviceContext_Map(d3d11->context, (ID3D11Resource*)d3dVertexBuffer->buffer, 0, D3D11_MAP_WRITE_DISCARD, 0, &mappedResource);
		vertexBuffer->getData(vertexBuffer, mappedResource.pData);
		ID3D11DeviceContext_Unmap(d3d11->context, (ID3D11Resource*)d3dVertexBuffer->buffer, 0);

		d3dVertexBuffer->size     = vertexBuffer->size;
		d3dVertexBuffer->stride   = vertexBuffer->stride;
		d3dVertexBuffer->revision = vertexBuffer->revision;
	}

	return d3dVertexBuffer;
}

/*
 * Input layout implementation
 */

static void FreeCachedInputLayout(D3D11Renderer* d3d11, D3D11InputLayout* inputLayout)
{
	ASSERT(d3d11->firstFreeInputLayout > 0);

	// Free D3D input layout
	ID3D11InputLayout_Release(inputLayout->layout);
	// Add id to free list
	d3d11->freeInputLayouts[--d3d11->firstFreeInputLayout] = inputLayout->handle.id;

	D3D11Handle handle = inputLayout->handle;

	// Invalidate handle by incrementing the revision
	IncrementHandleRevision(&handle);
	// Zero everything except handle
	memset(inputLayout, 0, sizeof(D3D11InputLayout));
	inputLayout->handle = handle;
}

static D3D11InputLayout* GetCachedInputLayout(D3D11Renderer* d3d11, VertexBufferDesc* vertexBufferDesc)
{
	D3D11Handle*     handle      = D3D_HANDLE(vertexBufferDesc->handle);
	D3D11InputLayout* inputLayout = &d3d11->inputLayouts[handle->id];

	ASSERT(vertexBufferDesc->bufferCount <= MAX_VERTEX_BUFFERS);
	ASSERT(vertexBufferDesc->componentCount <= MAX_VERTEX_COMPONENTS);
	ASSERT(vertexBufferDesc->componentCount > 0);

	if(inputLayout->handle.revision != handle->revision)
	{
		if(d3d11->firstFreeInputLayout == MAX_CACHED_INPUT_LAYOUTS)
		{
			if(d3d11->nextFreeInputLayout >= MAX_CACHED_INPUT_LAYOUTS)
				d3d11->nextFreeInputLayout = 0;

			FreeCachedInputLayout(d3d11, &d3d11->inputLayouts[d3d11->nextFreeInputLayout++]);
		}

		ASSERT(d3d11->firstFreeInputLayout < MAX_CACHED_INPUT_LAYOUTS);

		inputLayout = &d3d11->inputLayouts[d3d11->freeInputLayouts[d3d11->firstFreeInputLayout++]];
		IncrementHandleRevision(&inputLayout->handle);
		*handle = inputLayout->handle;

		// Sort vertex components by type to allow the shader to assume a specific order

		u32 finalIndex = vertexBufferDesc->componentCount - 1;

		for(u32 i = 0; i < finalIndex; ++i)
		{
			if(vertexBufferDesc->components[finalIndex].type < vertexBufferDesc->components[i].type)
			{
				VertexComponent temp = vertexBufferDesc->components[i];

				vertexBufferDesc->components[i]          = vertexBufferDesc->components[finalIndex];
				vertexBufferDesc->components[finalIndex] = temp;
			}

			if(vertexBufferDesc->components[i].type > vertexBufferDesc->components[i + 1].type)
			{
				VertexComponent temp = vertexBufferDesc->components[i];

				vertexBufferDesc->components[i]     = vertexBufferDesc->components[i + 1];
				vertexBufferDesc->components[i + 1] = temp;
			}
		}

		// Assemble a dummy vertex shader to create an input layout that can be used with other vertex shaders that share the same inputs

		char   tempBuffer[4096] = {0};
		Arena  arena;

		InitializeStaticArena(&arena, tempBuffer, sizeof(tempBuffer));

		String shaderText = PushString(&arena, STR("struct VS_INPUT{"));
		D3D11_INPUT_ELEMENT_DESC inputDesc[MAX_VERTEX_COMPONENTS];

		for(u32 i = 0; i < vertexBufferDesc->componentCount; ++i)
		{
			String semanticName  = {0};
			UINT   semanticIndex = 0;
			DXGI_FORMAT format   = DXGI_FORMAT_UNKNOWN;
			String typeName      = {0};

			switch(vertexBufferDesc->components[i].type)
			{
			case VertexComponent_Position:
				semanticName = STR("POSITION");
				format       = DXGI_FORMAT_R32G32B32_FLOAT;
				typeName     = STR("float3");
				break;
			case VertexComponent_Normal:
				semanticName = STR("NORMAL");
				format       = DXGI_FORMAT_R32G32B32_FLOAT;
				typeName     = STR("float3");
				break;
			case VertexComponent_Color:
				semanticName = STR("COLOR");
				format       = DXGI_FORMAT_R8G8B8A8_UNORM;
				typeName     = STR("float4");
				break;
			case VertexComponent_TexCoord2D_0:
				semanticName  = STR("TEXCOORD2D");
				semanticIndex = 0;
				format        = DXGI_FORMAT_R32G32_FLOAT;
				typeName      = STR("float2");
				break;
			case VertexComponent_TexCoord2D_1:
				semanticName  = STR("TEXCOORD2D");
				semanticIndex = 1;
				format        = DXGI_FORMAT_R32G32_FLOAT;
				typeName      = STR("float2");
				break;
			case VertexComponent_TexCoord2D_2:
				semanticName  = STR("TEXCOORD2D");
				semanticIndex = 2;
				format        = DXGI_FORMAT_R32G32_FLOAT;
				typeName      = STR("float2");
				break;
			case VertexComponent_TexCoord2D_3:
				semanticName  = STR("TEXCOORD2D");
				semanticIndex = 3;
				format        = DXGI_FORMAT_R32G32_FLOAT;
				typeName      = STR("float2");
				break;
			case VertexComponent_TexCoord3D_0:
				semanticName  = STR("TEXCOORD3D");
				semanticIndex = 0;
				format        = DXGI_FORMAT_R32G32B32_FLOAT;
				typeName      = STR("float3");
				break;
			case VertexComponent_TexCoord3D_1:
				semanticName  = STR("TEXCOORD3D");
				semanticIndex = 1;
				format        = DXGI_FORMAT_R32G32B32_FLOAT;
				typeName      = STR("float3");
				break;
			case VertexComponent_TexCoord3D_2:
				semanticName  = STR("TEXCOORD3D");
				semanticIndex = 2;
				format        = DXGI_FORMAT_R32G32B32_FLOAT;
				typeName      = STR("float3");
				break;
			case VertexComponent_TexCoord3D_3:
				semanticName  = STR("TEXCOORD3D");
				semanticIndex = 3;
				format        = DXGI_FORMAT_R32G32B32_FLOAT;
				typeName      = STR("float3");
				break;
			default:
				ASSERT(!"Invalid vertex component function");
			}

			inputDesc[i].SemanticName         = (LPCSTR)semanticName.data;
			inputDesc[i].SemanticIndex        = semanticIndex;
			inputDesc[i].Format               = format;
			inputDesc[i].InputSlot            = vertexBufferDesc->components[i].bufferIndex;
			inputDesc[i].AlignedByteOffset    = vertexBufferDesc->components[i].offset;
			inputDesc[i].InputSlotClass       = D3D11_INPUT_PER_VERTEX_DATA;
			inputDesc[i].InstanceDataStepRate = 0;

			u8          numberBufferData[22];
			StringBuffer numberBuffer = STR_BUFFER(numberBufferData);

			shaderText.len += PushString(&arena, typeName).len;
			shaderText.len += PushString(&arena, STR(" var")).len;
			shaderText.len += PushString(&arena, U64ToString(i, 10, &numberBuffer)).len;
			shaderText.len += PushString(&arena, STR(":")).len;
			shaderText.len += PushString(&arena, semanticName).len;
			numberBuffer.used = 0;
			shaderText.len += PushString(&arena, U64ToString(semanticIndex, 10, &numberBuffer)).len;
			shaderText.len += PushString(&arena, STR(";")).len;
		}

		shaderText.len += PushString(&arena, STR("};void vs_main(VS_INPUT input){}")).len;

		ID3DBlob* error;
		ID3DBlob* vBlob;

		HRESULT hr = d3d11->d3dCompile(shaderText.data, shaderText.len, NULL, NULL, NULL, "vs_main", VERTEX_SHADER_VERSION, 0, 0, &vBlob, &error);

		if(FAILED(hr))
			d3d11->platform->userMessage(PlatformMessage_FatalError, StringFromCString(ID3D10Blob_GetBufferPointer(error)));

		if(error)
			ID3D10Blob_Release(error);

		ID3D11VertexShader* dummyVShader;

		hr = ID3D11Device_CreateVertexShader(d3d11->device,
		                                     ID3D10Blob_GetBufferPointer(vBlob),
		                                     ID3D10Blob_GetBufferSize(vBlob),
		                                     NULL,
		                                     &dummyVShader);
		ASSERT_HR(hr);

		hr = ID3D11Device_CreateInputLayout(d3d11->device,
		                                    inputDesc,
		                                    vertexBufferDesc->componentCount,
		                                    ID3D10Blob_GetBufferPointer(vBlob),
		                                    ID3D10Blob_GetBufferSize(vBlob),
		                                    &inputLayout->layout);
		ASSERT_HR(hr);

		ID3D11VertexShader_Release(dummyVShader);
		ID3D10Blob_Release(vBlob);
	}

	return inputLayout;
}

/*
 * D3D compiler dll loader
 */

static HMODULE LoadD3DCompilerDll(const wchar_t* dllName)
{
	HMODULE handle = NULL;

#ifndef STATIC_BUILD
	ASSERT(dllInstance);

	// Check for compiler dll next to renderer dll

	wchar_t buffer[MAX_PATH];
	DWORD   pathLen = GetModuleFileNameW(dllInstance, buffer, ARRAY_COUNT(buffer));
	DWORD   nameLen = 0;

	for(const wchar_t* p = dllName; *p; ++p)
		++nameLen;

	if(pathLen + nameLen + 2 < ARRAY_COUNT(buffer))
	{
		buffer[pathLen] = L'\\';
		MemoryCopy(buffer + pathLen + 1, dllName, nameLen);
		buffer[pathLen + 1 + nameLen] = '\0';
		handle = LoadLibraryW(buffer);
	}

	return handle ? handle : LoadLibraryW(dllName);
#else
	return LoadLibraryW(dllName);
#endif
}

/*
 * Render interface implementation
 */

static RENDERER_STARTUP(D3D11Startup)
{
	ASSERT(ALIGNOF(D3D11Handle) == ALIGNOF(RenderHandle)); // Can't be a static assert because the ALIGNOF macro is not constexpr
	ASSERT(!renderer->data); // Already initialized

	if(!platformWindow)
		return false;

	D3D11Renderer* d3d11 = platform->memoryReserve(sizeof(D3D11Renderer));

	if(!d3d11)
		return false;

	platform->memoryCommit(d3d11, sizeof(D3D11Renderer));

	d3d11->platform = platform;
	d3d11->window   = platformWindow;
	renderer->data  = d3d11;

	// Initialize resource handles

	d3d11->indexBuffers[0].handle.revision = U32_MAX; // Set initial revision to U32_MAX to invalidate all zero handles

	for(u32 i = 0; i < MAX_CACHED_INDEX_BUFFERS; ++i)
	{
		d3d11->indexBuffers[i].handle.id = i;
		d3d11->freeIndexBuffers[i]       = i;
	}

	d3d11->vertexBuffers[0].handle.revision = U32_MAX; // Set initial revision to U32_MAX to invalidate all zero handles

	for(u32 i = 0; i < MAX_CACHED_VERTEX_BUFFERS; ++i)
	{
		d3d11->vertexBuffers[i].handle.id = i;
		d3d11->freeVertexBuffers[i]       = i;
	}

	d3d11->inputLayouts[0].handle.revision = U32_MAX; // Set initial revision to U32_MAX to invalidate all zero handles

	for(u32 i = 0; i < MAX_CACHED_INPUT_LAYOUTS; ++i)
	{
		d3d11->inputLayouts[i].handle.id = i;
		d3d11->freeInputLayouts[i]       = i;
	}

	// Load required functions from user32

	HMODULE user32 = GetModuleHandleW(L"user32.dll"); // User32 must always be loaded at this point

	if(!user32)
	{
		d3d11->platform->userMessage(PlatformMessage_FatalError, STR("user32.dll not loaded"));
		goto error_cleanup;
	}

#define WIN32_FUNC(name, ret, args) \
	d3d11->name = (ret(WINAPI*)args)GetProcAddress(user32, STRINGIFY(name)); \
	if(!d3d11->name){ \
		d3d11->platform->userMessage(PlatformMessage_FatalError, STR("Unable to load required procedures from user32.dll")); \
		goto error_cleanup; \
	}
	USER32_FUNCS
#undef WIN32_FUNC

	// Initialize UUIDs

	d3d11->iidIDXGIFactory    = (GUID){0x7b7166ec, 0x21c7, 0x44ae, {0xb2, 0x1a, 0xc9, 0xae, 0x32, 0x1a, 0xe3, 0x69}};
	d3d11->iidID3D11InfoQueue = (GUID){0x6543dbb6, 0x1b48, 0x42f5, {0xab, 0x82, 0xe9, 0x7e, 0xc7, 0x43, 0x26, 0xf6}};
	d3d11->iidID3D11Debug     = (GUID){0x79cf2233, 0x7536, 0x4948, {0x9d, 0x36, 0x1e, 0x46, 0x92, 0xdc, 0x57, 0x60}};
	d3d11->iidID3D11Texture2D = (GUID){0x6f15aaf2, 0xd208, 0x4e89, {0x9a, 0xb4, 0x48, 0x95, 0x35, 0xd3, 0x4f, 0x9c}};

	// Load d3d11.dll

	d3d11->d3d11Dll = LoadLibraryW(L"d3d11.dll");

	if(!d3d11->d3d11Dll)
	{
		d3d11->platform->userMessage(PlatformMessage_Error, STR("Unable to load d3d11.dll"));
		goto error_cleanup;
	}

	HRESULT hr;

	typedef HRESULT(WINAPI*CreateDeviceAndSwapChainFn)(IDXGIAdapter*,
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

	CreateDeviceAndSwapChainFn d3d11CreateDeviceAndSwapChain = (CreateDeviceAndSwapChainFn)GetProcAddress(d3d11->d3d11Dll, "D3D11CreateDeviceAndSwapChain");

	if(!d3d11CreateDeviceAndSwapChain)
	{
		d3d11->platform->userMessage(PlatformMessage_Error, STR("Procedure D3DCreateDeviceAndSwapChain not found in d3d11.dll"));
		goto error_cleanup;
	}

	// Create swap chain, device and context

	DXGI_SWAP_CHAIN_DESC swapChainDesc =
	{
		.BufferDesc.Format = DXGI_FORMAT_R8G8B8A8_UNORM,
		.SampleDesc        = {1, 0},
		.BufferUsage       = DXGI_USAGE_RENDER_TARGET_OUTPUT,
		.BufferCount       = 2,
		.OutputWindow      = platformWindow,
		.Windowed          = TRUE,
		.SwapEffect        = DXGI_SWAP_EFFECT_FLIP_DISCARD,
		.Flags             = DXGI_SWAP_CHAIN_FLAG_ALLOW_MODE_SWITCH
	};

	HMODULE ntDll = GetModuleHandleW(L"ntdll.dll");
	ASSERT(ntDll);

	typedef NTSTATUS(WINAPI*RtlGetVersionFn)(RTL_OSVERSIONINFOW* lpVersionInformation);

	RtlGetVersionFn rtlGetVersion = (RtlGetVersionFn)GetProcAddress(ntDll, "RtlGetVersion");
	ASSERT(rtlGetVersion);

	OSVERSIONINFOW versionInfo = {0};

	if(rtlGetVersion(&versionInfo) == 0)
	{
		if(versionInfo.dwMajorVersion == 6)
		{
			if(versionInfo.dwMinorVersion >= 2) // Windows 8
				swapChainDesc.SwapEffect = DXGI_SWAP_EFFECT_FLIP_SEQUENTIAL;
			else // Windows 7 or Vista
				swapChainDesc.SwapEffect = DXGI_SWAP_EFFECT_DISCARD;
		}
		else if(versionInfo.dwMajorVersion < 6) // Windows versions lower than 6 do not support d3d11 and we shouldn't even have gotten this far
		{
			swapChainDesc.SwapEffect = DXGI_SWAP_EFFECT_DISCARD;
		}
	}

	D3D_FEATURE_LEVEL featureLevels[] = {D3D_FEATURE_LEVEL_11_0};

	hr = d3d11CreateDeviceAndSwapChain(NULL,
	                                   D3D_DRIVER_TYPE_HARDWARE,
	                                   NULL,
	                                   DEBUG ? D3D11_CREATE_DEVICE_DEBUG : 0,
	                                   featureLevels,
	                                   ARRAY_COUNT(featureLevels),
	                                   D3D11_SDK_VERSION,
	                                   &swapChainDesc,
	                                   &d3d11->swapChain,
	                                   &d3d11->device,
	                                   NULL,
	                                   &d3d11->context);

	if(FAILED(hr))
	{
		platform->userMessage(PlatformMessage_Error, STR("Failed to create D3D11 Device and swap chain"));
		goto error_cleanup;
	}


#if DEBUG
	// Enable debug break on API errors

	ID3D11InfoQueue* info;

	hr = ID3D11Device_QueryInterface(d3d11->device, &d3d11->iidID3D11InfoQueue, (void**)&info);
	ASSERT_HR(hr);
	hr = ID3D11InfoQueue_SetBreakOnSeverity(info, D3D11_MESSAGE_SEVERITY_CORRUPTION, TRUE);
	ASSERT_HR(hr);
	hr = ID3D11InfoQueue_SetBreakOnSeverity(info, D3D11_MESSAGE_SEVERITY_ERROR, TRUE);
	ASSERT_HR(hr);

	ID3D11InfoQueue_Release(info);
#endif

	// Disable Alt+Enter

	IDXGIFactory* factory;

	hr = IDXGISwapChain_GetParent(d3d11->swapChain, &d3d11->iidIDXGIFactory, (void**)&factory);
	ASSERT_HR(hr);
	hr = IDXGIFactory_MakeWindowAssociation(factory, platformWindow, DXGI_MWA_NO_ALT_ENTER);
	ASSERT_HR(hr);

	IDXGIFactory_Release(factory);

	// Create default rasterizer state

	D3D11_RASTERIZER_DESC rasterizerDesc =
	{
		.FillMode = D3D11_FILL_SOLID,
		.CullMode = D3D11_CULL_NONE,
	};

	hr = ID3D11Device_CreateRasterizerState(d3d11->device, &rasterizerDesc, &d3d11->rasterizerState);
	ASSERT_HR(hr);

	// Create default blend state

	D3D11_BLEND_DESC blendDesc =
	{
		.RenderTarget[0] =
		{
			.BlendEnable           = TRUE,
			.SrcBlend              = D3D11_BLEND_SRC_ALPHA,
			.DestBlend             = D3D11_BLEND_INV_SRC_ALPHA,
			.BlendOp               = D3D11_BLEND_OP_ADD,
			.SrcBlendAlpha         = D3D11_BLEND_SRC_ALPHA,
			.DestBlendAlpha        = D3D11_BLEND_INV_SRC_ALPHA,
			.BlendOpAlpha          = D3D11_BLEND_OP_ADD,
			.RenderTargetWriteMask = D3D11_COLOR_WRITE_ENABLE_ALL,
		}
	};

	hr = ID3D11Device_CreateBlendState(d3d11->device, &blendDesc, &d3d11->blendState);
	ASSERT_HR(hr);

	// Create default depth stencil state

	D3D11_DEPTH_STENCIL_DESC depthStencilDesc =
	{
		.DepthEnable    = FALSE,
		.DepthWriteMask = D3D11_DEPTH_WRITE_MASK_ALL,
		.DepthFunc      = D3D11_COMPARISON_LESS,
		.StencilEnable  = FALSE,
		.StencilReadMask  = D3D11_DEFAULT_STENCIL_READ_MASK,
		.StencilWriteMask = D3D11_DEFAULT_STENCIL_WRITE_MASK,
		// .FrontFace = ...
		// .BackFace = ...
	};

	hr = ID3D11Device_CreateDepthStencilState(d3d11->device, &depthStencilDesc, &d3d11->depthStencilState);
	ASSERT_HR(hr);

	// Load shader compiler dll

	d3d11->d3dCompilerDll = LoadD3DCompilerDll(L"D3DCompiler_47.dll");

	if(!d3d11->d3dCompilerDll)
		d3d11->d3dCompilerDll = LoadD3DCompilerDll(L"D3DCompiler_43.dll");

	if(!d3d11->d3dCompilerDll)
	{
		d3d11->platform->userMessage(PlatformMessage_Error, STR("Unable to load supported d3dcompiler.dll"));
		goto error_cleanup;
	}

	d3d11->d3dCompile = (D3DCompileFn)GetProcAddress(d3d11->d3dCompilerDll, "D3DCompile");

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

	ID3DBlob* error;
	ID3DBlob* vBlob;
	hr = d3d11->d3dCompile(hlsl, sizeof(hlsl), NULL, NULL, NULL, VERTEX_SHADER_ENTRY_POINT, VERTEX_SHADER_VERSION, 0, 0, &vBlob, &error);

	if(FAILED(hr))
	{
		ID3D10Blob_Release(vBlob);
		d3d11->platform->userMessage(PlatformMessage_Error, StringFromCString(ID3D10Blob_GetBufferPointer(error)));
		goto error_cleanup;
	}

	ID3DBlob* pBlob;

	hr = d3d11->d3dCompile(hlsl, sizeof(hlsl), NULL, NULL, NULL, PIXEL_SHADER_ENTRY_POINT, PIXEL_SHADER_VERSION, 0, 0, &pBlob, &error);

	if(FAILED(hr))
	{
		ID3D10Blob_Release(pBlob);
		d3d11->platform->userMessage(PlatformMessage_FatalError, StringFromCString(ID3D10Blob_GetBufferPointer(error)));
		goto error_cleanup;
	}

	hr = ID3D11Device_CreateVertexShader(d3d11->device, ID3D10Blob_GetBufferPointer(vBlob), ID3D10Blob_GetBufferSize(vBlob), NULL, &d3d11->vShader);
	ASSERT_HR(hr);

	hr = ID3D11Device_CreatePixelShader(d3d11->device, ID3D10Blob_GetBufferPointer(pBlob), ID3D10Blob_GetBufferSize(pBlob), NULL, &d3d11->pShader);
	ASSERT_HR(hr);

	ID3D10Blob_Release(vBlob);
	ID3D10Blob_Release(pBlob);

	return true;

error_cleanup:
	renderer->shutdown(renderer);

	return false;
}

static RENDERER_SHUTDOWN(D3D11Shutdown)
{
	D3D11Renderer* d3d11 = renderer->data;

	renderer->flushResources(renderer);

#if 1
	if(d3d11->vShader)
		ID3D11VertexShader_Release(d3d11->vShader);

	if(d3d11->pShader)
		ID3D11PixelShader_Release(d3d11->pShader);

	if(d3d11->blendState)
		ID3D11BlendState_Release(d3d11->blendState);

	if(d3d11->depthStencilState)
		ID3D11DepthStencilState_Release(d3d11->depthStencilState);

	if(d3d11->rasterizerState)
		ID3D11RasterizerState_Release(d3d11->rasterizerState);
#endif

	if(d3d11->renderTargetView)
		ID3D11RenderTargetView_Release(d3d11->renderTargetView);

	if(d3d11->depthStencilView)
		ID3D11DepthStencilView_Release(d3d11->depthStencilView);

	if(d3d11->swapChain)
	{
		renderer->setFullscreenMode(renderer, Fullscreen_None);
		IDXGISwapChain_Release(d3d11->swapChain);
	}

	if(d3d11->context)
	{
#if DEBUG
		// Clear and flush context to remove objects with Refcount and Intref == 0 from debug output
		ID3D11DeviceContext_ClearState(d3d11->context);
		ID3D11DeviceContext_Flush(d3d11->context);
#endif
		ID3D11DeviceContext_Release(d3d11->context);
	}

	if(d3d11->device)
	{
#if DEBUG
		ID3D11Debug* debugDevice;
		HRESULT      hr;

		hr = ID3D11Device_QueryInterface(d3d11->device, &d3d11->iidID3D11Debug, (void**)&debugDevice);
		ASSERT_HR(hr);
		hr = ID3D11Debug_ReportLiveDeviceObjects(debugDevice, D3D11_RLDO_DETAIL);
		ASSERT_HR(hr);

		ID3D11Debug_Release(debugDevice);
#endif

		ID3D11Device_Release(d3d11->device);
	}

	if(d3d11->d3dCompilerDll)
		FreeLibrary(d3d11->d3dCompilerDll);

	if(d3d11->d3d11Dll)
		FreeLibrary(d3d11->d3d11Dll);

	d3d11->platform->memoryFree(d3d11, sizeof(D3D11Renderer));

	renderer->data = NULL;
}

static RENDERER_BEGIN_FRAME(D3D11BeginFrame)
{
	D3D11Renderer* d3d11 = renderer->data;

	// Skip rendering if window is minimized
	if(d3d11->IsIconic(d3d11->window))
		return false;

	RECT rect;
	LONG width;
	LONG height;

	d3d11->GetClientRect(d3d11->window, &rect);

	width  = rect.right - rect.left;
	height = rect.bottom - rect.top;

	if(width == 0 || height == 0)
		return false;

	if(!d3d11->renderTargetView || width != d3d11->width || height != d3d11->height)
	{
		if(d3d11->renderTargetView)
		{
			ID3D11DeviceContext_ClearState(d3d11->context);
			ID3D11RenderTargetView_Release(d3d11->renderTargetView);
			ID3D11DepthStencilView_Release(d3d11->depthStencilView);
			d3d11->renderTargetView = NULL;
			d3d11->depthStencilView = NULL;
		}

		HRESULT hr;

		hr = IDXGISwapChain_ResizeBuffers(d3d11->swapChain, 0, width, height, DXGI_FORMAT_UNKNOWN, 0);

		if(hr == DXGI_ERROR_DEVICE_REMOVED || hr == DXGI_ERROR_DEVICE_RESET)
		{
			HandleD3D11DeviceLost(renderer);

			return false;
		}

		if(FAILED(hr))
			d3d11->platform->userMessage(PlatformMessage_FatalError, STR("D3D11: Failed to resize swap chain"));

		// Create render target view

		D3D11_RENDER_TARGET_VIEW_DESC renderTargetViewDesc =
		{
			.Format        = DXGI_FORMAT_R8G8B8A8_UNORM,
			.ViewDimension = D3D11_RTV_DIMENSION_TEXTURE2D
		};

		ID3D11Texture2D* backbuffer;

		hr = IDXGISwapChain_GetBuffer(d3d11->swapChain, 0, &d3d11->iidID3D11Texture2D, (void**)&backbuffer);
		ASSERT_HR(hr);
		hr = ID3D11Device_CreateRenderTargetView(d3d11->device, (ID3D11Resource*)backbuffer, &renderTargetViewDesc, &d3d11->renderTargetView);
		ASSERT_HR(hr);

		ID3D11Texture2D_Release(backbuffer);

		// Create depth stencil view

		D3D11_TEXTURE2D_DESC depthDesc =
		{
			.Width      = width,
			.Height     = height,
			.MipLevels  = 1,
			.ArraySize  = 1,
			.Format     = DXGI_FORMAT_D24_UNORM_S8_UINT,
			.SampleDesc = {1, 0},
			.Usage      = D3D11_USAGE_DEFAULT,
			.BindFlags  = D3D11_BIND_DEPTH_STENCIL
		};

		ID3D11Texture2D* depthStencil;

		hr = ID3D11Device_CreateTexture2D(d3d11->device, &depthDesc, NULL, &depthStencil);
		ASSERT_HR(hr);
		hr = ID3D11Device_CreateDepthStencilView(d3d11->device, (ID3D11Resource*)depthStencil, NULL, &d3d11->depthStencilView);
		ASSERT_HR(hr);

		ID3D11Texture2D_Release(depthStencil);

		d3d11->width  = width;
		d3d11->height = height;
	}

	if(d3d11->renderTargetView)
		ID3D11DeviceContext_OMSetRenderTargets(d3d11->context, 1, &d3d11->renderTargetView, d3d11->depthStencilView);

	D3D11_VIEWPORT viewport = {0};

	viewport.Width    = width;
	viewport.Height   = height;
	viewport.MaxDepth = 1.0f;

	ID3D11DeviceContext_RSSetState(d3d11->context, d3d11->rasterizerState);
	ID3D11DeviceContext_OMSetDepthStencilState(d3d11->context, d3d11->depthStencilState, 0);
	ID3D11DeviceContext_OMSetBlendState(d3d11->context, d3d11->blendState, NULL, 0xFFFFFFFF);
	ID3D11DeviceContext_RSSetViewports(d3d11->context, 1, &viewport);

	ID3D11DeviceContext_VSSetShader(d3d11->context, d3d11->vShader, NULL, 0);
	ID3D11DeviceContext_PSSetShader(d3d11->context, d3d11->pShader, NULL, 0);

	return true;
}

static RENDERER_END_FRAME(D3D11EndFrame)
{
	UNUSED(renderer);
}

static RENDERER_PRESENT(D3D11Present)
{
	HRESULT hr = IDXGISwapChain_Present(((D3D11Renderer*)renderer->data)->swapChain, 1, 0);

	if(hr == DXGI_ERROR_DEVICE_REMOVED || hr == DXGI_ERROR_DEVICE_RESET)
		HandleD3D11DeviceLost(renderer);
}

static RENDERER_GET_FULLSCREEN_MODE(D3D11GetFullscreenMode)
{
	return ((D3D11Renderer*)renderer->data)->fullscreenMode;
}

static RENDERER_SET_FULLSCREEN_MODE(D3D11SetFullscreenMode)
{
	D3D11Renderer* d3d11       = renderer->data;
	FullscreenMode currentMode = d3d11->fullscreenMode;

	if(mode == currentMode)
		return;

	BOOL windowIsMaximized = d3d11->IsZoomed(d3d11->window);

	// Backup current window size and position if the window is not in fullscreen and not maximized
	if(!windowIsMaximized && currentMode == Fullscreen_None)
	{
		RECT rect;

		d3d11->GetWindowRect(d3d11->window, &rect);

		d3d11->windowXPos   = rect.left;
		d3d11->windowYPos   = rect.top;
		d3d11->windowWidth  = rect.right - rect.left;
		d3d11->windowHeight = rect.bottom - rect.top;
	}

	if(mode == Fullscreen_None)
	{
		if(currentMode == Fullscreen_Borderless)
		{
			d3d11->SetWindowLongPtrW(d3d11->window, GWL_STYLE, WS_VISIBLE | WS_OVERLAPPEDWINDOW);
			d3d11->SetWindowPos(d3d11->window,
			             NULL,
			             d3d11->windowXPos,
			             d3d11->windowYPos,
			             d3d11->windowWidth,
			             d3d11->windowHeight,
			             SWP_FRAMECHANGED);

			d3d11->fullscreenMode = mode;

			if(d3d11->windowIsMaximized)
				d3d11->ShowWindow(d3d11->window, SW_SHOWMAXIMIZED);
		}
		else if(currentMode == Fullscreen_Exclusive)
		{
			if(SUCCEEDED(IDXGISwapChain_SetFullscreenState(d3d11->swapChain, FALSE, NULL)))
				d3d11->fullscreenMode = mode;
		}
	}
	else if(mode == Fullscreen_Borderless)
	{
		d3d11->windowIsMaximized = !!windowIsMaximized;
		d3d11->SetWindowLongPtrW(d3d11->window, GWL_STYLE, WS_VISIBLE | WS_POPUP);
		d3d11->SetWindowPos(d3d11->window, NULL, 0, 0, d3d11->GetSystemMetrics(SM_CXSCREEN), d3d11->GetSystemMetrics(SM_CYSCREEN), SWP_FRAMECHANGED);
		d3d11->fullscreenMode = mode;
	}
	else if(mode == Fullscreen_Exclusive)
	{
		if(SUCCEEDED(IDXGISwapChain_SetFullscreenState(d3d11->swapChain, TRUE, NULL)))
			d3d11->fullscreenMode = mode;
	}
}

static RENDERER_RESOLUTION(D3D11Resolution)
{
	D3D11Renderer* d3d11 = renderer->data;

	*width  = d3d11->width;
	*height = d3d11->height;
}

static RENDERER_FLUSH_RESOURCES(D3D11FlushResources)
{
	D3D11Renderer* d3d11 = renderer->data;

	for(u32 i = 0; i < MAX_CACHED_INDEX_BUFFERS; ++i)
	{
		if(d3d11->indexBuffers[i].buffer)
			FreeCachedIndexBuffer(d3d11, &d3d11->indexBuffers[i]);
	}

	for(u32 i = 0; i < MAX_CACHED_VERTEX_BUFFERS; ++i)
	{
		if(d3d11->vertexBuffers[i].buffer)
			FreeCachedVertexBuffer(d3d11, &d3d11->vertexBuffers[i]);
	}

	for(u32 i = 0; i < MAX_CACHED_INPUT_LAYOUTS; ++i)
	{
		if(d3d11->inputLayouts[i].layout)
			FreeCachedInputLayout(d3d11, &d3d11->inputLayouts[i]);
	}
}

static RENDERER_CLEAR(D3D11Clear)
{
	D3D11Renderer* d3d11 = renderer->data;

	if(clearColor)
	{
		FLOAT rgba[4];

		rgba[0] = color.r / 255.0f;
		rgba[1] = color.g / 255.0f;
		rgba[2] = color.b / 255.0f;
		rgba[3] = color.a / 255.0f;

		ID3D11DeviceContext_ClearRenderTargetView(d3d11->context, d3d11->renderTargetView, rgba);
	}

	UINT clearFlags = 0;

	if(clearDepth)
		clearFlags |= D3D11_CLEAR_DEPTH;

	if(clearStencil)
		clearFlags |= D3D11_CLEAR_STENCIL;

	if(clearFlags != 0)
		ID3D11DeviceContext_ClearDepthStencilView(d3d11->context, d3d11->depthStencilView, clearFlags, depth, stencil);
}

static RENDERER_SET_INDEX_BUFFER(D3D11SetIndexBuffer)
{
	D3D11Renderer*   d3d11     = renderer->data;
	D3D11IndexBuffer* d3dBuffer = GetCachedIndexBuffer(d3d11, indexBuffer);

	ID3D11DeviceContext_IASetIndexBuffer(d3d11->context, d3dBuffer->buffer, d3dBuffer->indexFormat, 0);
}

static RENDERER_SET_VERTEX_BUFFERS(D3D11SetVertexBuffers)
{
	ASSERT(desc->bufferCount <= MAX_VERTEX_BUFFERS);

	D3D11Renderer* d3d11      = renderer->data;
	ID3D11Buffer*  d3dBuffers[MAX_VERTEX_BUFFERS];
	UINT           strides[MAX_VERTEX_BUFFERS];
	UINT           offsets[MAX_VERTEX_BUFFERS] = {0}; // Unused

	for(u32 i = 0; i < desc->bufferCount; ++i)
	{
		D3D11VertexBuffer* d3dVertexBuffer = GetCachedVertexBuffer(d3d11, vertexBuffers[i]);

		d3dBuffers[i] = d3dVertexBuffer->buffer;
		strides[i]    = d3dVertexBuffer->stride;
	}

	ID3D11DeviceContext_IASetVertexBuffers(d3d11->context, 0, desc->bufferCount, d3dBuffers, strides, offsets);
	ID3D11DeviceContext_IASetInputLayout(d3d11->context, GetCachedInputLayout(d3d11, desc)->layout);
}

INLINE D3D11_PRIMITIVE_TOPOLOGY GetD3D11Primitive(RenderPrimitive primitive)
{
	switch(primitive)
	{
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

static RENDERER_DRAW(D3D11Draw)
{
	D3D11Renderer* d3d11 = renderer->data;

	ID3D11DeviceContext_IASetPrimitiveTopology(d3d11->context, GetD3D11Primitive(primitive));
	ID3D11DeviceContext_Draw(d3d11->context, vertexCount, 0);
}

static RENDERER_DRAW_INDEXED(D3D11DrawIndexed)
{
	D3D11Renderer* d3d11 = renderer->data;

	ID3D11DeviceContext_IASetPrimitiveTopology(d3d11->context, GetD3D11Primitive(primitive));
	ID3D11DeviceContext_DrawIndexed(d3d11->context, indexCount, 0, 0);
}

EXPORT INITIALIZE_RENDER_INTERFACE(InitializeRenderInterface)
{
	renderer->rendererName      = STR("Direct3D 11");
	renderer->startup           = D3D11Startup;
	renderer->shutdown          = D3D11Shutdown;
	renderer->beginFrame        = D3D11BeginFrame;
	renderer->endFrame          = D3D11EndFrame;
	renderer->present           = D3D11Present;
	renderer->fullscreenMode    = D3D11GetFullscreenMode;
	renderer->setFullscreenMode = D3D11SetFullscreenMode;
	renderer->resolution        = D3D11Resolution;
	renderer->flushResources    = D3D11FlushResources;
	renderer->clear             = D3D11Clear;
	renderer->setIndexBuffer    = D3D11SetIndexBuffer;
	renderer->setVertexBuffers  = D3D11SetVertexBuffers;
	renderer->draw              = D3D11Draw;
	renderer->drawIndexed       = D3D11DrawIndexed;
}

static void HandleD3D11DeviceLost(RenderInterface* renderer)
{
	D3D11Renderer*     d3d11    = renderer->data;
	PlatformInterface* platform = d3d11->platform;
	HWND               window   = d3d11->window;

	D3D11Shutdown(renderer);
	InitializeRenderInterface(renderer);

	if(!D3D11Startup(renderer, window, platform))
		platform->userMessage(PlatformMessage_FatalError, STR("D3D11: Device lost"));
}

#ifndef STATIC_BUILD
#include "lel/memory.c"
#include "lel/string.c"
#ifdef NO_CRT
#include "lel/crt.c"
#endif

#endif
