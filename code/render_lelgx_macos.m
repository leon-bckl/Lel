#include "render_lelgfx.h"

LELGFX_PLATFORM_INITIALIZE{
	ASSERT(PlatformWindow);
	LelGfx->PlatformWindow = (__bridge id)PlatformWindow;

	return true;
}

LELGFX_PLATFORM_SHUTDOWN{
	if(LelGfx->ColorBuffer){
		LelGfx->Platform->FreeMemory(LelGfx->ColorBuffer, LelGfx->Width * LelGfx->Height * sizeof(u32));
		LelGfx->ColorBuffer = NULL;
	}
}

LELGFX_PLATFORM_BEGIN_FRAME{
	NSRect WindowRect = [[LelGfx->PlatformWindow contentView] frame];

	LelGfx->Width = WindowRect.size.width;
	LelGfx->Height = WindowRect.size.height;

	return true;
}

LELGFX_PLATFORM_END_FRAME{
	UNUSED(LelGfx);
}

LELGFX_PLATFORM_PRESENT{
	CGContextRef Context = [[NSGraphicsContext currentContext] CGContext];

	if(!Context){
		LelGfx->PlatformWindow.contentView.needsDisplay = YES;

		return;
	}

	CGColorSpaceRef ColorSpace = CGColorSpaceCreateDeviceRGB();
	CGDataProviderRef Provider = CGDataProviderCreateWithData(NULL, LelGfx->ColorBuffer, LelGfx->Width * LelGfx->Height * 4, NULL);
	CGImageRef Image = CGImageCreate(LelGfx->Width,
	                                 LelGfx->Height,
	                                 8,
	                                 32,
	                                 LelGfx->Width * 4,
	                                 ColorSpace,
	                                 kCGImageAlphaNoneSkipFirst | kCGBitmapByteOrder32Little,
	                                 Provider,
	                                 NULL,
	                                 NO,
	                                 kCGRenderingIntentDefault);

	CGColorSpaceRelease(ColorSpace);
	CGDataProviderRelease(Provider);
	CGContextSetInterpolationQuality(Context, kCGInterpolationNone);
	CGContextDrawImage(Context, [[LelGfx->PlatformWindow contentView] frame], Image);
	CGImageRelease(Image);
}

#include "render_lelgfx.c"
