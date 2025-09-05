#include "bitmap.h"

/*
 * Tga
 */

typedef u8 tga_byte;

ENUM(tga_image_type, tga_byte){
	TgaImageType_None               = 0,
	TgaImageType_ColorMapped        = 1,
	TgaImageType_TrueColor          = 2,
	TgaImageType_Monochrome         = 3,
	TgaImageType_ColorMappedEncoded = 9,
	TgaImageType_TrueColorEncoded   = 10,
	TgaImageType_MonochromeEncoded  = 11
};

static b32 TgaHasColorMap(enum_tga_image_type Type)
{
	return Type == TgaImageType_ColorMapped || Type == TgaImageType_ColorMappedEncoded;
}

static b32 TgaIsRle(enum_tga_image_type Type)
{
	return Type == TgaImageType_ColorMappedEncoded ||
	       Type == TgaImageType_TrueColorEncoded ||
	       Type == TgaImageType_MonochromeEncoded;
}

typedef struct{ /* To avoid having to mess with structure packing */
	u8 Lo;
	u8 Hi;
} tga_word;

#define TGA_WORD16(w) ((u16)((w).Hi << 8 | (w).Lo))

struct tga_header
{
  tga_byte IDLength;
  tga_byte ColorMapType;
  tga_byte ImageType;
  tga_word CMapStart;
  tga_word CMapLength;
  tga_byte CMapDepth;
  tga_word XOffset;
  tga_word YOffset;
  tga_word Width;
  tga_word Height;
  tga_byte PixelDepth;
  tga_byte ImageDescriptor;
};

STATIC_ASSERT(sizeof(struct tga_header) == 18, TgaHeaderSize);

ENUM(tga_origin, u32){
	TgaOrigin_BottomLeft,
	TgaOrigin_BottomRight,
	TgaOrigin_TopLeft,
	TgaOrigin_TopRight
};

static enum_tga_origin TgaOrigin(const struct tga_header* Header)
{
	if((Header->ImageDescriptor & 0x30) == 0x20)
		return TgaOrigin_TopLeft;

	if((Header->ImageDescriptor & 0x30) == 0x0)
		return TgaOrigin_BottomLeft;

	if((Header->ImageDescriptor & 0x30) == 0x30)
		return TgaOrigin_TopRight;

	return TgaOrigin_BottomRight;
}

static b32 IsValidTga(const void* Data, usize Size)
{
	if(Size < sizeof(struct tga_header))
		return false;

	const struct tga_header* Header = Data;

	if(sizeof(struct tga_header) + Header->IDLength >= Size)
		return false;

	if(Header->ColorMapType > 1)
		return false;

	switch(Header->ImageType)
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

	if(TgaHasColorMap(Header->ImageType))
	{
		if(Header->ColorMapType == 0)
			return false;

		if(Header->CMapDepth != 8 && Header->CMapDepth != 16 && Header->CMapDepth != 24 && Header->CMapDepth != 32)
			return false;

		if(Header->PixelDepth != 8) // Only support 8-bit palette indices
			return false;
	}
	else if(Header->PixelDepth != 8 && Header->PixelDepth != 16 && Header->PixelDepth != 24 && Header->PixelDepth != 32)
	{
		return false;
	}

	return true;
}

static b32 TgaBitmapGetInfo(const void* Data, usize Size, struct bitmap_info* Bitmap)
{
	if(!IsValidTga(Data, Size))
		return false;

	const struct tga_header* Header = Data;
	Bitmap->Width = TGA_WORD16(Header->Width);
	Bitmap->Height = TGA_WORD16(Header->Height);

	u32 PixelDepth;

	if(TgaHasColorMap(Header->ImageType))
		PixelDepth = Header->CMapDepth;
	else
		PixelDepth = Header->PixelDepth;

	switch(PixelDepth)
	{
	case 8:
		Bitmap->Format = BitmapFormat_L8;
		break;
	case 16:
		Bitmap->Format = BitmapFormat_RGB5;
		break;
	case 24:
		Bitmap->Format = BitmapFormat_RGB8;
		break;
	case 32:
		Bitmap->Format = BitmapFormat_RGBA8;
		break;
	default:
		return false;
	}

	return true;
}

FORCE_INLINE void TgaCopyPixel16(const u8* Src, u8* Dest, u8 AlphaBit)
{
	const u8 A = (u8)(Src[1] >> 7 | AlphaBit);
	const u8 R = (u8)((Src[1] >> 2) & 0x1F);
	const u8 G = (u8)(((Src[1] & 0x3) << 3) | ((Src[0] >> 5) & 0x7));
	const u8 B = (u8)(Src[0] & 0x1F);

	Dest[1] = (u8)((R << 3) | (G >> 2));
	Dest[0] = (u8)((G << 6) | (B << 1) | A);
}

FORCE_INLINE void TgaCopyPixel24(const u8* Src, u8* Dest)
{
	Dest[0] = Src[2];
	Dest[1] = Src[1];
	Dest[2] = Src[0];
}

FORCE_INLINE void TgaCopyPixel32(const u8* Src, u8* Dest)
{
	Dest[0] = Src[2];
	Dest[1] = Src[1];
	Dest[2] = Src[0];
	Dest[3] = Src[3];
}

static void TgaLoad(const void* Data, usize Size, void* Buffer)
{
	UNUSED(Size); // TODO: Perform bounds check
	const struct tga_header* Header = Data;

	const enum_tga_origin Origin   = TgaOrigin(Header);
	const u32             Width    = TGA_WORD16(Header->Width);
	const u32             Height   = TGA_WORD16(Header->Height);
	const u8              AlphaBit = (Header->ImageDescriptor & 0xF) == 0; // Only used for 16-bit images

	u32 SrcXStart = 0;
	u32 SrcYStart = 0;
	i32 SrcXStep = 1;
	i32 SrcYStep = 1;

	if(Origin == TgaOrigin_BottomLeft)
	{
		SrcYStart = Height - 1;
		SrcYStep = -1;
	}
	else if(Origin == TgaOrigin_TopRight)
	{
		SrcXStart = Width - 1;
		SrcXStep = -1;
	}
	else if(Origin == TgaOrigin_BottomRight)
	{
		SrcXStart = Width - 1;
		SrcXStep = -1;
		SrcYStart = Height - 1;
		SrcYStep = -1;
	}

	const u8* Pixels = (u8*)Header + sizeof(*Header) + Header->IDLength + (Header->ColorMapType == 1 ? TGA_WORD16(Header->CMapLength) * Header->CMapDepth / 8 : 0);

	// TODO: Support RLE with an origin other than top left
	if(TgaIsRle(Header->ImageType))
	{
		if(!TgaHasColorMap(Header->ImageType))
		{
			const u8*   Src           = Pixels;
			const usize PixelCount    = Width * Height;
			const u8    BytesPerPixel = Header->PixelDepth / 8;

			u8*   Dest  = Buffer;
			usize Count = 0;

			while(Count < PixelCount)
			{
				const u8 Current = *Src;
				const u8 Length  = (Current & 0x7f) + 1;
				++Src;
				Count += Length;

				if(Current & 0x80)
				{
					switch(BytesPerPixel)
					{
					case 1:
						for(u8 i = 0; i < Length; ++i)
						{
							*Dest = *Src;
							++Dest;
						}

						break;
					case 2:
						for(u8 i = 0; i < Length; ++i)
						{
							TgaCopyPixel16(Src, Dest, AlphaBit);
							Dest += 2;
						}

						break;
					case 3:
						for(u8 i = 0; i < Length; ++i)
						{
							TgaCopyPixel24(Src, Dest);
							Dest += 3;
						}

						break;
					case 4:
						for(u8 i = 0; i < Length; ++i)
						{
							TgaCopyPixel32(Src, Dest);
							Dest += 4;
						}

						break;
					default:
						return;
					}

					Src += BytesPerPixel;
				}
				else
				{
					switch(BytesPerPixel)
					{
					case 1:
						for(u8 i = 0; i < Length; ++i)
						{
							*Dest = *Src;
							++Src;
							++Dest;
						}

						break;
					case 2:
						for(u8 i = 0; i < Length; ++i)
						{
							TgaCopyPixel16(Src, Dest, AlphaBit);
							Src += 2;
							Dest += 2;
						}

						break;
					case 3:
						for(u8 i = 0; i < Length; ++i)
						{
							TgaCopyPixel24(Src, Dest);
							Src += 3;
							Dest += 3;
						}

						break;
					case 4:
						for(u8 i = 0; i < Length; ++i)
						{
							TgaCopyPixel32(Src, Dest);
							Src += 4;
							Dest += 4;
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
			const u8*   Src           = Pixels;
			const u8*   ColorMap      = (u8*)Header + sizeof(*Header) + Header->IDLength;
			const u8    BytesPerPixel = Header->CMapDepth / 8;
			const usize PixelCount    = Width * Height;

			u8*   Dest  = Buffer;
			usize Count = 0;

			while(Count < PixelCount)
			{
				const u8 Current = *Src;
				const u8 Length  = (Current & 0x7f) + 1;
				++Src;
				Count += Length;

				if(Current & 0x80)
				{
					switch(BytesPerPixel)
					{
					case 2:
						for(u8 i = 0; i < Length; ++i)
						{
							TgaCopyPixel16(ColorMap + *Src * 2, Dest, AlphaBit);
							Dest += 2;
						}

						break;
					case 3:
						for(u8 i = 0; i < Length; ++i)
						{
							TgaCopyPixel24(ColorMap + *Src * 3, Dest);
							Dest += 3;
						}

						break;
					case 4:
						for(u8 i = 0; i < Length; ++i)
						{
							TgaCopyPixel32(ColorMap + *Src * 4, Dest);
							Dest += 4;
						}

						break;
					default:
						return;
					}

					++Src;
				}
				else
				{
					switch(BytesPerPixel)
					{
					case 2:
						for(u8 i = 0; i < Length; ++i)
						{
							TgaCopyPixel16(ColorMap + *Src * 2, Dest, AlphaBit);
							++Src;
							Dest += 2;
						}

						break;
					case 3:
						for(u8 i = 0; i < Length; ++i)
						{
							TgaCopyPixel24(ColorMap + *Src * 3, Dest);
							++Src;
							Dest += 3;
						}

						break;
					case 4:
						for(u8 i = 0; i < Length; ++i)
						{
							TgaCopyPixel32(ColorMap + *Src * 4, Dest);
							++Src;
							Dest += 4;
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
		u32 SrcY = SrcYStart;

		if(Header->PixelDepth == 32)
		{
			u8* Dest = Buffer;

			for(u32 Y = 0; Y < Height; ++Y)
			{
				u32 SrcX = SrcXStart;

				for(u32 X = 0; X < Width; ++X)
				{
					const u8* Src = Pixels + (SrcY * Width + SrcX) * 4;
					TgaCopyPixel32(Src, Dest);
					Dest += 4;
					SrcX = (u32)((i32)SrcX + SrcXStep);
				}

				SrcY = (u32)((i32)SrcY + SrcYStep);
			}
		}
		else if(Header->PixelDepth == 24)
		{
			u8* Dest = Buffer;

			for(u32 Y = 0; Y < Height; ++Y)
			{
				u32 SrcX = SrcXStart;

				for(u32 X = 0; X < Width; ++X)
				{
					const u8* Src = Pixels + (SrcY * Width + SrcX) * 3;
					TgaCopyPixel24(Src, Dest);
					Dest += 3;
					SrcX = (u32)((i32)SrcX + SrcXStep);
				}

				SrcY = (u32)((i32)SrcY + SrcYStep);
			}
		}
		else if(Header->PixelDepth == 16)
		{
			u8* Dest = Buffer;

			for(u32 Y = 0; Y < Height; ++Y)
			{
				u32 SrcX = SrcXStart;

				for(u32 X = 0; X < Width; ++X)
				{
					const u8* Src = Pixels + (SrcY * Width + SrcX) * 2;
					TgaCopyPixel16(Src, Dest, AlphaBit);
					Dest += 2;
					SrcX = (u32)((i32)SrcX + SrcXStep);
				}

				SrcY = (u32)((i32)SrcY + SrcYStep);
			}
		}
		else
		{
			ASSERT(Header->PixelDepth == 8);
			u8* Dest = Buffer;

			if(!TgaHasColorMap(Header->ColorMapType))
			{
				for(u32 Y = 0; Y < Height; ++Y)
				{
					u32 SrcX = SrcXStart;

					for(u32 X = 0; X < Width; ++X)
					{
						const u8* Src = Pixels + SrcY * Width + SrcX;
						Dest[0] = Src[0];
						++Dest;
						SrcX = (u32)((i32)SrcX + SrcXStep);
					}

					SrcY = (u32)((i32)SrcY + SrcYStep);
				}
			}
			else
			{
				const u8* ColorMap = (u8*)Header + sizeof(*Header) + Header->IDLength;
				u8 BytesPerPixel = Header->CMapDepth / 8;

				for(u32 Y = 0; Y < Height; ++Y)
				{
					u32 SrcX = SrcXStart;

					for(u32 X = 0; X < Width; ++X)
					{
						u8 Index = Pixels[SrcY * Width + SrcX];

						switch(BytesPerPixel)
						{
						case 4:
							TgaCopyPixel32(ColorMap + Index * 4, Dest);
							break;
						case 3:
							TgaCopyPixel24(ColorMap + Index * 3, Dest);
							break;
						case 2:
							TgaCopyPixel16(ColorMap + Index * 2, Dest, AlphaBit);
							break;
						default:
							return; // Realistically never going to happen since there's no need for an 8 bit index into an 8 bit table
						}

						Dest += Header->CMapDepth / 8;
						SrcX = (u32)((i32)SrcX + SrcXStep);
					}

					SrcY = (u32)((i32)SrcY + SrcYStep);
				}
			}
		}
	}
}

/*
 * Bitmap interface
 */

usize CALL BitmapPixelDataSize(const struct bitmap_info* Bitmap)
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

b32 CALL BitmapInfo(const void* Data, usize Size, struct bitmap_info* Bitmap)
{
	return TgaBitmapGetInfo(Data, Size, Bitmap);
}

void CALL BitmapLoad(const void* Data, usize Size, void* Buffer)
{
	if(IsValidTga(Data, Size))
		TgaLoad(Data, Size, Buffer);
}
