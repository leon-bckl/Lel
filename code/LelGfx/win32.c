#include "lelgfx.h"

LELGFX_PLATFORM_INITIALIZE{
	ASSERT(PlatformWindow);
	LelGfx->PlatformWindow = PlatformWindow;

	return true;
}

LELGFX_PLATFORM_SHUTDOWN{
	UNUSED(LelGfx);
}

LELGFX_PLATFORM_BEGIN_FRAME{
	UNUSED(LelGfx);
	return false;
}

LELGFX_PLATFORM_END_FRAME{
	UNUSED(LelGfx);
}

LELGFX_PLATFORM_PRESENT{
	UNUSED(LelGfx);
}

#include "lelgfx.c"

#ifdef NO_CRT
#include "../crt.c"
#endif
