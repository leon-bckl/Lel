#include "bitmap.h"

/*
 * Tga
 */

typedef u8 TgaByte;

ENUM(TgaImageType, TgaByte){
	TgaImageType_None               = 0,
	TgaImageType_ColorMapped        = 1,
	TgaImageType_TrueColor          = 2,
	TgaImageType_Monochrome         = 3,
	TgaImageType_ColorMappedEncoded = 9,
	TgaImageType_TrueColorEncoded   = 10,
	TgaImageType_MonochromeEncoded  = 11
};

static b32 tga_has_color_map(TgaImageType type)
{
	return type == TgaImageType_ColorMapped || type == TgaImageType_ColorMappedEncoded;
}

static b32 tga_is_rle(TgaImageType type)
{
	return type == TgaImageType_ColorMappedEncoded ||
	       type == TgaImageType_TrueColorEncoded ||
	       type == TgaImageType_MonochromeEncoded;
}

typedef struct{ /* To avoid having to mess with structure packing */
	u8 lo;
	u8 hi;
} TgaWord;

#define TGA_WORD16(w) ((u16)((w).hi << 8 | (w).lo))

typedef struct
{
  TgaByte idLength;
  TgaByte colorMapType;
  TgaByte imageType;
  TgaWord cMapStart;
  TgaWord cMapLength;
  TgaByte cMapDepth;
  TgaWord xOffset;
  TgaWord yOffset;
  TgaWord width;
  TgaWord height;
  TgaByte pixelDepth;
  TgaByte imageDescriptor;
} TgaHeader;

STATIC_ASSERT(sizeof(TgaHeader) == 18, TgaHeaderSize);

ENUM(TgaOrigin, u32){
	TgaOrigin_BottomLeft,
	TgaOrigin_BottomRight,
	TgaOrigin_TopLeft,
	TgaOrigin_TopRight
};

static TgaOrigin tga_get_origin(const TgaHeader* header)
{
	if((header->imageDescriptor & 0x30) == 0x20)
		return TgaOrigin_TopLeft;

	if((header->imageDescriptor & 0x30) == 0x0)
		return TgaOrigin_BottomLeft;

	if((header->imageDescriptor & 0x30) == 0x30)
		return TgaOrigin_TopRight;

	return TgaOrigin_BottomRight;
}

static b32 tga_is_valid(const void* data, usize size)
{
	if(size < sizeof(TgaHeader))
		return false;

	const TgaHeader* header = data;

	if(sizeof(TgaHeader) + header->idLength >= size)
		return false;

	if(header->colorMapType > 1)
		return false;

	switch(header->imageType)
	{
	case TgaImageType_ColorMapped:
	case TgaImageType_TrueColor:
	case TgaImageType_Monochrome:
	case TgaImageType_ColorMappedEncoded:
	case TgaImageType_TrueColorEncoded:
	case TgaImageType_MonochromeEncoded:
		break;
	default:
		return false;
	}

	if(tga_has_color_map(header->imageType))
	{
		if(header->colorMapType == 0)
			return false;

		if(header->cMapDepth != 8 && header->cMapDepth != 16 && header->cMapDepth != 24 && header->cMapDepth != 32)
			return false;

		if(header->pixelDepth != 8) // Only support 8-bit palette indices
			return false;
	}
	else if(header->pixelDepth != 8 && header->pixelDepth != 16 && header->pixelDepth != 24 && header->pixelDepth != 32)
	{
		return false;
	}

	return true;
}

static b32 tga_info(const void* data, usize size, BitmapInfo* bitmap)
{
	if(!tga_is_valid(data, size))
		return false;

	const TgaHeader* header = data;
	bitmap->width = TGA_WORD16(header->width);
	bitmap->height = TGA_WORD16(header->height);

	u32 pixelDepth;

	if(tga_has_color_map(header->imageType))
		pixelDepth = header->cMapDepth;
	else
		pixelDepth = header->pixelDepth;

	switch(pixelDepth)
	{
	case 8:
		bitmap->format = BitmapFormat_L8;
		break;
	case 16:
		bitmap->format = BitmapFormat_RGB5;
		break;
	case 24:
		bitmap->format = BitmapFormat_RGB8;
		break;
	case 32:
		bitmap->format = BitmapFormat_RGBA8;
		break;
	default:
		return false;
	}

	return true;
}

FORCE_INLINE void tga_copy_pixel16(const u8* src, u8* dest, u8 alphaBit)
{
	const u8 a = (u8)(src[1] >> 7 | alphaBit);
	const u8 r = (u8)((src[1] >> 2) & 0x1F);
	const u8 g = (u8)(((src[1] & 0x3) << 3) | ((src[0] >> 5) & 0x7));
	const u8 b = (u8)(src[0] & 0x1F);

	dest[1] = (u8)((r << 3) | (g >> 2));
	dest[0] = (u8)((g << 6) | (b << 1) | a);
}

FORCE_INLINE void tga_copy_pixel24(const u8* src, u8* dest)
{
	dest[0] = src[2];
	dest[1] = src[1];
	dest[2] = src[0];
}

FORCE_INLINE void tga_copy_pixel32(const u8* src, u8* dest)
{
	dest[0] = src[2];
	dest[1] = src[1];
	dest[2] = src[0];
	dest[3] = src[3];
}

static void tga_decode(const void* data, usize size, void* buffer)
{
	UNUSED(size); // TODO: Perform bounds check
	const TgaHeader* header = data;

	const TgaOrigin origin   = tga_get_origin(header);
	const u32       width    = TGA_WORD16(header->width);
	const u32       height   = TGA_WORD16(header->height);
	const u8        alphaBit = (header->imageDescriptor & 0xF) == 0; // Only used for 16-bit images

	u32 srcXStart = 0;
	u32 srcYStart = 0;
	i32 srcXStep = 1;
	i32 srcYStep = 1;

	if(origin == TgaOrigin_BottomLeft)
	{
		srcYStart = height - 1;
		srcYStep = -1;
	}
	else if(origin == TgaOrigin_TopRight)
	{
		srcXStart = width - 1;
		srcXStep = -1;
	}
	else if(origin == TgaOrigin_BottomRight)
	{
		srcXStart = width - 1;
		srcXStep = -1;
		srcYStart = height - 1;
		srcYStep = -1;
	}

	const u8* pixels = (u8*)header + sizeof(*header) + header->idLength + (header->colorMapType == 1 ? TGA_WORD16(header->cMapLength) * header->cMapDepth / 8 : 0);

	// TODO: Support RLE with an origin other than top left
	if(tga_is_rle(header->imageType))
	{
		if(!tga_has_color_map(header->imageType))
		{
			const u8*   src           = pixels;
			const usize pixelCount    = width * height;
			const u8    bytesPerPixel = header->pixelDepth / 8;

			u8*   dest  = buffer;
			usize count = 0;

			while(count < pixelCount)
			{
				const u8 current = *src;
				const u8 length  = (current & 0x7f) + 1;
				++src;
				count += length;

				if(current & 0x80)
				{
					switch(bytesPerPixel)
					{
					case 1:
						for(u8 i = 0; i < length; ++i)
						{
							*dest = *src;
							++dest;
						}

						break;
					case 2:
						for(u8 i = 0; i < length; ++i)
						{
							tga_copy_pixel16(src, dest, alphaBit);
							dest += 2;
						}

						break;
					case 3:
						for(u8 i = 0; i < length; ++i)
						{
							tga_copy_pixel24(src, dest);
							dest += 3;
						}

						break;
					case 4:
						for(u8 i = 0; i < length; ++i)
						{
							tga_copy_pixel32(src, dest);
							dest += 4;
						}

						break;
					default:
						return;
					}

					src += bytesPerPixel;
				}
				else
				{
					switch(bytesPerPixel)
					{
					case 1:
						for(u8 i = 0; i < length; ++i)
						{
							*dest = *src;
							++src;
							++dest;
						}

						break;
					case 2:
						for(u8 i = 0; i < length; ++i)
						{
							tga_copy_pixel16(src, dest, alphaBit);
							src += 2;
							dest += 2;
						}

						break;
					case 3:
						for(u8 i = 0; i < length; ++i)
						{
							tga_copy_pixel24(src, dest);
							src += 3;
							dest += 3;
						}

						break;
					case 4:
						for(u8 i = 0; i < length; ++i)
						{
							tga_copy_pixel32(src, dest);
							src += 4;
							dest += 4;
						}

						break;
					default:
						return;
					}
				}
			}
		}
		else
		{
			const u8*   src           = pixels;
			const u8*   colorMap      = (u8*)header + sizeof(*header) + header->idLength;
			const u8    bytesPerPixel = header->cMapDepth / 8;
			const usize pixelCount    = width * height;

			u8*   dest  = buffer;
			usize count = 0;

			while(count < pixelCount)
			{
				const u8 current = *src;
				const u8 length  = (current & 0x7f) + 1;
				++src;
				count += length;

				if(current & 0x80)
				{
					switch(bytesPerPixel)
					{
					case 2:
						for(u8 i = 0; i < length; ++i)
						{
							tga_copy_pixel16(colorMap + *src * 2, dest, alphaBit);
							dest += 2;
						}

						break;
					case 3:
						for(u8 i = 0; i < length; ++i)
						{
							tga_copy_pixel24(colorMap + *src * 3, dest);
							dest += 3;
						}

						break;
					case 4:
						for(u8 i = 0; i < length; ++i)
						{
							tga_copy_pixel32(colorMap + *src * 4, dest);
							dest += 4;
						}

						break;
					default:
						return;
					}

					++src;
				}
				else
				{
					switch(bytesPerPixel)
					{
					case 2:
						for(u8 i = 0; i < length; ++i)
						{
							tga_copy_pixel16(colorMap + *src * 2, dest, alphaBit);
							++src;
							dest += 2;
						}

						break;
					case 3:
						for(u8 i = 0; i < length; ++i)
						{
							tga_copy_pixel24(colorMap + *src * 3, dest);
							++src;
							dest += 3;
						}

						break;
					case 4:
						for(u8 i = 0; i < length; ++i)
						{
							tga_copy_pixel32(colorMap + *src * 4, dest);
							++src;
							dest += 4;
						}

						break;
					default:
						return;
					}
				}
			}
		}
	}
	else // Uncompressed
	{
		u32 srcY = srcYStart;

		if(header->pixelDepth == 32)
		{
			u8* dest = buffer;

			for(u32 y = 0; y < height; ++y)
			{
				u32 srcX = srcXStart;

				for(u32 x = 0; x < width; ++x)
				{
					const u8* src = pixels + (srcY * width + srcX) * 4;
					tga_copy_pixel32(src, dest);
					dest += 4;
					srcX = (u32)((i32)srcX + srcXStep);
				}

				srcY = (u32)((i32)srcY + srcYStep);
			}
		}
		else if(header->pixelDepth == 24)
		{
			u8* dest = buffer;

			for(u32 y = 0; y < height; ++y)
			{
				u32 srcX = srcXStart;

				for(u32 x = 0; x < width; ++x)
				{
					const u8* src = pixels + (srcY * width + srcX) * 3;
					tga_copy_pixel24(src, dest);
					dest += 3;
					srcX = (u32)((i32)srcX + srcXStep);
				}

				srcY = (u32)((i32)srcY + srcYStep);
			}
		}
		else if(header->pixelDepth == 16)
		{
			u8* dest = buffer;

			for(u32 y = 0; y < height; ++y)
			{
				u32 srcX = srcXStart;

				for(u32 x = 0; x < width; ++x)
				{
					const u8* src = pixels + (srcY * width + srcX) * 2;
					tga_copy_pixel16(src, dest, alphaBit);
					dest += 2;
					srcX = (u32)((i32)srcX + srcXStep);
				}

				srcY = (u32)((i32)srcY + srcYStep);
			}
		}
		else
		{
			ASSERT(header->pixelDepth == 8);
			u8* dest = buffer;

			if(!tga_has_color_map(header->colorMapType))
			{
				for(u32 y = 0; y < height; ++y)
				{
					u32 srcX = srcXStart;

					for(u32 x = 0; x < width; ++x)
					{
						const u8* src = pixels + srcY * width + srcX;
						dest[0] = src[0];
						++dest;
						srcX = (u32)((i32)srcX + srcXStep);
					}

					srcY = (u32)((i32)srcY + srcYStep);
				}
			}
			else
			{
				const u8* colorMap = (u8*)header + sizeof(*header) + header->idLength;
				u8 bytesPerPixel = header->cMapDepth / 8;

				for(u32 y = 0; y < height; ++y)
				{
					u32 srcX = srcXStart;

					for(u32 x = 0; x < width; ++x)
					{
						u8 index = pixels[srcY * width + srcX];

						switch(bytesPerPixel)
						{
						case 4:
							tga_copy_pixel32(colorMap + index * 4, dest);
							break;
						case 3:
							tga_copy_pixel24(colorMap + index * 3, dest);
							break;
						case 2:
							tga_copy_pixel16(colorMap + index * 2, dest, alphaBit);
							break;
						default:
							return; // Realistically never going to happen since there's no need for an 8 bit index into an 8 bit table
						}

						dest += header->cMapDepth / 8;
						srcX = (u32)((i32)srcX + srcXStep);
					}

					srcY = (u32)((i32)srcY + srcYStep);
				}
			}
		}
	}
}

/*
 * Bitmap interface
 */

usize CALL bitmap_data_size(const BitmapInfo* bitmap)
{
	usize bytesPerPixel;

	switch(bitmap->format)
	{
	case BitmapFormat_L8:
		bytesPerPixel = 1;
		break;
	case BitmapFormat_RGB5:
		bytesPerPixel = 2;
		break;
	case BitmapFormat_RGB8:
		bytesPerPixel = 3;
		break;
	case BitmapFormat_RGBA8:
		bytesPerPixel = 4;
		break;
	default:
		ASSERT(!"Invalid bitmap format");
		return 0;
	}

	return bitmap->width * bitmap->height * bytesPerPixel;
}

b32 CALL bitmap_info(const void* data, usize size, BitmapInfo* bitmap)
{
	return tga_info(data, size, bitmap);
}

void CALL bitmap_decode(const void* data, usize size, void* dest)
{
	if(tga_is_valid(data, size))
		tga_decode(data, size, dest);
}
