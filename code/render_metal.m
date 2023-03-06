#import "lel/render.h"

#import "lel/memory.h"
#import "lel/platform.h"
#import "lel/string.c"
#import <AppKit/AppKit.h>
#import <Metal/Metal.h>
#import <QuartzCore/CAMetalLayer.h>

@interface MetalRenderer : NSObject

@end

@implementation MetalRenderer{
	struct memory_arena* arena;
	NSView* view;
	CAMetalLayer* layer;
	id<MTLDevice> device;
	id<MTLCommandQueue> commandQueue;
	// Per frame
	MTLRenderPassDescriptor* renderPassDescriptor;
	id<MTLCommandBuffer> commandBuffer;
	id<CAMetalDrawable> drawable;
	id<MTLRenderCommandEncoder> renderCommandEncoder;
}

- (instancetype)initWithWindow:(NSWindow*)window andMemory:(struct memory_arena*)memory {
	ASSERT(window);

	self = [super init];

	if(!self)
		return nil;

	self->arena = memory;
	self->view = window.contentView;
	self->device = MTLCreateSystemDefaultDevice();
	self->layer = [CAMetalLayer new];
	self->layer.frame = window.contentView.frame;
	self->layer.device = self->device;
	self->layer.pixelFormat = MTLPixelFormatBGRA8Unorm;
	self->view.layer = self->layer;
	self->view.wantsLayer = YES;
	self->commandQueue = [self->device newCommandQueue];

	return self;
}

- (void)dealloc {
	if(self->view.layer == self->layer)
		self->view.layer = nil;
}

- (void)shutdown {

}

- (b32)beginFrame {
	self->drawable = [self->layer nextDrawable];

	if(!self->drawable)
		return false;

	self->commandBuffer = self->commandQueue.commandBuffer;
	self->renderPassDescriptor = [MTLRenderPassDescriptor new];
	self->renderPassDescriptor.colorAttachments[0].texture = self->drawable.texture;
	self->renderPassDescriptor.colorAttachments[0].loadAction = MTLLoadActionDontCare;
	self->renderPassDescriptor.colorAttachments[0].storeAction = MTLStoreActionStore;
	self->renderCommandEncoder = [self->commandBuffer renderCommandEncoderWithDescriptor:self->renderPassDescriptor];

	return true;
}

- (void)endFrame {
	[self->renderCommandEncoder endEncoding];
	[self->commandBuffer commit];
}

- (void)present {
	[self->commandBuffer presentDrawable:self->drawable];
}

- (void)clearColor:(struct rgba_color)Color {
	[self->renderCommandEncoder endEncoding];
	self->renderPassDescriptor.colorAttachments[0].loadAction = MTLLoadActionClear;
	self->renderPassDescriptor.colorAttachments[0].storeAction = MTLStoreActionStore;
	self->renderPassDescriptor.colorAttachments[0].clearColor = MTLClearColorMake(Color.R / 255.0, Color.G / 255.0, Color.B / 255.0, Color.A / 255.0);
	self->renderCommandEncoder = [self->commandBuffer renderCommandEncoderWithDescriptor:self->renderPassDescriptor];
}
@end

static RENDERER_STARTUP(MetalStartup){
	ASSERT(PlatformWindow);
	ASSERT(Memory);

	if(!Memory){
		if(Error)
			*Error = STR("Metal renderer was initialized without usable memory");

		return false;
	}

	NSWindow* Window = (__bridge NSWindow*)PlatformWindow;
	MetalRenderer* Metal = [[MetalRenderer alloc] initWithWindow:Window andMemory:Memory];

	if(!Metal){
		if(Error)
			*Error = STR("Unable to create metal renderer");

		return false;
	}

	Renderer->Data = (__bridge_retained void*)Metal;

	return true;
}

static RENDERER_SHUTDOWN(MetalShutdown){
		MetalRenderer* Metal = (__bridge_transfer MetalRenderer*)Renderer->Data;
		[Metal shutdown];
		Metal = nil;
		Renderer->Data = NULL;
}

static RENDERER_BEGIN_FRAME(MetalBeginFrame){
	MetalRenderer* Metal = (__bridge MetalRenderer*)Renderer->Data;
	return [Metal beginFrame];
}

BEGIN_IGNORE_WARNINGS

static RENDERER_END_FRAME(MetalEndFrame){
	MetalRenderer* Metal = (__bridge MetalRenderer*)Renderer->Data;
	[Metal endFrame];
}

static RENDERER_PRESENT(MetalPresent){
	MetalRenderer* Metal = (__bridge MetalRenderer*)Renderer->Data;
	[Metal present];
}

static RENDERER_CLEAR(MetalClear){
	UNUSED(ClearColor);
	UNUSED(ClearDepth);
	UNUSED(Depth);
	UNUSED(ClearStencil);
	UNUSED(Stencil);
	MetalRenderer* Metal = (__bridge MetalRenderer*)Renderer->Data;
	[Metal clearColor:Color];
}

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
	Renderer->Startup            = MetalStartup;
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

