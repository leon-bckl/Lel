#include "lel/render.h"

BEGIN_IGNORE_WARNINGS

static RENDERER_STARTUP(MetalStartup){
	return true;
}

static RENDERER_SHUTDOWN(MetalShutdown){

}

static RENDERER_BEGIN_FRAME(MetalBeginFrame){
	return true;
}

static RENDERER_END_FRAME(MetalEndFrame){

}

static RENDERER_PRESENT(MetalPresent){

}

static RENDERER_GET_FULLSCREEN_MODE(MetalGetFullscreenMode){
	return Fullscreen_None;
}

static RENDERER_SET_FULLSCREEN_MODE(MetalSetFullscreenMode){

}

static RENDERER_RESOLUTION(MetalResolution){

}

static RENDERER_FLUSH_RESOURCES(MetalFlushResources){

}

static RENDERER_CLEAR(MetalClear){

}

static RENDERER_SET_INDEX_BUFFER(MetalSetIndexBuffer){

}

static RENDERER_SET_VERTEX_BUFFERS(MetalSetVertexBuffers){

}

static RENDERER_DRAW(MetalDraw){

}

static RENDERER_DRAW_INDEXED(MetalDrawIndexed){

}

END_IGNORE_WARNINGS

EXPORT INITIALIZE_RENDER_INTERFACE(InitializeRenderInterface){
	Renderer->RendererName      = STR("Metal");
	Renderer->Startup           = MetalStartup;
	Renderer->Shutdown          = MetalShutdown;
	Renderer->BeginFrame        = MetalBeginFrame;
	Renderer->EndFrame          = MetalEndFrame;
	Renderer->Present           = MetalPresent;
	Renderer->FullscreenMode    = MetalGetFullscreenMode;
	Renderer->SetFullscreenMode = MetalSetFullscreenMode;
	Renderer->Resolution        = MetalResolution;
	Renderer->FlushResources    = MetalFlushResources;
	Renderer->Clear             = MetalClear;
	Renderer->SetIndexBuffer    = MetalSetIndexBuffer;
	Renderer->SetVertexBuffers  = MetalSetVertexBuffers;
	Renderer->Draw              = MetalDraw;
	Renderer->DrawIndexed       = MetalDrawIndexed;
}
