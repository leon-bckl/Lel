#ifndef LEL_BITMAP_H
#define LEL_BITMAP_H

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

API usize CALL BitmapPixelDataSize(const struct bitmap_info* Bitmap);
API b32   CALL BitmapInfo(const void* Data, usize Size, struct bitmap_info* Bitmap);
API void  CALL BitmapLoad(const void* Data, usize Size, void* Dest);

END_API

#endif /* LEL_BITMAP_H */
