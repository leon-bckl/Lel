#import "lel/render.h"

#import <AppKit/AppKit.h>
#import <Metal/Metal.h>
#import <QuartzCore/CAMetalLayer.h>
#import "lel/os.h"

static void DebugLog(const OsInterface* os, OsDebugMessageType type, const char* fmt, ...)
{
	char buffer[1024];
	va_list ap;
	va_start(ap, fmt);
	int len = vsnprintf(buffer, sizeof(buffer), fmt, ap);
	va_end(ap);

	if(len > 0)
	{
		if(len > (int)sizeof(buffer))
			len = sizeof(buffer);

		os->debugMessage(type, MakeString((const u8*)buffer, (usize)len));
	}
}

ENUM(MetalResourceType, u16){
	MetalResource_Invalid,
	MetalResource_VertexFormat,
	MetalResource_VertexBuffer
};

typedef u16 MetalResourceIndex;

#define COMMON_RESOURCE_DATA \
	struct{ \
		MetalResourceType type; \
		MetalResourceIndex     next; \
		RenderResourceId  id; \
	}

typedef union MetalResource MetalResource;
union MetalResource
{
	COMMON_RESOURCE_DATA;

	struct
	{
		COMMON_RESOURCE_DATA resourceData;
		MTLVertexDescriptor* descriptor;
	} vertexFormat;

	struct
	{
		COMMON_RESOURCE_DATA resourceData;
		id<MTLBuffer>        buffer;
	} vertexBuffer;
};

#define RESOURCE_LOOKUP_SIZE 2048

typedef struct MetalRenderer{
	const OsInterface*          os;
	NSView*                     view;
	CAMetalLayer*               layer;
	id<MTLDevice>               device;
	id<MTLCommandQueue>         commandQueue;
	id<MTLLibrary>              library;
	// Per frame
	MTLRenderPassDescriptor*    renderPassDescriptor;
	id<MTLCommandBuffer>        commandBuffer;
	id<CAMetalDrawable>         drawable;
	id<MTLRenderCommandEncoder> renderCommandEncoder;

	usize              memorySize;
	usize              usedMemory;
	MetalResourceIndex resourceLookup[RESOURCE_LOOKUP_SIZE];
	MetalResourceIndex firstFreeResource;
	MetalResource*     resources;
	MetalResourceIndex resourceCount;
} MetalRenderer;

static MetalResource* GetMetalResource(MetalRenderer* metal, RenderResourceId id)
{
	const u32 lookupIndex = (MetalResourceIndex)(id & (RESOURCE_LOOKUP_SIZE - 1));

	for(MetalResourceIndex index = metal->resourceLookup[lookupIndex]; index != 0; index = metal->resources[index].next)
	{
		if(metal->resources[index].id == id)
			return &metal->resources[index];
	}

	return NULL;
}

#define RESOURCE_ALLOC_COUNT 256

static void InitializeResources(MetalResource* resources, u32 count, MetalResourceIndex firstIndex)
{
	for(u32 i = 0; i < count; ++i)
	{
		resources[i].type = MetalResource_Invalid;
		resources[i].next = (MetalResourceIndex)(firstIndex + 1 + i);
	}

	resources[count - 1].next = 0;
}

static MetalResource* CreateMetalResource(MetalRenderer* metal, MetalResourceType type, RenderResourceId id)
{
	ASSERT(!GetMetalResource(metal, id));

	if(metal->firstFreeResource == 0)
	{
		MetalResource* firstNewResource = metal->resources + metal->resourceCount;
		const usize    commitSize       = RESOURCE_ALLOC_COUNT * sizeof(MetalResource);

		DebugLog(metal->os, OsDebugMessage_Info, "Committing %.2f kb of resource memory", (f32)commitSize / KILOBYTES(1));

		if(metal->usedMemory + commitSize > metal->memorySize || !metal->os->commitMemory(firstNewResource, commitSize))
		{
			DebugLog(metal->os, OsDebugMessage_Info, "Failed to commit resource memory");
			return NULL;
		}

		metal->usedMemory += commitSize;
		InitializeResources(firstNewResource, RESOURCE_ALLOC_COUNT, metal->resourceCount);
		metal->firstFreeResource = metal->resourceCount == 0 ? 1 : metal->resourceCount;
		metal->resourceCount += RESOURCE_ALLOC_COUNT;
	}

	ASSERT(metal->firstFreeResource > 0);

	const MetalResourceIndex resourceIndex = metal->firstFreeResource;
	const u32           lookupIndex   = (MetalResourceIndex)(id & (RESOURCE_LOOKUP_SIZE - 1));
	MetalResource*      resource      = &metal->resources[resourceIndex];

	metal->firstFreeResource = resource->next;
	resource->type = type;
	resource->next = metal->resourceLookup[resourceIndex];
	resource->id   = id;
	metal->resourceLookup[lookupIndex] = resourceIndex;

	return resource;
}

static void FreeMetalResource(MetalRenderer* metal, RenderResourceId id)
{
	const u32      lookupIndex = (MetalResourceIndex)(id & (RESOURCE_LOOKUP_SIZE - 1));
	MetalResource* resource    = NULL;

	for(MetalResourceIndex* index = &metal->resourceLookup[lookupIndex]; *index != 0; index = &metal->resources[*index].next)
	{
		if(metal->resources[*index].id == id)
		{
			resource = &metal->resources[*index];
			*index = resource->next;
			break;
		}
	}

	if(!resource)
		return;

	switch(resource->type)
	{
	case MetalResource_VertexFormat:
		resource->vertexFormat.descriptor = nil;
		break;
	case MetalResource_VertexBuffer:
		resource->vertexBuffer.buffer = nil;
		break;
	default:
		DebugLog(metal->os, OsDebugMessage_Info, "Invalid resource type");
		ASSERT(!"Invalid resource type");
	}

	resource->type = MetalResource_Invalid;
	resource->next = metal->firstFreeResource;
	metal->firstFreeResource = (MetalResourceIndex)((uptr)resource - (uptr)metal->resources) / sizeof(MetalResource);
}

static RENDERER_INITIALIZE(MetalInitialize)
{
	@autoreleasepool
	{
		if(memorySize < sizeof(MetalRenderer))
		{
			if(error)
				*error = STR("Unable to create metal renderer due to insufficient memory");

			return false;
		}

		NSWindow*      window = (__bridge NSWindow*)osWindow;
		ASSERT(window);
		MetalRenderer* metal  = memory;

		if(!os->commitMemory(metal, sizeof(*metal)))
		{
			if(error)
				*error = STR("Failed to commit memory");

			return false;
		}

		metal->os           = os;
		metal->view         = window.contentView;
		metal->device       = MTLCreateSystemDefaultDevice();
		metal->layer        = [CAMetalLayer new];
		metal->layer.frame  = window.contentView.frame;
		metal->layer.device = metal->device;
		metal->layer.pixelFormat = MTLPixelFormatBGRA8Unorm;
		metal->view.layer        = metal->layer;
		metal->view.wantsLayer   = YES;
		metal->commandQueue      = [metal->device newCommandQueue];
		renderer->data           = metal;
		metal->memorySize        = memorySize;

		usize resourceArrayOffset = ALIGN_UP(sizeof(*metal), ALIGNOF(MetalResource));

		metal->usedMemory      = resourceArrayOffset;
		metal->resources       = (MetalResource*)((u8*)memory + resourceArrayOffset);
		metal->resourceCount   = 0;
		metal->firstFreeResource = 0;

		NSError*  shaderError;
		NSString* shaderSource = @"struct vertex_input{\n"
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
		metal->library = [metal->device newLibraryWithSource:shaderSource options:nil error:&shaderError];

		if(!metal->library)
			NSLog(@"FAILED TO CREATE SHADER LIBRARY: %@", shaderError.localizedDescription);

		DebugLog(metal->os, OsDebugMessage_Info, "Metal device: %s", metal->device.name.UTF8String);

		return true;
	}
}

static RENDERER_SHUTDOWN(MetalShutdown)
{
	MetalRenderer* metal = renderer->data;

	for(u32 i = 0; i < RESOURCE_LOOKUP_SIZE; ++i)
	{
		while(metal->resourceLookup[i] != 0)
			FreeMetalResource(metal, metal->resources[metal->resourceLookup[i]].id);
	}

	metal->view                 = nil;
	metal->layer                = nil;
	metal->device               = nil;
	metal->commandQueue         = nil;
	metal->library              = nil;
	metal->renderPassDescriptor = nil;
	metal->commandBuffer        = nil;
	metal->drawable             = nil;
	metal->renderCommandEncoder = nil;
	renderer->data              = NULL;
}

static RENDERER_BEGIN_FRAME(MetalBeginFrame)
{
	@autoreleasepool
	{
		if(width == 0 || height == 0 || scaleFactor <= 0.0f)
			return false;

		MetalRenderer* metal = renderer->data;

		if(metal->layer.drawableSize.width != width || metal->layer.drawableSize.height != height)
			metal->layer.drawableSize = NSMakeSize((f32)width * scaleFactor, (f32)height * scaleFactor);

		if(metal->layer.contentsScale != scaleFactor)
			metal->layer.contentsScale = scaleFactor;

		metal->drawable = [metal->layer nextDrawable];

		if(!metal->drawable)
			return false;

		metal->commandBuffer        = metal->commandQueue.commandBuffer;
		metal->renderPassDescriptor = [MTLRenderPassDescriptor new];
		metal->renderPassDescriptor.colorAttachments[0].texture     = metal->drawable.texture;
		metal->renderPassDescriptor.colorAttachments[0].loadAction  = MTLLoadActionLoad;
		metal->renderPassDescriptor.colorAttachments[0].storeAction = MTLStoreActionStore;
		metal->renderCommandEncoder = [metal->commandBuffer renderCommandEncoderWithDescriptor:metal->renderPassDescriptor];

		return true;
	}
}

static RENDERER_END_FRAME(MetalEndFrame)
{
	@autoreleasepool
	{
		MetalRenderer* metal = renderer->data;
		[metal->renderCommandEncoder endEncoding];
		[metal->commandBuffer commit];
	}
}

static RENDERER_PRESENT(MetalPresent)
{
	@autoreleasepool
	{
		MetalRenderer* metal = renderer->data;
		[metal->commandBuffer presentDrawable:metal->drawable];
	}
}

static RENDERER_CLEAR(MetalClear)
{
	@autoreleasepool
	{
		UNUSED(clearDepth);
		UNUSED(depth);
		UNUSED(clearStencil);
		UNUSED(stencil);

		if(clearColor)
		{
			MetalRenderer* metal = renderer->data;
			[metal->renderCommandEncoder endEncoding];
			metal->renderPassDescriptor.colorAttachments[0].loadAction  = MTLLoadActionClear;
			metal->renderPassDescriptor.colorAttachments[0].storeAction = MTLStoreActionStore;
			metal->renderPassDescriptor.colorAttachments[0].clearColor  = MTLClearColorMake(color.r / 255.0, color.g / 255.0, color.b / 255.0, color.a / 255.0);
			metal->renderCommandEncoder = [metal->commandBuffer renderCommandEncoderWithDescriptor:metal->renderPassDescriptor];
		}
	}
}

BEGIN_IGNORE_WARNINGS

static RENDERER_DEFINE_VERTEX_FORMAT(MetalDefineVertexFormat)
{
	@autoreleasepool
	{
		MetalRenderer* metal    = renderer->data;
		MetalResource* resource = GetMetalResource(metal, id);

		if(resource)
		{
			if(resource->type != MetalResource_VertexFormat)
			{
				DebugLog(metal->os, OsDebugMessage_Info, "Id %u does not refer to a vertex format", id);
				ASSERT(!"Id does not refer to a vertex format");
				return false;
			}

			resource->vertexFormat.descriptor = nil;
		}
		else
		{
			resource = CreateMetalResource(metal, MetalResource_VertexFormat, id);

			if(!resource)
				return false;
		}

		MTLVertexDescriptor* descriptor = [MTLVertexDescriptor new];

		for(u32 i = 0; i < desc->componentCount; ++i)
		{
			MTLVertexFormat     format;
			VertexComponentType componentType = desc->components[i].type;

			switch(componentType)
			{
			case VertexComponent_Position:
			case VertexComponent_Normal:
				format = MTLVertexFormatFloat3;
				break;
			case VertexComponent_Color:
				format = MTLVertexFormatUInt;
				break;
			case VertexComponent_TexCoord2D:
				format = MTLVertexFormatFloat2;
				break;
			case VertexComponent_TexCoord3D:
				format = MTLVertexFormatFloat3;
				break;
			default:
				DebugLog(metal->os, OsDebugMessage_Info, "Invalid vertex component type: %i", desc->components[i].type);
				ASSERT(!"Invalid vertex component type");
				return;
			}

			u32 bufferIndex = desc->components[i].bufferIndex;
			descriptor.attributes[componentType].format      = format;
			descriptor.attributes[componentType].offset      = desc->components[i].offset;
			descriptor.attributes[componentType].bufferIndex = bufferIndex;
			descriptor.layouts[bufferIndex].stride           = desc->components[i].stride;
			descriptor.layouts[bufferIndex].stepRate         = 1;
			descriptor.layouts[bufferIndex].stepFunction     = MTLVertexStepFunctionPerVertex;
		}

		resource->vertexFormat.descriptor = descriptor;

		return true;
	}
}

static RENDERER_SET_VERTEX_FORMAT(MetalSetVertexFormat)
{
	@autoreleasepool
	{
		MetalRenderer*           metal       = renderer->data;
		MTLRenderPipelineDescriptor* pipelineDesc = [MTLRenderPipelineDescriptor new];
		pipelineDesc.vertexFunction   = [metal->library newFunctionWithName:@"VertexMain"];
		pipelineDesc.fragmentFunction = [metal->library newFunctionWithName:@"FragmentMain"];

		MetalResource* resource = GetMetalResource(metal, id);
		ASSERT(resource && resource->type == MetalResource_VertexFormat);

		pipelineDesc.vertexDescriptor               = resource->vertexFormat.descriptor;
		pipelineDesc.colorAttachments[0].pixelFormat = metal->layer.pixelFormat;

		// FIXME: We definitely don't want to create a new pipeline state each time.
		NSError*                          nsError;
		NSObject<MTLRenderPipelineState>* pipelineState = [metal->device newRenderPipelineStateWithDescriptor:pipelineDesc error:&nsError];

		if(!pipelineState)
			NSLog(@"FAILED TO CREATE PIPELINE STATE: %@", nsError.localizedDescription);

		[metal->renderCommandEncoder setRenderPipelineState:pipelineState];
	}
}

static RENDERER_VERTEX_BUFFER_DATA(MetalVertexBufferData)
{
	UNUSED(storage);
	@autoreleasepool
	{
		MetalRenderer* metal    = renderer->data;
		MetalResource* resource = GetMetalResource(metal, id);

		if(!resource)
			resource = CreateMetalResource(metal, MetalResource_VertexBuffer, id);

		ASSERT(resource->type == MetalResource_VertexBuffer);

		resource->vertexBuffer.buffer = [metal->device newBufferWithBytes:data length:size options:MTLResourceStorageModePrivate];
	}
}

static RENDERER_SET_VERTEX_BUFFERS(MetalSetVertexBuffers)
{
	@autoreleasepool
	{
		MetalRenderer* metal = renderer->data;

		for(u32 i = 0; i < count; ++i)
		{
			MetalResource* resource = GetMetalResource(metal, ids[i]);

			if(!resource || resource->type != MetalResource_VertexBuffer)
			{
				DebugLog(metal->os, OsDebugMessage_Info, "Failed to set vertex buffer with id %u", ids[i]);
				ASSERT(!"Invalid vertex buffer id");
				continue;
			}

			[metal->renderCommandEncoder setVertexBuffer:resource->vertexBuffer.buffer offset:0 atIndex:i];
		}
	}
}

static RENDERER_INDEX_BUFFER_DATA(MetalIndexBufferData)
{
	UNUSED(renderer);
	UNUSED(id);
	UNUSED(data);
	UNUSED(size);
	UNUSED(storage);
}

static RENDERER_SET_INDEX_BUFFER(MetalSetIndexBuffer)
{
	UNUSED(renderer);
	UNUSED(id);
	UNUSED(type);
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
		MetalRenderer* metal = renderer->data;
		FreeMetalResource(metal, id);
	}
}

static RENDERER_SET_MATERIAL(MetalSetMaterial)
{
	@autoreleasepool
	{
		UNUSED(renderer);
		UNUSED(material);
	}
}

static RENDERER_DRAW(MetalDraw)
{
	@autoreleasepool
	{
		MetalRenderer*   metal         = renderer->data;
		MTLPrimitiveType metalPrimitive;

		switch(primitive)
		{
		case RenderPrimitive_Points:
			metalPrimitive = MTLPrimitiveTypePoint;
			break;
		case RenderPrimitive_Lines:
			metalPrimitive = MTLPrimitiveTypeLine;
			break;
		case RenderPrimitive_LineStrip:
			metalPrimitive = MTLPrimitiveTypeLineStrip;
			break;
		case RenderPrimitive_Triangles:
			metalPrimitive = MTLPrimitiveTypeTriangle;
			break;
		case RenderPrimitive_TriangleStrip:
			metalPrimitive = MTLPrimitiveTypeTriangleStrip;
			break;
		default:
			DebugLog(metal->os, OsDebugMessage_Info, "Unsupported primitive type '%i'", primitive);
			return;
		}

		[metal->renderCommandEncoder drawPrimitives:metalPrimitive vertexStart:firstVertex vertexCount:vertexCount];
	}
}

static RENDERER_DRAW_INDEXED(MetalDrawIndexed)
{
	@autoreleasepool
	{
		UNUSED(renderer);
		UNUSED(primitive);
		UNUSED(firstIndex);
		UNUSED(indexCount);
	}
}

END_IGNORE_WARNINGS

static RENDERER_QUERY_INTERFACE(MetalQueryInterface)
{
	UNUSED(renderer);
	UNUSED(id);
	return NULL;
}

EXPORT INITIALIZE_RENDER_INTERFACE(InitializeRenderInterface)
{
	INITIALIZE_RENDER_INTERFACE_FUNCTIONS(Metal, "Metal");
}
