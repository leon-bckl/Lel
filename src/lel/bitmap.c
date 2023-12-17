#include "bitmap.h"

/*
 * TGA
 */

typedef u8 byte;

ENUM(tga_image_type, byte){
	TGAImageType_None               = 0,
	TGAImageType_ColorMapped        = 1,
	TGAImageType_TrueColor          = 2,
	TGAImageType_Monochrome         = 3,
	TGAImageType_ColorMappedEncoded = 9,
	TGAImageType_TrueColorEncoded   = 10,
	TGAImageType_MonochromeEncoded  = 11
};

static b32 TGAHasColorMap(enum_tga_image_type Type)
{
	return Type == TGAImageType_ColorMapped || Type == TGAImageType_ColorMappedEncoded;
}

static b32 TGAIsRLE(enum_tga_image_type Type)
{
	return Type == TGAImageType_ColorMappedEncoded || Type == TGAImageType_TrueColorEncoded || Type == TGAImageType_MonochromeEncoded;
}

typedef struct{ /* To avoid having to mess with structure packing */
	u8 Lo;
	u8 Hi;
} word;

#define WORD16(w) ((u16)((w).Hi << 8 | (w).Lo))

struct tga_header
{
  byte IDLength;
  byte ColorMapType;
  byte ImageType;
  word CMapStart;
  word CMapLength;
  byte CMapDepth;
  word XOffset;
  word YOffset;
  word Width;
  word Height;
  byte PixelDepth;
  byte ImageDescriptor;
};

STATIC_ASSERT(sizeof(struct tga_header) == 18, TgaHeaderSize);

ENUM(tga_origin, u32){
	TGAOrigin_BottomLeft,
	TGAOrigin_BottomRight,
	TGAOrigin_TopLeft,
	TGAOrigin_TopRight
};

static enum_tga_origin TGAOrigin(const struct tga_header* Header)
{
	if((Header->ImageDescriptor & 0x30) == 0x20)
		return TGAOrigin_TopLeft;

	if((Header->ImageDescriptor & 0x30) == 0x0)
		return TGAOrigin_BottomLeft;

	if((Header->ImageDescriptor & 0x30) == 0x30)
		return TGAOrigin_TopRight;

	return TGAOrigin_BottomRight;
}

static b32 IsValidTGA(const void* Data, usize Size)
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
	case TGAImageType_ColorMapped:
	case TGAImageType_TrueColor:
	case TGAImageType_Monochrome:
	case TGAImageType_ColorMappedEncoded:
	case TGAImageType_TrueColorEncoded:
	case TGAImageType_MonochromeEncoded:
		break;
	default:
		return false;
	}

	if(TGAHasColorMap(Header->ImageType))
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

static b32 TGAGetBitmapInfo(const void* Data, usize Size, struct bitmap_info* Bitmap)
{
	if(!IsValidTGA(Data, Size))
		return false;

	const struct tga_header* Header = Data;
	Bitmap->Width = WORD16(Header->Width);
	Bitmap->Height = WORD16(Header->Height);

	u32 PixelDepth;

	if(TGAHasColorMap(Header->ImageType))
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

FORCE_INLINE void TGACopyPixel16(const u8* Src, u8* Dest, u8 AlphaBit)
{
	u8 A = Src[1] >> 7 | AlphaBit;
	u8 R = (Src[1] >> 2) & 0x1F;
	u8 G = ((Src[1] & 0x3) << 3) | ((Src[0] >> 5) & 0x7);
	u8 B = Src[0] & 0x1F;

	Dest[1] = (R << 3) | (G >> 2);
	Dest[0] = (G << 6) | (B << 1) | A;
}

FORCE_INLINE void TGACopyPixel24(const u8* Src, u8* Dest)
{
	Dest[0] = Src[2];
	Dest[1] = Src[1];
	Dest[2] = Src[0];
}

FORCE_INLINE void TGACopyPixel32(const u8* Src, u8* Dest)
{
	Dest[0] = Src[2];
	Dest[1] = Src[1];
	Dest[2] = Src[0];
	Dest[3] = Src[3];
}

static void TGALoad(const void* Data, usize Size, void* Buffer)
{
	UNUSED(Size); // TODO: Perform bounds check
	const struct tga_header* Header = Data;

	enum_tga_origin Origin = TGAOrigin(Header);
	const u32 Width = WORD16(Header->Width);
	const u32 Height = WORD16(Header->Height);
	u8 AlphaBit = (Header->ImageDescriptor & 0xF) == 0; // Only used for 16-bit images
	i32 SrcXStart = 0;
	i32 SrcYStart = 0;
	i32 SrcXStep = 1;
	i32 SrcYStep = 1;

	if(Origin == TGAOrigin_BottomLeft)
	{
		SrcYStart = Height - 1;
		SrcYStep = -1;
	}
	else if(Origin == TGAOrigin_TopRight)
	{
		SrcXStart = Width - 1;
		SrcXStep = -1;
	}
	else if(Origin == TGAOrigin_BottomRight)
	{
		SrcXStart = Width - 1;
		SrcXStep = -1;
		SrcYStart = Height - 1;
		SrcYStep = -1;
	}

	const u8* Pixels = (u8*)Header + sizeof(*Header) + Header->IDLength + (Header->ColorMapType == 1 ? WORD16(Header->CMapLength) * Header->CMapDepth / 8 : 0);

	// TODO: Support RLE with an origin other than top left
	if(TGAIsRLE(Header->ImageType))
	{
		if(!TGAHasColorMap(Header->ImageType))
		{
			const u8* Src = Pixels;
			usize PixelCount = Width * Height;
			u8 BytesPerPixel = Header->PixelDepth / 8;
			u8* Dest = Buffer;
			usize Count = 0;

			while(Count < PixelCount)
			{
				u8 Current = *Src;
				u8 Length = (Current & 0x7f) + 1;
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
							TGACopyPixel16(Src, Dest, AlphaBit);
							Dest += 2;
						}

						break;
					case 3:
						for(u8 i = 0; i < Length; ++i)
						{
							TGACopyPixel24(Src, Dest);
							Dest += 3;
						}

						break;
					case 4:
						for(u8 i = 0; i < Length; ++i)
						{
							TGACopyPixel32(Src, Dest);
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
							TGACopyPixel16(Src, Dest, AlphaBit);
							Src += 2;
							Dest += 2;
						}

						break;
					case 3:
						for(u8 i = 0; i < Length; ++i)
						{
							TGACopyPixel24(Src, Dest);
							Src += 3;
							Dest += 3;
						}

						break;
					case 4:
						for(u8 i = 0; i < Length; ++i)
						{
							TGACopyPixel32(Src, Dest);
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
			const u8* Src = Pixels;
			const u8* ColorMap = (u8*)Header + sizeof(*Header) + Header->IDLength;
			u8 BytesPerPixel = Header->CMapDepth / 8;
			usize PixelCount = Width * Height;
			u8* Dest = Buffer;
			usize Count = 0;

			while(Count < PixelCount)
			{
				u8 Current = *Src;
				u8 Length = (Current & 0x7f) + 1;
				++Src;
				Count += Length;

				if(Current & 0x80)
				{
					switch(BytesPerPixel)
					{
					case 2:
						for(u8 i = 0; i < Length; ++i)
						{
							TGACopyPixel16(ColorMap + *Src * 2, Dest, AlphaBit);
							Dest += 2;
						}

						break;
					case 3:
						for(u8 i = 0; i < Length; ++i)
						{
							TGACopyPixel24(ColorMap + *Src * 3, Dest);
							Dest += 3;
						}

						break;
					case 4:
						for(u8 i = 0; i < Length; ++i)
						{
							TGACopyPixel32(ColorMap + *Src * 4, Dest);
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
							TGACopyPixel16(ColorMap + *Src * 2, Dest, AlphaBit);
							++Src;
							Dest += 2;
						}

						break;
					case 3:
						for(u8 i = 0; i < Length; ++i)
						{
							TGACopyPixel24(ColorMap + *Src * 3, Dest);
							++Src;
							Dest += 3;
						}

						break;
					case 4:
						for(u8 i = 0; i < Length; ++i)
						{
							TGACopyPixel32(ColorMap + *Src * 4, Dest);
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
		i32 SrcY = SrcYStart;

		if(Header->PixelDepth == 32)
		{
			u8* Dest = Buffer;

			for(u32 Y = 0; Y < Height; ++Y)
			{
				u32 SrcX = SrcXStart;

				for(u32 X = 0; X < Width; ++X)
				{
					const u8* Src = Pixels + (SrcY * Width + SrcX) * 4;
					TGACopyPixel32(Src, Dest);
					Dest += 4;
					SrcX += SrcXStep;
				}

				SrcY += SrcYStep;
			}
		}
		else if(Header->PixelDepth == 24)
		{
			u8* Dest = Buffer;

			for(u32 Y = 0; Y < Height; ++Y)
			{
				i32 SrcX = SrcXStart;

				for(u32 X = 0; X < Width; ++X)
				{
					const u8* Src = Pixels + (SrcY * Width + SrcX) * 3;
					TGACopyPixel24(Src, Dest);
					Dest += 3;
					SrcX += SrcXStep;
				}

				SrcY += SrcYStep;
			}
		}
		else if(Header->PixelDepth == 16)
		{
			u8* Dest = Buffer;

			for(u32 Y = 0; Y < Height; ++Y)
			{
				i32 SrcX = SrcXStart;

				for(u32 X = 0; X < Width; ++X)
				{
					const u8* Src = Pixels + (SrcY * Width + SrcX) * 2;
					TGACopyPixel16(Src, Dest, AlphaBit);
					Dest += 2;
					SrcX += SrcXStep;
				}

				SrcY += SrcYStep;
			}
		}
		else
		{
			ASSERT(Header->PixelDepth == 8);
			u8* Dest = Buffer;

			if(!TGAHasColorMap(Header->ColorMapType))
			{
				for(u32 Y = 0; Y < Height; ++Y)
				{
					i32 SrcX = SrcXStart;

					for(u32 X = 0; X < Width; ++X)
					{
						const u8* Src = Pixels + SrcY * Width + SrcX;
						Dest[0] = Src[0];
						++Dest;
						SrcX += SrcXStep;
					}

					SrcY += SrcYStep;
				}
			}
			else
			{
				const u8* ColorMap = (u8*)Header + sizeof(*Header) + Header->IDLength;
				u8 BytesPerPixel = Header->CMapDepth / 8;

				for(u32 Y = 0; Y < Height; ++Y)
				{
					i32 SrcX = SrcXStart;

					for(u32 X = 0; X < Width; ++X)
					{
						u8 Index = Pixels[SrcY * Width + SrcX];

						switch(BytesPerPixel)
						{
						case 4:
							TGACopyPixel32(ColorMap + Index * 4, Dest);
							break;
						case 3:
							TGACopyPixel24(ColorMap + Index * 3, Dest);
							break;
						case 2:
							TGACopyPixel16(ColorMap + Index * 2, Dest, AlphaBit);
							break;
						default:
							return; // Realistically never going to happen since there's no need for an 8 bit index into an 8 bit table
						}

						Dest += Header->CMapDepth / 8;
						SrcX += SrcXStep;
					}

					SrcY += SrcYStep;
				}
			}
		}
	}
}

/*
 * Bitmap interface
 */

b32 CALL GetBitmapInfo(const void* Data, usize Size, struct bitmap_info* Bitmap)
{
	return TGAGetBitmapInfo(Data, Size, Bitmap);
}

void CALL LoadBitmap(const void* Data, usize Size, void* Buffer)
{
	if(IsValidTGA(Data, Size))
		TGALoad(Data, Size, Buffer);
}
