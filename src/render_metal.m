#import "lel/render.h"

#import <AppKit/AppKit.h>
#import <Metal/Metal.h>
#import <QuartzCore/CAMetalLayer.h>
#import "lel/os.h"

static void DebugLog(const struct os_interface* Os, enum_os_debug_message_type Type, const char* Fmt, ...)
{
	char Buffer[1024];
	va_list ap;
	va_start(ap, Fmt);
	int Len = vsnprintf(Buffer, sizeof(Buffer), Fmt, ap);
	va_end(ap);

	if(Len > 0)
	{
		if(Len > (int)sizeof(Buffer))
			Len = sizeof(Buffer);

		Os->DebugMessage(Type, MakeString((const u8*)Buffer, Len));
	}
}

ENUM(metal_resource_type, u16)
{
	MetalResource_Invalid,
	MetalResource_VertexFormat,
	MetalResource_VertexBuffer
};

typedef u16 resource_index;

#define COMMON_RESOURCE_DATA \
	struct{ \
		enum_metal_resource_type Type; \
		resource_index           Next; \
		render_resource_id       Id; \
	}

union metal_resource
{
	COMMON_RESOURCE_DATA;

	struct
	{
		COMMON_RESOURCE_DATA ResourceData;
		MTLVertexDescriptor* Descriptor;
	} VertexFormat;

	struct
	{
		COMMON_RESOURCE_DATA ResourceData;
		id<MTLBuffer>        Buffer;
	} VertexBuffer;
};

#define RESOURCE_LOOKUP_SIZE 2048

struct metal_renderer{
	const struct os_interface* Os;
	NSView* View;
	CAMetalLayer* Layer;
	id<MTLDevice> Device;
	id<MTLCommandQueue> CommandQueue;
	id<MTLLibrary> Library;
	// Per frame
	MTLRenderPassDescriptor* RenderPassDescriptor;
	id<MTLCommandBuffer> CommandBuffer;
	id<CAMetalDrawable> Drawable;
	id<MTLRenderCommandEncoder> RenderCommandEncoder;

	usize                 MemorySize;
	usize                 UsedMemory;
	resource_index        ResourceLookup[RESOURCE_LOOKUP_SIZE];
	resource_index        FirstFreeResource;
	union metal_resource* Resources;
	u32                   ResourceCount;
};

static union metal_resource* GetMetalResource(struct metal_renderer* Metal, render_resource_id Id)
{
	const u32 LookupIndex = (resource_index)(Id & (RESOURCE_LOOKUP_SIZE - 1));

	for(resource_index Index = Metal->ResourceLookup[LookupIndex]; Index != 0; Index = Metal->Resources[Index].Next)
	{
		if(Metal->Resources[Index].Id == Id)
			return &Metal->Resources[Index];
	}

	return NULL;
}

#define RESOURCE_ALLOC_COUNT 256

static void InitializeResources(union metal_resource* Resources, u32 Count, resource_index FirstIndex)
{
	for(u32 i = 0; i < Count; ++i)
	{
		Resources[i].Type = MetalResource_Invalid;
		Resources[i].Next = (resource_index)(FirstIndex + 1 + i);
	}

	Resources[Count - 1].Next = 0;
}

static union metal_resource* CreateMetalResource(struct metal_renderer* Metal, enum_metal_resource_type Type, render_resource_id Id)
{
	ASSERT(!GetMetalResource(Metal, Id));

	if(Metal->FirstFreeResource == 0)
	{
		union metal_resource* FirstNewResource = Metal->Resources + Metal->ResourceCount;
		const usize CommitSize = RESOURCE_ALLOC_COUNT * sizeof(union metal_resource);

		DebugLog(Metal->Os, OsDebugMessage_Info, "Committing %.2f kb of resource memory", (f32)CommitSize / KILOBYTES(1));

		if(Metal->UsedMemory + CommitSize > Metal->MemorySize || !Metal->Os->CommitMemory(FirstNewResource, CommitSize))
		{
			DebugLog(Metal->Os, OsDebugMessage_Info, "Failed to commit resource memory");
			return NULL;
		}

		Metal->UsedMemory += CommitSize;
		InitializeResources(FirstNewResource, RESOURCE_ALLOC_COUNT, Metal->ResourceCount);
		Metal->FirstFreeResource = Metal->ResourceCount == 0 ? 1 : Metal->ResourceCount;
		Metal->ResourceCount += RESOURCE_ALLOC_COUNT;
	}

	ASSERT(Metal->FirstFreeResource > 0);

	const resource_index ResourceIndex = Metal->FirstFreeResource;
	const u32 LookupIndex = (resource_index)(Id & (RESOURCE_LOOKUP_SIZE - 1));
	union metal_resource* Resource = &Metal->Resources[ResourceIndex];

	Metal->FirstFreeResource = Resource->Next;
	Resource->Type = Type;
	Resource->Next = Metal->ResourceLookup[ResourceIndex];
	Resource->Id = Id;
	Metal->ResourceLookup[LookupIndex] = ResourceIndex;

	return Resource;
}

static void FreeMetalResource(struct metal_renderer* Metal, render_resource_id Id)
{
	const u32 LookupIndex = (resource_index)(Id & (RESOURCE_LOOKUP_SIZE - 1));
	union metal_resource* Resource = NULL;

	for(resource_index* Index = &Metal->ResourceLookup[LookupIndex]; *Index != 0; Index = &Metal->Resources[*Index].Next)
	{
		if(Metal->Resources[*Index].Id == Id)
		{
			Resource = &Metal->Resources[*Index];
			*Index = Resource->Next;
			break;
		}
	}

	if(!Resource)
		return;

	switch(Resource->Type)
	{
	case MetalResource_VertexFormat:
		Resource->VertexFormat.Descriptor = nil;
		break;
	case MetalResource_VertexBuffer:
		Resource->VertexBuffer.Buffer = nil;
		break;
	default:
		DebugLog(Metal->Os, OsDebugMessage_Info, "Invalid resource type");
		ASSERT(!"Invalid resource type");
	}

	Resource->Type = MetalResource_Invalid;
	Resource->Next = Metal->FirstFreeResource;
	Metal->FirstFreeResource = ((uptr)Resource - (uptr)Metal->Resources) / sizeof(union metal_resource);
}

static RENDERER_INITIALIZE(MetalInitialize)
{
	@autoreleasepool
	{
		if(MemorySize < sizeof(struct metal_renderer))
		{
			if(Error)
				*Error = STR("Unable to create metal renderer due to insufficient memory");

			return false;
		}

		NSWindow* Window = (__bridge NSWindow*)OsWindow;
		ASSERT(Window);
		struct metal_renderer* Metal = Memory;

		if(!Os->CommitMemory(Metal, sizeof(*Metal)))
		{
			if(Error)
				*Error = STR("Failed to commit memory");

			return false;
		}

		Metal->Os = Os;
		Metal->View = Window.contentView;
		Metal->Device = MTLCreateSystemDefaultDevice();
		Metal->Layer = [CAMetalLayer new];
		Metal->Layer.frame = Window.contentView.frame;
		Metal->Layer.device = Metal->Device;
		Metal->Layer.pixelFormat = MTLPixelFormatBGRA8Unorm;
		Metal->View.layer = Metal->Layer;
		Metal->View.wantsLayer = YES;
		Metal->CommandQueue = [Metal->Device newCommandQueue];
		Renderer->Data = Metal;
		Metal->MemorySize = MemorySize;

		usize ResourceArrayOffset = ALIGN_UP(sizeof(*Metal), ALIGNOF(union metal_resource));

		Metal->UsedMemory = ResourceArrayOffset;
		Metal->Resources = (union metal_resource*)((u8*)Memory + ResourceArrayOffset);
		Metal->ResourceCount = 0;
		Metal->FirstFreeResource = 0;

		NSError* ShaderError;
		NSString* ShaderSource = @"struct vertex_input{\n"
		                          "\tfloat3 Position [[attribute(0)]];\n"
		                          "\tuint Color [[attribute(2)]];\n"
		                          "};\n"
		                          "struct shader_inout{\n"
		                          "\tfloat4 Position [[position]];\n"
		                          "\tfloat4 Color;\n"
		                          "};\n"
		                          "vertex shader_inout VertexMain(vertex_input In [[stage_in]]){\n"
		                          "\tshader_inout Out;\n"
		                          "\tOut.Position = float4(In.Position.x, In.Position.y, 0.0, 1.0);\n"
		                          "\tOut.Color = float4((In.Color & 0xFF) / 255.0, ((In.Color >> 8) & 0xFF) / 255.0, ((In.Color >> 16) & 0xFF) / 255.0, ((In.Color >> 24) & 0xFF) / 255.0);\n"
		                          "\treturn Out;\n"
		                          "}\n"
		                          "fragment float4 FragmentMain(shader_inout In [[stage_in]]){\n"
		                          "\treturn In.Color;\n"
		                          "}\n"
		                          "";
		Metal->Library = [Metal->Device newLibraryWithSource:ShaderSource options:nil error:&ShaderError];

		if(!Metal->Library)
			NSLog(@"FAILED TO CREATE SHADER LIBRARY: %@", ShaderError.localizedDescription);

		DebugLog(Metal->Os, OsDebugMessage_Info, "Metal device: %s", Metal->Device.name.UTF8String);

		return true;
	}
}

static RENDERER_SHUTDOWN(MetalShutdown)
{
	struct metal_renderer* Metal = Renderer->Data;

	for(u32 i = 0; i < RESOURCE_LOOKUP_SIZE; ++i)
	{
		while(Metal->ResourceLookup[i] != 0)
			FreeMetalResource(Metal, Metal->Resources[Metal->ResourceLookup[i]].Id);
	}

	Metal->View = nil;
	Metal->Layer = nil;
	Metal->Device = nil;
	Metal->CommandQueue = nil;
	Metal->Library = nil;
	Metal->RenderPassDescriptor = nil;
	Metal->CommandBuffer = nil;
	Metal->Drawable = nil;
	Metal->RenderCommandEncoder = nil;
	Renderer->Data = NULL;
}

static RENDERER_BEGIN_FRAME(MetalBeginFrame)
{
	@autoreleasepool
	{
		if(Width == 0 || Height == 0 || ScaleFactor <= 0.0f)
			return false;

		struct metal_renderer* Metal = Renderer->Data;

		if(Metal->Layer.drawableSize.width != Width || Metal->Layer.drawableSize.height != Height)
			Metal->Layer.drawableSize = NSMakeSize((f32)Width * ScaleFactor, (f32)Height * ScaleFactor);

		if(Metal->Layer.contentsScale != ScaleFactor)
			Metal->Layer.contentsScale = ScaleFactor;

		Metal->Drawable = [Metal->Layer nextDrawable];

		if(!Metal->Drawable)
			return false;

		Metal->CommandBuffer = Metal->CommandQueue.commandBuffer;
		Metal->RenderPassDescriptor = [MTLRenderPassDescriptor new];
		Metal->RenderPassDescriptor.colorAttachments[0].texture = Metal->Drawable.texture;
		Metal->RenderPassDescriptor.colorAttachments[0].loadAction = MTLLoadActionLoad;
		Metal->RenderPassDescriptor.colorAttachments[0].storeAction = MTLStoreActionStore;
		Metal->RenderCommandEncoder = [Metal->CommandBuffer renderCommandEncoderWithDescriptor:Metal->RenderPassDescriptor];

		return true;
	}
}

static RENDERER_END_FRAME(MetalEndFrame)
{
	@autoreleasepool
	{
		struct metal_renderer* Metal = Renderer->Data;
		[Metal->RenderCommandEncoder endEncoding];
		[Metal->CommandBuffer commit];
	}
}

static RENDERER_PRESENT(MetalPresent)
{
	@autoreleasepool
	{
		struct metal_renderer* Metal = Renderer->Data;
		[Metal->CommandBuffer presentDrawable:Metal->Drawable];
	}
}

static RENDERER_CLEAR(MetalClear)
{
	@autoreleasepool
	{
		UNUSED(ClearDepth);
		UNUSED(Depth);
		UNUSED(ClearStencil);
		UNUSED(Stencil);

		if(ClearColor)
		{
			struct metal_renderer* Metal = Renderer->Data;
			[Metal->RenderCommandEncoder endEncoding];
			Metal->RenderPassDescriptor.colorAttachments[0].loadAction = MTLLoadActionClear;
			Metal->RenderPassDescriptor.colorAttachments[0].storeAction = MTLStoreActionStore;
			Metal->RenderPassDescriptor.colorAttachments[0].clearColor = MTLClearColorMake(Color.R / 255.0, Color.G / 255.0, Color.B / 255.0, Color.A / 255.0);
			Metal->RenderCommandEncoder = [Metal->CommandBuffer renderCommandEncoderWithDescriptor:Metal->RenderPassDescriptor];
		}
	}
}

BEGIN_IGNORE_WARNINGS

static RENDERER_DEFINE_VERTEX_FORMAT(MetalDefineVertexFormat)
{
	@autoreleasepool
	{
		struct metal_renderer* Metal = Renderer->Data;
		union metal_resource* Resource = GetMetalResource(Metal, Id);

		if(Resource)
		{
			if(Resource->Type != MetalResource_VertexFormat)
			{
				DebugLog(Metal->Os, OsDebugMessage_Info, "Id %u does not refer to a vertex format", Id);
				ASSERT(!"Id does not refer to a vertex format");
				return false;
			}

			Resource->VertexFormat.Descriptor = nil;
		}
		else
		{
			Resource = CreateMetalResource(Metal, MetalResource_VertexFormat, Id);

			if(!Resource)
				return false;
		}

		MTLVertexDescriptor* Descriptor = [MTLVertexDescriptor new];

		for(u32 i = 0; i < Desc->ComponentCount; ++i)
		{
			MTLVertexFormat Format;
			const enum_vertex_component_type Type = Desc->Components[i].Type;

			switch(Type)
			{
			case VertexComponent_Position:
			case VertexComponent_Normal:
				Format = MTLVertexFormatFloat3;
				break;
			case VertexComponent_Color:
				Format = MTLVertexFormatUInt;
				break;
			case VertexComponent_TexCoord2D:
				Format = MTLVertexFormatFloat2;
				break;
			case VertexComponent_TexCoord3D:
				Format = MTLVertexFormatFloat3;
				break;
			default:
				DebugLog(Metal->Os, OsDebugMessage_Info, "Invalid vertex component type: %i", Desc->Components[i].Type);
				ASSERT(!"Invalid vertex component type");
				return;
			}

			u32 BufferIndex = Desc->Components[i].BufferIndex;
			Descriptor.attributes[Type].format = Format;
			Descriptor.attributes[Type].offset = Desc->Components[i].Offset;
			Descriptor.attributes[Type].bufferIndex = BufferIndex;
			Descriptor.layouts[BufferIndex].stride = Desc->Components[i].Stride;
			Descriptor.layouts[BufferIndex].stepRate = 1;
			Descriptor.layouts[BufferIndex].stepFunction = MTLVertexStepFunctionPerVertex;
		}

		Resource->VertexFormat.Descriptor = Descriptor;

		return true;
	}
}

static RENDERER_SET_VERTEX_FORMAT(MetalSetVertexFormat)
{
	@autoreleasepool
	{
		struct metal_renderer* Metal = Renderer->Data;
		MTLRenderPipelineDescriptor* PipelineDesc = [MTLRenderPipelineDescriptor new];
		PipelineDesc.vertexFunction = [Metal->Library newFunctionWithName:@"VertexMain"];
		PipelineDesc.fragmentFunction = [Metal->Library newFunctionWithName:@"FragmentMain"];

		union metal_resource* Resource = GetMetalResource(Metal, Id);
		ASSERT(Resource && Resource->Type == MetalResource_VertexFormat);

		PipelineDesc.vertexDescriptor = Resource->VertexFormat.Descriptor;
		PipelineDesc.colorAttachments[0].pixelFormat = Metal->Layer.pixelFormat;

		// FIXME: We definitely don't want to create a new pipeline state each time.
		NSError* Error;
		id<MTLRenderPipelineState> PipelineState = [Metal->Device newRenderPipelineStateWithDescriptor:PipelineDesc error:&Error];

		if(!PipelineState)
			NSLog(@"FAILED TO CREATE PIPELINE STATE: %@", Error.localizedDescription);

		[Metal->RenderCommandEncoder setRenderPipelineState:PipelineState];
	}
}

static RENDERER_VERTEX_BUFFER_DATA(MetalVertexBufferData)
{
	UNUSED(Storage);
	@autoreleasepool
	{
		struct metal_renderer* Metal = Renderer->Data;
		union metal_resource* Resource = GetMetalResource(Metal, Id);

		if(!Resource)
			Resource = CreateMetalResource(Metal, MetalResource_VertexBuffer, Id);

		ASSERT(Resource->Type == MetalResource_VertexBuffer);

		Resource->VertexBuffer.Buffer = [Metal->Device newBufferWithBytes:Data length:Size options:MTLResourceStorageModePrivate];
	}
}

static RENDERER_SET_VERTEX_BUFFERS(MetalSetVertexBuffers)
{
	@autoreleasepool
	{
		struct metal_renderer* Metal = Renderer->Data;

		for(u32 i = 0; i < Count; ++i)
		{
			union metal_resource* Resource = GetMetalResource(Metal, Ids[i]);

			if(!Resource || Resource->Type != MetalResource_VertexBuffer)
			{
				DebugLog(Metal->Os, OsDebugMessage_Info, "Failed to set vertex buffer with id %u", Ids[i]);
				ASSERT(!"Invalid vertex buffer id");
				continue;
			}

			[Metal->RenderCommandEncoder setVertexBuffer:Resource->VertexBuffer.Buffer offset:0 atIndex:i];
		}
	}
}

static RENDERER_INDEX_BUFFER_DATA(MetalIndexBufferData)
{
	UNUSED(Renderer);
	UNUSED(Id);
	UNUSED(Data);
	UNUSED(Size);
	UNUSED(Storage);
}

static RENDERER_SET_INDEX_BUFFER(MetalSetIndexBuffer)
{
	UNUSED(Renderer);
	UNUSED(Id);
	UNUSED(Type);
}

static RENDERER_TEXTURE_DATA(MetalTextureData)
{

}

static RENDERER_SET_TRANSFORM(MetalSetTransform)
{

}

static RENDERER_FREE_RESOURCE(MetalFreeResource)
{
	@autoreleasepool
	{
		struct metal_renderer* Metal = Renderer->Data;
		FreeMetalResource(Metal, Id);
	}
}

static RENDERER_SET_MATERIAL(MetalSetMaterial)
{
	@autoreleasepool
	{
		UNUSED(Renderer);
		UNUSED(Material);
	}
}

static RENDERER_DRAW(MetalDraw)
{
	@autoreleasepool
	{
		struct metal_renderer* Metal = Renderer->Data;
		MTLPrimitiveType MetalPrimitive;

		switch(Primitive)
		{
		case RenderPrimitive_Points:
			MetalPrimitive = MTLPrimitiveTypePoint;
			break;
		case RenderPrimitive_Lines:
			MetalPrimitive = MTLPrimitiveTypeLine;
			break;
		case RenderPrimitive_LineStrip:
			MetalPrimitive = MTLPrimitiveTypeLineStrip;
			break;
		case RenderPrimitive_Triangles:
			MetalPrimitive = MTLPrimitiveTypeTriangle;
			break;
		case RenderPrimitive_TriangleStrip:
			MetalPrimitive = MTLPrimitiveTypeTriangleStrip;
			break;
		default:
			DebugLog(Metal->Os, OsDebugMessage_Info, "Unsupported primitive type '%i'", Primitive);
			return;
		}

		[Metal->RenderCommandEncoder drawPrimitives:MetalPrimitive vertexStart:FirstVertex vertexCount:VertexCount];
	}
}

static RENDERER_DRAW_INDEXED(MetalDrawIndexed)
{
	@autoreleasepool
	{
		UNUSED(Renderer);
		UNUSED(Primitive);
		UNUSED(FirstIndex);
		UNUSED(IndexCount);
	}
}

END_IGNORE_WARNINGS

static RENDERER_QUERY_INTERFACE(MetalQueryInterface)
{
	UNUSED(Renderer);
	UNUSED(Id);
	return NULL;
}

EXPORT INITIALIZE_RENDER_INTERFACE(InitializeRenderInterface)
{
	Renderer->RendererName = STR("Metal");
	INITIALIZE_RENDER_INTERFACE_FUNCTIONS(Metal);
}

