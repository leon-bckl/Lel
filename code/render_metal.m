#import "lel/render.h"

#import <AppKit/AppKit.h>
#import <Metal/Metal.h>
#import <QuartzCore/CAMetalLayer.h>
#import "lel/platform.h"

struct metal_renderer{
	NSView* View;
	CAMetalLayer* Layer;
	id<MTLDevice> Device;
	id<MTLCommandQueue> CommandQueue;
	// Per frame
	MTLRenderPassDescriptor* RenderPassDescriptor;
	id<MTLCommandBuffer> CommandBuffer;
	id<CAMetalDrawable> Drawable;
	id<MTLRenderCommandEncoder> RenderCommandEncoder;
};

static RENDERER_INITIALIZE(MetalInitialize){
	if(MemorySize < sizeof(struct metal_renderer)){
		if(Error)
			*Error = STR("Unable to create metal renderer due to insufficient memory");

		return false;
	}

	NSWindow* Window = (__bridge NSWindow*)PlatformWindow;
	ASSERT(Window);
	struct metal_renderer* Metal = Memory;

	Platform->CommitMemory(Metal, sizeof(*Metal));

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

	return true;
}

static RENDERER_SHUTDOWN(MetalShutdown){
	struct metal_renderer* Metal = Renderer->Data;
	Metal->View = nil;
	Metal->Layer = nil;
	Metal->Device = nil;
	Metal->CommandQueue = nil;
	Metal->RenderPassDescriptor = nil;
	Metal->CommandBuffer = nil;
	Metal->Drawable = nil;
	Metal->RenderCommandEncoder = nil;
	Renderer->Data = NULL;
}

static RENDERER_BEGIN_FRAME(MetalBeginFrame){
	if(Width == 0 || Height == 0)
		return false;

	struct metal_renderer* Metal = Renderer->Data;
	Metal->Drawable = [Metal->Layer nextDrawable];

	if(!Metal->Drawable)
		return false;

	Metal->CommandBuffer = Metal->CommandQueue.commandBuffer;
	Metal->RenderPassDescriptor = [MTLRenderPassDescriptor new];
	Metal->RenderPassDescriptor.colorAttachments[0].texture = Metal->Drawable.texture;
	Metal->RenderPassDescriptor.colorAttachments[0].loadAction = MTLLoadActionDontCare;
	Metal->RenderPassDescriptor.colorAttachments[0].storeAction = MTLStoreActionStore;
	Metal->RenderCommandEncoder = [Metal->CommandBuffer renderCommandEncoderWithDescriptor:Metal->RenderPassDescriptor];

	return true;
}

static RENDERER_END_FRAME(MetalEndFrame){
	struct metal_renderer* Metal = Renderer->Data;
	[Metal->RenderCommandEncoder endEncoding];
	[Metal->CommandBuffer commit];
}

static RENDERER_PRESENT(MetalPresent){
	struct metal_renderer* Metal = Renderer->Data;
	[Metal->CommandBuffer presentDrawable:Metal->Drawable];
}

static RENDERER_CLEAR(MetalClear){
	UNUSED(ClearColor);
	UNUSED(ClearDepth);
	UNUSED(Depth);
	UNUSED(ClearStencil);
	UNUSED(Stencil);

	if(ClearColor){
		struct metal_renderer* Metal = Renderer->Data;
		[Metal->RenderCommandEncoder endEncoding];
		Metal->RenderPassDescriptor.colorAttachments[0].loadAction = MTLLoadActionClear;
		Metal->RenderPassDescriptor.colorAttachments[0].storeAction = MTLStoreActionStore;
		Metal->RenderPassDescriptor.colorAttachments[0].clearColor = MTLClearColorMake(Color.R / 255.0, Color.G / 255.0, Color.B / 255.0, Color.A / 255.0);
		Metal->RenderCommandEncoder = [Metal->CommandBuffer renderCommandEncoderWithDescriptor:Metal->RenderPassDescriptor];
	}
}

BEGIN_IGNORE_WARNINGS

static RENDERER_INDEX_BUFFER_DATA(MetalIndexBufferData){

}

static RENDERER_SET_INDEX_BUFFER(MetalSetIndexBuffer){

}

static RENDERER_DEFINE_VERTEX_FORMAT(MetalDefineVertexFormat){

}

static RENDERER_SET_VERTEX_FORMAT(MetalSetVertexFormat){

}

static RENDERER_VERTEX_BUFFER_DATA(MetalVertexBufferData){

}

static RENDERER_SET_VERTEX_BUFFERS(MetalSetVertexBuffers){

}

static RENDERER_DRAW(MetalDraw){

}

static RENDERER_DRAW_INDEXED(MetalDrawIndexed){

}

END_IGNORE_WARNINGS

static RENDERER_QUERY_INTERFACE(MetalQueryInterface){
	UNUSED(Renderer);
	UNUSED(Id);
	return NULL;
}

EXPORT INITIALIZE_RENDER_INTERFACE(InitializeRenderInterface){
	Renderer->RendererName       = STR("Metal");
	Renderer->Initialize         = MetalInitialize;
	Renderer->Shutdown           = MetalShutdown;
	Renderer->BeginFrame         = MetalBeginFrame;
	Renderer->EndFrame           = MetalEndFrame;
	Renderer->Present            = MetalPresent;
	Renderer->Clear              = MetalClear;
	Renderer->IndexBufferData    = MetalIndexBufferData;
	Renderer->SetIndexBuffer     = MetalSetIndexBuffer;
	Renderer->DefineVertexFormat = MetalDefineVertexFormat;
	Renderer->VertexBufferData   = MetalVertexBufferData;
	Renderer->SetVertexBuffers   = MetalSetVertexBuffers;
	Renderer->Draw               = MetalDraw;
	Renderer->DrawIndexed        = MetalDrawIndexed;
	Renderer->QueryInterface     = MetalQueryInterface;
}

