#ifndef LEL_BITMAP_INCLUDED
#define LEL_BITMAP_INCLUDED

#include "global.h"

BEGIN_API

/*
 * Conversion between different pixel formats and loading pixel data from supported file formats.
 */

/* NOTE: Keep in sync with texture_format in render.h */
ENUM(bitmap_format, u32){
	BitmapFormat_L8,
	BitmapFormat_RGB5,
	BitmapFormat_RGB8,
	BitmapFormat_RGBA8
};

struct bitmap_info{
	u32                Width;
	u32                Height;
	enum_bitmap_format Format;
};

INLINE usize BitmapDataSize(const struct bitmap_info* Bitmap)
{
	usize BytesPerPixel;

	switch(Bitmap->Format)
	{
	case BitmapFormat_L8:
		BytesPerPixel = 1;
		break;
	case BitmapFormat_RGB5:
		BytesPerPixel = 2;
		break;
	case BitmapFormat_RGB8:
		BytesPerPixel = 3;
		break;
	case BitmapFormat_RGBA8:
		BytesPerPixel = 4;
		break;
	default:
		ASSERT(!"Invalid bitmap format");
		return 0;
	}

	return Bitmap->Width * Bitmap->Height * BytesPerPixel;
}

API b32 CALL BitmapGetInfo(const void* Data, usize Size, struct bitmap_info* Bitmap);
API void CALL BitmapLoad(const void* Data, usize Size, void* Dest);

END_API

#endif /* LEL_BITMAP_INCLUDED */
