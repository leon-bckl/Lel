#include "string.h"

/*
 * Helpers
 */

static inline b32 DigitValueForBase(u8 C, u32 Base, u32* Value)
{
	if(C >= '0' && C <= '9')
	{
		*Value = C - '0';

		return *Value < Base;
	}

	u32 Upper = Latin1ToUpper(C);

	if(Upper >= 'A' && Upper <= 'Z')
	{
		*Value = Upper - 'A' + 10;

		return *Value < Base;
	}

	return false;
}

/*
 * String interface
 */

b32 CALL IsDigitForBase(u32 C, u32 Base)
{
	if(C >= '0' && C <= '9')
		return (u32)(C - '0') < Base;

	u32 Upper = Latin1ToUpper(C);

	if(Upper < 128 && ASCIIIsAlpha(Upper))
		return Upper - 'A' + 10 < Base;

	return false;
}

u8* CALL StringBufferPushRaw(struct string_buffer* Buffer, usize Size)
{
	u8* Result = NULL;

	if(Buffer->Size - Buffer->Used >= Size)
	{
		Result = Buffer->Data + Buffer->Used;
		Buffer->Used += Size;
	}

	return Result;
}

struct string CALL StringBufferPush(struct string_buffer* Buffer, struct string Str)
{
	usize PushSize = Buffer->Size - Buffer->Used;
	PushSize = MIN(Str.Length, PushSize);

	if(PushSize > 0)
	{
		// Make sure the buffer does not end with a partial utf-8 character
		// This assumes the input is valid utf-8
		// FIXME: Should we actually check this or just assert if the buffer is too small?

		if((Str.Data[PushSize - 1] & 0xC0) == 0x80)
		{
			u32 NumBytes = 1;

			while(NumBytes <= PushSize && (Str.Data[PushSize - NumBytes] & 0xC0) == 0x80)
				++NumBytes;

			if(NumBytes <= PushSize && Utf8CharSize(Str.Data[PushSize - NumBytes]) != NumBytes)
				PushSize -= NumBytes;
		}
		else if(Utf8CharSize(Str.Data[PushSize - 1]) > 1)
		{
			--PushSize;
		}

		CopyMemory(Buffer->Data + Buffer->Used, Str.Data, PushSize);
		Buffer->Used += PushSize;
	}

	return MakeString(Buffer->Data + Buffer->Used - PushSize, PushSize);
}

usize CALL CStringLength(const char* Str)
{
	const char* P = Str;

	while(*P)
		++P;

	return (usize)(P - Str);
}

struct string CALL StringFromCString(const char* CStr)
{
	struct string Result;

	Result.Data = (const u8*)CStr;
	Result.Length = CStringLength(CStr);

	return Result;
}

struct string CALL Substring(struct string Str, usize First, usize Count)
{
	if(First >= Str.Length)
		return MakeString(Str.Data + Str.Length, 0);

	Str.Data += First;
	Str.Length = Str.Length - First;
	Str.Length = MIN(Str.Length, Count);

	return Str;
}

struct string CALL StringLeft(struct string Str, usize Count)
{
	Str.Length = MIN(Str.Length, Count);
	return Str;
}

struct string CALL StringRight(struct string Str, usize Count)
{
	usize Length = MIN(Str.Length, Count);

	Str.Data += Str.Length - Length;
	Str.Length = Length;

	return Str;
}

struct string CALL TrimStringLeft(struct string Str)
{
	while(Str.Length > 0 && ASCIIIsWhitespace(*Str.Data))
	{
		++Str.Data;
		--Str.Length;
	}

	return Str;
}

struct string CALL TrimStringRight(struct string Str)
{
	while(Str.Length > 0 && ASCIIIsWhitespace(Str.Data[Str.Length - 1]))
		--Str.Length;

	return Str;
}

struct string CALL TrimString(struct string Str)
{
	return TrimStringRight(TrimStringLeft(Str));
}

i32 CALL CompareStrings(struct string S1, struct string S2)
{
	i32 Result = 0;

	for(usize i = 0; i < MIN(S1.Length, S2.Length); ++i)
	{
		if(S1.Data[i] != S2.Data[i])
		{
			Result = S1.Data[i] - S2.Data[i];
			break;
		}
	}

	if(Result == 0)
	{
		if(S1.Length > S2.Length)
			Result = 1;
		else if(S1.Length < S2.Length)
			Result = -1;
	}

	return Result;
}

i32 CALL CompareStringsCaseInsensitive(struct string S1, struct string S2)
{
	i32 Result = 0;
	u32 S1Index = 0;
	u32 S2Index = 0;

	for(;;)
	{
		if(S1Index >= S1.Length || S2Index >= S2.Length)
			break;

		u32 Lower1 = Latin1ToLower(Utf8ToCodepoint(S1.Data + S1Index));
		u32 Lower2 = Latin1ToLower(Utf8ToCodepoint(S2.Data + S2Index));

		if(Lower1 != Lower2)
		{
			Result = (i32)Lower1 - (i32)Lower2;
			break;
		}

		S1Index += Utf8CharSize(S1.Data[S1Index]);
		S2Index += Utf8CharSize(S2.Data[S2Index]);
	}

	if(Result == 0)
	{
		if(S1.Length > S2.Length)
			Result = 1;
		else if(S1.Length < S2.Length)
			Result = -1;
	}

	return Result;
}

b32 CALL StringsAreEqual(struct string S1, struct string S2)
{
	return S1.Length == S2.Length && CompareStrings(S1, S2) == 0;
}

b32 CALL StringsAreEqualCaseInsensitive(struct string S1, struct string S2)
{
	return S1.Length == S2.Length && CompareStringsCaseInsensitive(S1, S2) == 0;
}

b32 CALL StringStartsWith(struct string Str, struct string Start)
{
	return Start.Length <= Str.Length && StringsAreEqual(StringLeft(Str, Start.Length), Start);
}

b32 CALL StringStartsWithCaseInsensitive(struct string Str, struct string Start)
{
	return Start.Length <= Str.Length && StringsAreEqualCaseInsensitive(StringLeft(Str, Start.Length), Start);
}

b32 CALL StringEndsWith(struct string Str, struct string End)
{
	return End.Length <= Str.Length && StringsAreEqual(StringRight(Str, End.Length), End);
}

b32 CALL StringEndsWithCaseInsensitive(struct string Str, struct string End)
{
	return End.Length <= Str.Length && StringsAreEqualCaseInsensitive(StringRight(Str, End.Length), End);
}

b32 CALL StringContains(struct string S1, struct string S2)
{
	return FindStringIndex(S1, S2) >= 0;
}

b32 CALL StringContainsCaseInsensitive(struct string S1, struct string S2)
{
	return FindStringIndexCaseInsensitive(S1, S2) >= 0;
}

isize CALL FindStringIndex(struct string Haystack, struct string Needle)
{
	if(Needle.Length > Haystack.Length)
		return INVALID_INDEX;

	if(Needle.Length == 0)
		return 0;

	u8 First = Needle.Data[0];
	u8 Last  = Needle.Data[Needle.Length - 1];

	for(usize i = 0; i <= Haystack.Length - Needle.Length; i += Utf8CharSize(*(Haystack.Data + i)))
	{
		if(Haystack.Data[i] == First &&
		   (Needle.Length == 1 || (Haystack.Data[i + Needle.Length - 1] == Last &&
		                           (Needle.Length == 2 || StringsAreEqual(Needle, MakeString(Haystack.Data + i, Needle.Length))))
		   ))
		   {
			return (isize)i;
		}
	}

	return INVALID_INDEX;
}

isize CALL FindStringIndexCaseInsensitive(struct string Haystack, struct string Needle)
{
	if(Needle.Length > Haystack.Length)
		return INVALID_INDEX;

	if(Needle.Length == 0)
		return 0;

	u32 First = Latin1ToLower(Utf8ToCodepoint(Needle.Data));
	u32 Last  = Latin1ToLower(Utf8ToCodepoint(Needle.Data + Needle.Length - 1));

	for(usize i = 0; i <= Haystack.Length - Needle.Length; i += Utf8CharSize(*(Haystack.Data + i)))
	{
		if(Latin1ToLower(Utf8ToCodepoint(Haystack.Data + i)) == First &&
		   (Needle.Length == 1 || (Latin1ToLower(Utf8ToCodepoint(Haystack.Data + i + Needle.Length - 1)) == Last &&
		                           (Needle.Length == 2 || StringsAreEqualCaseInsensitive(Needle, MakeString(Haystack.Data + i, Needle.Length))))
		   ))
		   {
			return (isize)i;
		}
	}

	return INVALID_INDEX;
}

struct string CALL StringToUpper(struct string Str, struct string_buffer* Buffer)
{
	u8* Data = Buffer->Data + Buffer->Used;
	usize Length = 0;
	struct utf8_char Char;

	for(usize i = 0; i < Str.Length; i += Char.Size)
	{
		Char = CodepointToUtf8(Latin1ToUpper(Utf8ToCodepoint(Str.Data + i)));

		if(Buffer->Used + Char.Size >= Buffer->Size)
			break;

		for(u32 c = 0; c < Char.Size; ++c)
			Buffer->Data[Length + c] = Char.C[c];

		Length += Char.Size;
		Buffer->Used += Char.Size;
	}

	return MakeString(Data, Length);
}

struct string CALL StringToLower(struct string Str, struct string_buffer* Buffer)
{
	u8* Data = Buffer->Data + Buffer->Used;
	usize Length = 0;
	struct utf8_char Char;

	for(usize i = 0; i < Str.Length; i += Char.Size)
	{
		Char = CodepointToUtf8(Latin1ToLower(Utf8ToCodepoint(Str.Data + i)));

		if(Buffer->Used + Char.Size >= Buffer->Size)
			break;

		for(u32 c = 0; c < Char.Size; ++c)
			Buffer->Data[Length + c] = Char.C[c];

		Length += Char.Size;
		Buffer->Used += Char.Size;
	}

	return MakeString(Data, Length);
}

struct string CALL ConcatenateStrings(struct string S1, struct string S2, struct string_buffer* Buffer)
{
	usize CopySize;
	usize ResultSize;

	if(S1.Data != Buffer->Data + Buffer->Used - S1.Length)
	{
		CopySize = Buffer->Size - Buffer->Used;
		CopySize = MIN(S1.Length, CopySize);
		CopyMemory(Buffer->Data + Buffer->Used, S1.Data, CopySize);
		Buffer->Used += CopySize;
		ResultSize = CopySize;
	}
	else
	{
		ResultSize = S1.Length;
	}

	CopySize = Buffer->Size - Buffer->Used;
	CopySize = MIN(S2.Length, CopySize);
	CopyMemory(Buffer->Data + Buffer->Used, S2.Data, CopySize);
	Buffer->Used += CopySize;
	ResultSize += CopySize;

	return MakeString(Buffer->Data + Buffer->Used - ResultSize, ResultSize);
}

struct string CALL ReplaceString(struct string Str, struct string Pattern, struct string Replacement, struct string_buffer* Buffer)
{
	if(Pattern.Length == 0)
		return StringBufferPush(Buffer, Str);

	struct string Result = MakeString(Buffer->Data + Buffer->Used, 0);

	for(isize Index = FindStringIndex(Str, Pattern); Index >= 0; Index = FindStringIndex(Str, Pattern))
	{
		Result.Length += StringBufferPush(Buffer, StringLeft(Str, Index)).Length;
		Result.Length += StringBufferPush(Buffer, Replacement).Length;
		Str = StringRight(Str, Str.Length - Index - Pattern.Length);
	}

	Result.Length += StringBufferPush(Buffer, Str).Length;

	return Result;
}

struct string CALL ReplaceStringCaseInsensitive(struct string Str, struct string Pattern, struct string Replacement, struct string_buffer* Buffer)
{
	if(Pattern.Length == 0)
		return StringBufferPush(Buffer, Str);

	struct string Result = MakeString(Buffer->Data + Buffer->Used, 0);

	for(isize Index = FindStringIndexCaseInsensitive(Str, Pattern); Index >= 0; Index = FindStringIndexCaseInsensitive(Str, Pattern))
	{
		Result.Length += StringBufferPush(Buffer, StringLeft(Str, Index)).Length;
		Result.Length += StringBufferPush(Buffer, Replacement).Length;
		Str = StringRight(Str, Str.Length - Index - Pattern.Length);
	}

	Result.Length += StringBufferPush(Buffer, Str).Length;

	return Result;
}

struct string CALL EscapeString(struct string Str, struct string_buffer* Buffer)
{
	usize BufferSize = Buffer->Size - Buffer->Used;

	BufferSize = MIN(BufferSize, Str.Length);

	u8* Dest = StringBufferPushRaw(Buffer, BufferSize);
	usize DestIndex = 0;
	u32 ExtraChars = 0;

	for(usize i = 0; i < Str.Length; ++i)
	{
		u8 Char;

		switch(Str.Data[i])
		{
		case 0x0:
			Char = '0';
			break;
		case 0x7:
			Char = 'a';
			break;
		case 0x8:
			Char = 'b';
			break;
		case 0x9:
			Char = 't';
			break;
		case 0xa:
			Char = 'n';
			break;
		case 0xb:
			Char = 'v';
			break;
		case 0xc:
			Char = 'f';
			break;
		case 0xd:
			Char = 'r';
			break;
		case 0x1b:
			Char = 'e';
			break;
		case 0x22:
			Char = '\"';
			break;
		case 0x27:
			Char = '\'';
			break;
		case 0x5c:
			Char = '\\';
			break;
		default:
			Char = 0;
		}

		if(DestIndex + !!Char >= BufferSize)
		{
			if(ExtraChars == 0 || !StringBufferPushRaw(Buffer, ExtraChars))
				break; // Ran out of space in the buffer so just return

			BufferSize += ExtraChars;
			ExtraChars = 0;
		}

		if(Char)
		{
			Dest[DestIndex] = '\\';
			Dest[DestIndex + 1] = Char;
			DestIndex += 2;
			++ExtraChars;
		}
		else
		{
			Dest[DestIndex] = Str.Data[i];
			++DestIndex;
		}
	}

	return MakeString(Dest, DestIndex);
}

struct string CALL UnescapeString(struct string Str, struct string_buffer* Buffer)
{
	usize BufferSize = Buffer->Size - Buffer->Used;

	BufferSize = MIN(BufferSize, Str.Length);

	u8* Dest = StringBufferPushRaw(Buffer, BufferSize);
	usize DestIndex = 0;

	for(usize i = 0; i < Str.Length; ++i)
	{
		struct utf8_char Char;
		Char.Size = 1; // This will almost always be the case unless overridden by the assignment to the result of CodepointToUtf8

		if(Str.Data[i] == '\\' && i + 1 < Str.Length)
		{
			++i; // Skip '\'

			switch(Str.Data[i])
			{
			case '0':
			case '1':
			case '2':
			case '3':
			case '4':
			case '5':
			case '6':
			case '7':

			{
					u32 DigitValue = 0;
					u32 CharValue = 0;
					u32 MaxDigits = 3;

					while(MaxDigits > 0 && i < Str.Length && DigitValueForBase(Str.Data[i], 8, &DigitValue))
					{
						CharValue *= 8;
						CharValue += DigitValue;
						++i;
						--MaxDigits;
					}

					Char.C[0] = (u8)CharValue;
					break;
				}
			case 'a':
				Char.C[0] = 0x7;
				break;
			case 'b':
				Char.C[0] = 0x8;
				break;
			case 't':
				Char.C[0] = 0x9;
				break;
			case 'n':
				Char.C[0] = 0xa;
				break;
			case 'v':
				Char.C[0] = 0xb;
				break;
			case 'f':
				Char.C[0] = 0xc;
				break;
			case 'r':
				Char.C[0] = 0xd;
				break;
			case 'e':
				Char.C[0] = 0x1b;
				break;
			case '\"':
				Char.C[0] = 0x22;
				break;
			case '\'':
				Char.C[0] = 0x27;
				break;
			case '\\':
				Char.C[0] = 0x5c;
				break;
			case 'x':

			{
					u32 DigitValue;

					if(i + 1 < Str.Length && DigitValueForBase(Str.Data[i + 1], 16, &DigitValue))
					{
						u32 CharValue = 0;

						do
						{
							++i;
							CharValue *= 16;
							CharValue += DigitValue;
						}
						while(i + 1 < Str.Length && DigitValueForBase(Str.Data[i + 1], 16, &DigitValue));

						Char.C[0] = (u8)CharValue;
					}
					else
					{
						Char.C[0] = Str.Data[i];
					}

					break;
				}
			case 'u':
			case 'U':

			{
					u32 DigitValue;

					if(i + 1 < Str.Length && DigitValueForBase(Str.Data[i + 1], 16, &DigitValue))
					{
						u32 RemainingDigits = Str.Data[i] == 'u' ? 3 : 7; // Initial digit was already parsed so start at max - 1
						u32 Codepoint = 0;

						do
						{
							++i;
							Codepoint *= 16;
							Codepoint += DigitValue;
							--RemainingDigits;
						}
						while(RemainingDigits > 0 && i + 1 < Str.Length && DigitValueForBase(Str.Data[i + 1], 16, &DigitValue));

						Char = CodepointToUtf8(Codepoint);
					}
					else
					{
						Char.C[0] = Str.Data[i];
					}

					break;
				}
			default:
				Char.C[0] = Str.Data[i];
			}
		}
		else
		{
			Char.C[0] = Str.Data[i];
		}

		if(DestIndex + Char.Size - 1 >= BufferSize)
		{
			if(!StringBufferPushRaw(Buffer, DestIndex + Char.Size - BufferSize))
				break;
		}

		CopyMemory(Dest + DestIndex, Char.C, Char.Size);
		DestIndex += Char.Size;
	}

	return MakeString(Dest, DestIndex);
}

struct string CALL FormatString(struct string_buffer* Buffer, struct string Fmt, struct string* Args, u32 ArgCount)
{
	struct string Result = MakeString(Buffer->Data + Buffer->Used, 0);

	for(isize Index = FindStringIndex(Fmt, STR("%")); Index >= 0; Index = FindStringIndex(Fmt, STR("%")))
	{
		u32 DigitCount = 0;

		if((usize)Index + 1 < Fmt.Length && Fmt.Data[Index + 1] == '%'){ // '%%' is expanded to a single '%'
			++Index;
			Result.Length += StringBufferPush(Buffer, StringLeft(Fmt, Index)).Length;
		}
		else
		{
			u32 ArgIndex = 0;

			for(usize i = (usize)Index + 1; i < Fmt.Length && ASCIIIsDigit(Fmt.Data[i]); ++i)
			{
				ArgIndex *= 10;
				ArgIndex += Fmt.Data[i] - '0';
				++DigitCount;
			}

			if(ArgIndex >= 1 && ArgIndex <= ArgCount)
			{
				Result.Length += StringBufferPush(Buffer, StringLeft(Fmt, Index)).Length;
				Result.Length += StringBufferPush(Buffer, Args[ArgIndex - 1]).Length;
			}
			else
			{
				Result.Length += StringBufferPush(Buffer, StringLeft(Fmt, Index + DigitCount + 1)).Length;
			}
		}

		Fmt = StringRight(Fmt, Fmt.Length - Index - DigitCount - 1);
	}

	Result.Length += StringBufferPush(Buffer, Fmt).Length;

	return Result;
}

struct string CALL FormatString1(struct string_buffer* Buffer, struct string Fmt, struct string Arg)
{
	return FormatString(Buffer, Fmt, &Arg, 1);
}

struct string CALL FormatString2(struct string_buffer* Buffer, struct string Fmt, struct string Arg1, struct string Arg2)
{
	struct string Args[2];

	Args[0] = Arg1;
	Args[1] = Arg2;

	return FormatString(Buffer, Fmt, Args, 2);
}

struct string CALL FormatString3(struct string_buffer* Buffer, struct string Fmt, struct string Arg1, struct string Arg2, struct string Arg3)
{
	struct string Args[3];

	Args[0] = Arg1;
	Args[1] = Arg2;
	Args[2] = Arg3;

	return FormatString(Buffer, Fmt, Args, 3);
}

struct string CALL FormatString4(struct string_buffer* Buffer, struct string Fmt, struct string Arg1, struct string Arg2, struct string Arg3, struct string Arg4)
{
	struct string Args[4];

	Args[0] = Arg1;
	Args[1] = Arg2;
	Args[2] = Arg3;
	Args[3] = Arg4;

	return FormatString(Buffer, Fmt, Args, 4);
}

// Hash function from https://stackoverflow.com/a/7666577/5257359
// Good enough for now...

u32 CALL HashString(struct string Str)
{
	u32 Hash = 5381;

	for(usize i = 0; i < Str.Length; ++i)
		Hash = ((Hash << 5) + Hash) + Str.Data[i];

	return Hash;
}

u32 CALL HashStringCaseInsensitive(struct string Str)
{
	u32 Hash = 5381;

	for(usize i = 0; i < Str.Length; i += Utf8CharSize(Str.Data[i]))
		Hash = ((Hash << 5) + Hash) + Latin1ToLower(Utf8ToCodepoint(Str.Data + i));

	return Hash;
}

struct string CALL FileExtensionFromPath(struct string Path)
{
	for(usize i = Path.Length; i > 0; --i)
	{
		if(Path.Data[i - 1] == '.')
			return MakeString(Path.Data + i, Path.Length - i);

		if(IsPathSeparator(Path.Data[i - 1]))
			break;
	}

	return MakeString(Path.Data + Path.Length, 0);
}

struct string CALL FileNameFromPath(struct string Path)
{
	for(usize i = Path.Length; i > 0; --i)
	{
		if(IsPathSeparator(Path.Data[i - 1]))
			return MakeString(Path.Data + i, Path.Length - i);
	}

	return Path;
}

struct string CALL FileNameWithoutExtension(struct string Path)
{
	for(usize i = Path.Length; i > 0; --i)
	{
		if(Path.Data[i - 1] == '.')
			return MakeString(Path.Data, i - 1);

		if(IsPathSeparator(Path.Data[i - 1]))
			break;
	}

	return Path;
}

struct string CALL PathWithoutFileName(struct string Path)
{
	for(usize i = Path.Length; i > 0; --i)
	{
		if(IsPathSeparator(Path.Data[i - 1]))
			return MakeString(Path.Data, i);
	}

	return MakeString(Path.Data, 0);
}

struct string CALL ConcatenatePaths(struct string P1, struct string P2, struct string_buffer* Buffer)
{
	struct string Result;

	if(P1.Length > 0 && !IsPathSeparator(P1.Data[P1.Length - 1]) && (P2.Length == 0 || !IsPathSeparator(P2.Data[0])))
	{
		Result = ConcatenateStrings(P1, STR("/"), Buffer);
		Result = ConcatenateStrings(Result, P2, Buffer);
	}
	else if(P1.Length > 0 && P2.Length > 0 && IsPathSeparator(P1.Data[P1.Length - 1]) && IsPathSeparator(P2.Data[0]))
	{
		Result = ConcatenateStrings(P1, StringRight(P2, P2.Length - 1), Buffer);
	}
	else
	{
		Result = ConcatenateStrings(P1, P2, Buffer);
	}

	return Result;
}

struct string CALL ValidDirectoryOrFileName(struct string Name, b32 AllowSpaces, struct string_buffer* Buffer)
{
	u8* Chars = StringBufferPushRaw(Buffer, Name.Length);

	if(!Chars)
		return (struct string){0};

	for(u32 i = 0; i < Name.Length; ++i)
	{
		switch(Name.Data[i])
		{
		case ':':
		case '/':
		case '\\':
		case '?':
		case '\"':
		case '*':
		case '|':
		case '<':
		case '>':
		case '+':
		case ',':
		case ';':
		case '=':
		case '\0':
			Chars[i] = '_';
			break;
		default:
			if((Name.Data[i] >= 0x01 && Name.Data[i] <= 0x1F) ||
			   (ASCIIIsWhitespace(Name.Data[i]) && Name.Data[i] != ' ') ||
			   (!AllowSpaces && ASCIIIsWhitespace(Name.Data[i])))
			   {
				Chars[i] = '_';
			}
			else
			{
				Chars[i] = Name.Data[i];
			}
		}
	}

	if(Name.Length >= 1)
	{
		if(ASCIIIsWhitespace(Name.Data[0]))
			Chars[0] = '_';

		if(ASCIIIsWhitespace(Name.Data[Name.Length - 1]) || Name.Data[Name.Length - 1] == '.')
			Chars[Name.Length - 1] = '_';
	}

	return MakeString(Chars, Name.Length);
}

static u64 StringToU64Impl(struct string Str, u32 Base, enum_string_to_number_error* Error, b32 IsSigned)
{
	Str = TrimStringLeft(Str);

	if(Str.Length == 0)
	{
		if(Error)
			*Error = StringToNumberError_Syntax;

		return 0;
	}

	b32 IsNegative = 0;

	if(*Str.Data == '-' || *Str.Data == '+')
	{
		IsNegative = *Str.Data == '-';
		++Str.Data;
		--Str.Length;
		Str = TrimStringLeft(Str);

		if(Str.Length == 0)
		{
			if(Error)
				*Error = StringToNumberError_Syntax;

			return 0;
		}
	}

	if(Base == 0)
	{
		if(Str.Length >= 2 && *Str.Data == '0')
		{
			// Detect base from prefix
			switch(Latin1ToLower(Str.Data[1]))
			{
			case 'x':
				Base = 16;
				break;
			case 'o':
				Base = 8;
				break;
			case 'b':
				Base = 2;
				break;
			default:
				Base = 10;
			}

			if(Base != 10)
			{
				// Strip prefix if a valid one was found
				Str.Length -= 2;
				Str.Data += 2;
			}
		}
		else if(ASCIIIsDigit(*Str.Data))
		{
			Base = 10;
		}
		else
		{
			if(Error)
				*Error = StringToNumberError_Syntax;

			return 0;
		}
	}
	else if(Str.Length >= 2 && Str.Data[0] == '0' &&
	         ((Base == 16 && (Str.Data[1] == 'x' || Str.Data[1] == 'X')) ||
	          (Base == 8 && (Str.Data[1] == 'o' || Str.Data[1] == 'O')) ||
	          (Base == 2 && (Str.Data[1] == 'b' || Str.Data[1] == 'B'))))
	          {
	    // Strip optional base prefix
		Str.Length -= 2;
		Str.Data += 2;
	}

	if(Base < 2 || Base > 36)
	{
		if(Error)
			*Error = StringToNumberError_InvalidBase;

		return 0;
	}

	u64 Result = 0;
	u32 DigitValue;

	while(Str.Length && DigitValueForBase(*Str.Data, Base, &DigitValue))
	{
		u64 OverflowCheck = Result;

		Result *= Base;

		if(Result < OverflowCheck)
		{
			if(Error)
				*Error = StringToNumberError_Overflow;

			return 0;
		}

		Result += DigitValue;

		if(IsSigned && Result > (u64)I64_MAX + IsNegative)
		{
			if(Error)
				*Error = StringToNumberError_Overflow;

			return 0;
		}

		++Str.Data;
		--Str.Length;
	}

	if(IsNegative)
		Result = ~Result + 1; // Same as -Result but avoids compiler warning

	if(Error)
		*Error = StringToNumberError_NoError;

	return Result;
}

i64 CALL StringToI64(struct string Str, u32 Base, enum_string_to_number_error* Error)
{
	return (i64)StringToU64Impl(Str, Base, Error, true);
}

u64 CALL StringToU64(struct string Str, u32 Base, enum_string_to_number_error* Error)
{
	return StringToU64Impl(Str, Base, Error, false);
}

f64 CALL StringToF64(struct string Str, enum_string_to_number_error* Error)
{
	Str = TrimStringLeft(Str);

	if(Str.Length == 0)
	{
		if(Error)
			*Error = StringToNumberError_Syntax;

		return 0.0;
	}

	b32 Signed = false;

	if(Str.Data[0] == '-')
	{
		Signed = true;
		++Str.Data;
		--Str.Length;
	}
	else if(Str.Data[0] == '+')
	{
		++Str.Data;
		--Str.Length;
	}

	Str = TrimStringLeft(Str);

	if(Str.Length == 0)
	{
		if(Error)
			*Error = StringToNumberError_Syntax;

		return 0.0;
	}

	if(StringsAreEqualCaseInsensitive(StringLeft(Str, 3), STR("inf")))
		return Signed ? -INF : INF;

	if(StringsAreEqualCaseInsensitive(StringLeft(Str, 3), STR("nan")))
		return NAN;

	usize DigitCount = 0;
	f64 Result;

	while(DigitCount < Str.Length && ASCIIIsDigit(Str.Data[DigitCount]))
		++DigitCount;

	enum_string_to_number_error TempError;

	if(DigitCount == 0 && Str.Data[0] == '.')
	{
		Result = 0.0;
	}
	else
	{
		Result = (f64)StringToU64(StringLeft(Str, DigitCount), 10, &TempError);

		if(TempError != StringToNumberError_NoError)
		{
			if(Error)
				*Error = TempError;

			return 0.0;
		}
	}

	if(DigitCount < Str.Length && Str.Data[DigitCount] == '.')
	{
		Str = StringRight(Str, Str.Length - DigitCount - 1);

		DigitCount = 0;

		while(DigitCount < Str.Length && ASCIIIsDigit(Str.Data[DigitCount]))
			++DigitCount;

		if(DigitCount > 0)
		{
			f64 FractionalPart = (f64)StringToU64(StringLeft(Str, DigitCount), 10, &TempError);

			if(TempError != StringToNumberError_NoError)
			{
				if(Error)
					*Error = TempError;

				return 0.0;
			}

			for(u32 i = 0; i < DigitCount; ++i)
				FractionalPart *= 0.1;

			Result += FractionalPart;
		}
	}

	if(DigitCount < Str.Length && (Str.Data[DigitCount] == 'e' || Str.Data[DigitCount] == 'E'))
	{
		Str = StringRight(Str, Str.Length - DigitCount - 1);

		i64 Exponent = StringToI64(Str, 10, &TempError);

		if(TempError != StringToNumberError_NoError)
		{
			if(Error)
				*Error = TempError;

			return 0.0;
		}

		while(Exponent > 0)
		{
			--Exponent;
			Result *= 10;
		}

		while(Exponent < 0)
		{
			++Exponent;
			Result *= 0.1;
		}
	}

	if(Signed)
		Result = -Result;

	if(Error)
		*Error = StringToNumberError_NoError;

	return Result;
}

static struct string U64ToStringImpl(u64 Number, u32 Base, struct string_buffer* Buffer, b32 Signed)
{
	ASSERT(Base >= 2 && Base <= 36);

	if(Base < 2 || Base > 36)
		return StringBufferPush(Buffer, STR(""));

	u8 TempBuffer[65]; // Worst-case scenario: base 2 + sign = 65 chars
	u32 Size = 0;

	do
	{
		u64 Remainder = Number % Base;
		Number /= Base;
		TempBuffer[ARRAY_COUNT(TempBuffer) - 1 - Size] = "0123456789ABCDEFGHIJKLMNOPQRSTUVWXYZ"[Remainder];
		++Size;
	}
	while(Number > 0);

	if(Signed)
	{
		TempBuffer[ARRAY_COUNT(TempBuffer) - 1 - Size] = '-';
		++Size;
	}

	struct string Result = {0};
	u8* ResultBuffer = StringBufferPushRaw(Buffer, Size);

	if(ResultBuffer)
	{
		CopyMemory(ResultBuffer, &TempBuffer[ARRAY_COUNT(TempBuffer) - Size], Size);
		Result = MakeString(ResultBuffer, Size);
	}

	return Result;
}

struct string CALL I64ToString(i64 Number, u32 Base, struct string_buffer* Buffer)
{
	b32 Signed = Number < 0;

	return U64ToStringImpl(Signed ? (u64)-Number : (u64)Number, Base, Buffer, Signed);
}

struct string CALL U64ToString(u64 Number, u32 Base, struct string_buffer* Buffer)
{
	return U64ToStringImpl(Number, Base, Buffer, false);
}

struct string CALL F64ToString(f64 Number, u32 Precision, struct string_buffer* Buffer)
{
	if(IS_NAN(Number))
		return StringBufferPush(Buffer, STR("nan"));

	b32 Signed = false;

	if(Number < 0)
	{
		Signed = true;
		Number = -Number;
	}

	// Not correct but it is just assumed that all floats are < U64_MAX which they are in pretty much any real use case
	if(Number > (f64)U64_MAX)
		return StringBufferPush(Buffer, Signed ? STR("-inf") : STR("inf"));

	struct string Result = MakeString(Buffer->Data, 0);

	if(Signed)
		Result.Length += StringBufferPush(Buffer, STR("-")).Length;

	Result.Length += U64ToString((u64)Number, 10, Buffer).Length;

	if(Precision > 0)
	{
		f64 FractionalPart = Number - (f64)(u64)Number;

		Precision = MIN(Precision, 20); // 20 is the max length of U64

		while(Precision > 0 && FractionalPart * 10 < (f64)U64_MAX)
		{
			FractionalPart *= 10;
			--Precision;
		}

		Result.Length += StringBufferPush(Buffer, STR(".")).Length;
		Result.Length += U64ToString((u64)FractionalPart, 10, Buffer).Length;
	}

	return Result;
}

struct utf8_char CALL CodepointToUtf8(u32 Codepoint)
{
	struct utf8_char Result;

	if(Codepoint < 0x80)
	{
		Result.C[0] = (u8)Codepoint;
		Result.Size = 1;
	}
	else if(Codepoint < 0x800)
	{
		Result.C[0] = (u8)(0xC0 | ((Codepoint >> 6) & 0x1F));
		Result.C[1] = (u8)(0x80 | (Codepoint & 0x3F));
		Result.Size = 2;
	}
	else if(Codepoint < 0x10000)
	{
		Result.C[0] = (u8)(0xE0 | ((Codepoint >> 12) & 0xF));
		Result.C[1] = (u8)(0x80 | ((Codepoint >> 6) & 0x3F));
		Result.C[2] = (u8)(0x80 | (Codepoint & 0x3F));
		Result.Size = 3;
	}
	else if(Codepoint < 0x200000)
	{
		Result.C[0] = (u8)(0xF0 | ((Codepoint >> 18) & 0x7));
		Result.C[1] = (u8)(0x80 | ((Codepoint >> 12) & 0x3F));
		Result.C[2] = (u8)(0x80 | ((Codepoint >> 6) & 0x3F));
		Result.C[3] = (u8)(0x80 | (Codepoint & 0x3F));
		Result.Size = 4;
	}
	else
	{
		Result.C[0] = '?';
		Result.Size = 1;
	}

	return Result;
}

u32 CALL Utf8ToCodepoint(const u8* Char)
{
	u32 Size = Utf8CharSize(*Char);
	u32 Result;

	switch(Size)
	{
	case 1:
		Result = *Char;
		break;
	case 2:
		Result = (Char[0] & 0x1F) << 6 | (Char[1] & 0x3F);
		break;
	case 3:
		Result = (Char[0] & 0xF) << 12 | (Char[1] & 0x3F) << 6 | (Char[2] & 0x3F);
		break;
	case 4:
		Result = (Char[0] & 0x7) << 18 | (Char[1] & 0x3F) << 12 | (Char[2] & 0x3F) << 6 | (Char[3] & 0x3F);
		break;
	default:
		Result = '?';
	}

	return Result;
}

b32 CALL IsValidUtf8(const u8* Data, usize Length)
{
	for(usize i = 0; i < Length; ++i)
	{
		u8 c = Data[i];

		if((c & 0xF8) == 0xF0)
		{
			if(Length - i < 4)
				return false;

			if((Data[i + 1] & 0x80) != 0x80)
				return false;

			if((Data[i + 2] & 0x80) != 0x80)
				return false;

			if((Data[i + 3] & 0x80) != 0x80)
				return false;
		}
		else if((c & 0xF0) == 0xE0)
		{
			if(Length - i < 3)
				return false;

			if((Data[i + 1] & 0x80) != 0x80)
				return false;

			if((Data[i + 1] & 0x80) != 0x80)
				return false;
		}
		else if((c & 0xE0) == 0xC0)
		{
			if(Length - i < 2)
				return false;

			if((Data[i + 1] & 0x80) != 0x80)
				return false;
		}
		else if(c >= 128)
		{
			return false;
		}
	}

	return true;
}

u32 CALL Utf8CharCount(struct string Str)
{
	u32 Count = 0;

	for(usize i = 0; i < Str.Length; i += Utf8CharSize(Str.Data[i]))
		++Count;

	return Count;
}

u32 CALL Utf8StringLength(struct string Str)
{
	u32 Len = 0;
	b32 HaveZeroWidthJoiner = false;

	for(usize i = 0; i < Str.Length; i += Utf8CharSize(Str.Data[i]))
	{
		u32 Codepoint = Utf8ToCodepoint(Str.Data + i);

		if(!IsInvisibleCodepoint(Codepoint) && !HaveZeroWidthJoiner)
				++Len;

		HaveZeroWidthJoiner = Codepoint == CODEPOINT_ZERO_WIDTH_JOINER;
	}

	return Len;
}
