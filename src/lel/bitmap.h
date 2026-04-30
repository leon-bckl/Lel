#ifndef LEL_BITMAP_H
#define LEL_BITMAP_H

#include "global.h"

BEGIN_API

/*
 * Conversion between different pixel formats and loading pixel data from supported file formats.
 */

/* NOTE: Keep in sync with RenderTextureFormat in render.h */
ENUM(BitmapFormat, u32){
	BitmapFormat_L8,
	BitmapFormat_RGB5,
	BitmapFormat_RGB8,
	BitmapFormat_RGBA8
};

typedef struct BitmapInfo{
	u32          width;
	u32          height;
	BitmapFormat format;
} BitmapInfo;

API usize CALL BitmapPixelDataSize(const BitmapInfo* bitmap);
API b32   CALL BitmapGetInfo(const void* data, usize size, BitmapInfo* bitmap);
API void  CALL BitmapLoad(const void* data, usize size, void* dest);

END_API

#endif /* LEL_BITMAP_H */
