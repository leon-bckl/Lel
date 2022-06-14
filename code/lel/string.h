#ifndef LEL_STRING_INCLUDED
#define LEL_STRING_INCLUDED

#include "global.h"

BEGIN_API

/*
 * NOTE:
 *   All strings are utf-8
 *   Anything called 'case insensitive' only works correctly in the Latin-1 range
 */

/*
 * String buffer
 */

struct string_buffer{
	u8*   Data;
	usize Size;
	usize Used;
};

#ifdef __cplusplus
	#define STR_BUFFER(buf) {buf, sizeof(buf), 0}
#else
	#define STR_BUFFER(buf) (struct string_buffer){buf, sizeof(buf), 0}
#endif

INLINE struct string_buffer MakeStringBuffer(void* Data, usize Size){
	struct string_buffer Result;

	Result.Data = (u8*)Data;
	Result.Size = Size;
	Result.Used = 0;

	return Result;
}

struct string StringBufferPush(struct string_buffer* Buffer, struct string Str);

/*
 * Misc
 */

INLINE b8 IsWhitespace(u8 c){ return c == ' ' || c == '\t' || c == '\n' || c == '\r' || c == '\v' || c == '\f'; }
INLINE b8 IsDigit(u8 c){ return c >= '0' && c <= '9'; }
INLINE b8 IsAlpha(u8 c){ return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z'); }
INLINE b8 IsAlphanumeric(u8 c){ return IsAlpha(c) || IsDigit(c); }

/*
 * String
 */

INLINE struct string MakeString(const u8* Data, usize Size){
	struct string Result;

	Result.Data = Data;
	Result.Length = Size;

	return Result;
}

INLINE usize CStringLength(const char* Str){
	const char* P = Str;

	while(*P)
		++P;

	return (usize)(P - Str);
}

INLINE struct string StringFromCString(const char* CStr){
	struct string Result;

	Result.Data = (const u8*)CStr;
	Result.Length = CStringLength(CStr);

	return Result;
}

INLINE struct string Substring(struct string Str, usize First, usize Count){
	if(First >= Str.Length)
		return STR("");

	Str.Data += First;
	Str.Length = Str.Length - First;
	Str.Length = MIN(Str.Length, Count);

	return Str;
}

INLINE struct string TrimStringLeft(struct string Str){
	while(Str.Length > 0 && IsWhitespace(*Str.Data)){
		++Str.Data;
		--Str.Length;
	}

	return Str;
}

INLINE struct string TrimStringRight(struct string Str){
	while(Str.Length > 0 && IsWhitespace(Str.Data[Str.Length - 1]))
		--Str.Length;

	return Str;
}

INLINE struct string TrimString(struct string Str){
	Str = TrimStringLeft(Str);
	Str = TrimStringRight(Str);

	return Str;
}

struct string StringToUpper(struct string Str, struct string_buffer* Buffer);
struct string StringToLower(struct string Str, struct string_buffer* Buffer);
struct string ConcatenateStrings(struct string S1, struct string S2, struct string_buffer* Buffer);
i32           CompareStrings(struct string S1, struct string S2);
i32           CompareStringsCaseInsensitive(struct string S1, struct string S2);
u32           HashString(struct string Str);
u32           HashStringCaseInsensitive(struct string Str);
isize         FindStringIndex(struct string Haystack, struct string Needle);
isize         FindStringIndexCaseInsensitive(struct string Haystack, struct string Needle);
struct string ReplaceString(struct string Pattern, struct string Replacement, struct string Str, struct string_buffer* Buffer);
struct string ReplaceStringCaseInsensitive(struct string Pattern, struct string Replacement, struct string Str, struct string_buffer* Buffer);

INLINE struct string StringLeft(struct string Str, usize Count){
	Str.Length = MIN(Str.Length, Count);

	return Str;
}

INLINE struct string StringRight(struct string Str, usize Count){
	usize Length = MIN(Str.Length, Count);

	Str.Data += Str.Length - Count;
	Str.Length = Length;

	return Str;
}

INLINE b8 StringsAreEqual(struct string S1, struct string S2){
	return S1.Length == S2.Length && CompareStrings(S1, S2) == 0;
}

INLINE b8 StringsAreEqualCaseInsensitive(struct string S1, struct string S2){
	return S1.Length == S2.Length && CompareStringsCaseInsensitive(S1, S2) == 0;
}

INLINE b8 StringStartsWith(struct string Str, struct string Start){
	return Start.Length <= Str.Length && CompareStrings(StringLeft(Str, Start.Length), Start) == 0;
}

INLINE b8 StringStartsWithCaseInsensitive(struct string Str, struct string Start){
	return Start.Length <= Str.Length && CompareStringsCaseInsensitive(StringLeft(Str, Start.Length), Start) == 0;
}

INLINE b8 StringEndsWith(struct string Str, struct string End){
	return End.Length <= Str.Length && CompareStrings(StringRight(Str, End.Length), End) == 0;
}

INLINE b8 StringEndsWithCaseInsensitive(struct string Str, struct string End){
	return End.Length <= Str.Length && CompareStringsCaseInsensitive(StringRight(Str, End.Length), End) == 0;
}

INLINE b8 StringContains(struct string S1, struct string S2){
	return FindStringIndex(S1, S2) >= 0;
}

INLINE b8 StringContainsCaseInsensitive(struct string S1, struct string S2){
	return FindStringIndexCaseInsensitive(S1, S2) >= 0;
}

/*
 * File path operations
 */

INLINE b8 IsPathSeparator(u8 C){
#if PLATFORM_WINDOWS
	return C == '/' || C == '\\';
#else
	return C == '/';
#endif
}

INLINE struct string FileExtensionFromPath(struct string Path){
	for(usize i = Path.Length; i > 0; --i){
		if(Path.Data[i - 1] == '.')
			return MakeString(Path.Data + i, Path.Length - i);

		if(IsPathSeparator(Path.Data[i - 1]))
			break;
	}

	return STR("");
}

INLINE struct string FileNameFromPath(struct string Path){
	for(usize i = Path.Length; i > 0; --i){
		if(IsPathSeparator(Path.Data[i - 1])){
			Path.Data += i;
			Path.Length -= i;
			break;
		}
	}

	return Path;
}

INLINE struct string FileNameWithoutExtension(struct string Path){
	for(usize i = Path.Length; i > 0; --i){
		if(Path.Data[i - 1] == '.'){
			Path.Length = i - 1;
			break;
		}

		if(IsPathSeparator(Path.Data[i - 1]))
			break;
	}

	return Path;
}

INLINE struct string PathWithoutFileName(struct string Path){
	for(usize i = Path.Length; i > 0; --i){
		if(IsPathSeparator(Path.Data[i - 1])){
			Path.Length = i;

			return Path;
		}
	}

	return STR("");
}

INLINE struct string ConcatenatePaths(struct string P1, struct string P2, struct string_buffer* Buffer){
	struct string Result;

	if(P1.Length > 0 && !IsPathSeparator(P1.Data[P1.Length - 1]) && (P2.Length == 0 || !IsPathSeparator(P2.Data[0]))){
		Result = ConcatenateStrings(P1, STR("/"), Buffer);
		Result = ConcatenateStrings(Result, P2, Buffer);
	}else{
		Result = ConcatenateStrings(P1, P2, Buffer);
	}

	return Result;
}

/*
 * Conversion
 */

i64           StringToI64(struct string Str, b8* Error);
u64           StringToU64(struct string Str, b8* Error);
struct string I64ToString(i64 Number, struct string_buffer* Buffer);
struct string U64ToString(u64 Number, struct string_buffer* Buffer);

/*
 * UTF-8
 */

INLINE u32 Utf8CharSize(u8 c){
	if((c & 0xF8) == 0xF0)
		return 4;
	else if((c & 0xF0) == 0xE0)
		return 3;
	else if((c & 0xE0) == 0xC0)
		return 2;

	return 1;
}

INLINE u32 Utf8ToCodePoint(const u8* Char){
	u32 Size = Utf8CharSize(*Char);
	u32 Result;

	switch(Size){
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

struct utf8_char{
	u8 Components[4];
};

INLINE struct utf8_char CodePointToUtf8(u32 CodePoint){
	struct utf8_char Result;

	if(CodePoint < 0x80){
		Result.Components[0] = (u8)CodePoint;
	}else if(CodePoint < 0x800){
		Result.Components[0] = (u8)(0xC0 | ((CodePoint >> 6) & 0x1F));
		Result.Components[1] = (u8)(0x80 | (CodePoint & 0x3F));
	}else if(CodePoint < 0x10000){
		Result.Components[0] = (u8)(0xE0 | ((CodePoint >> 12) & 0xF));
		Result.Components[1] = (u8)(0x80 | ((CodePoint >> 6) & 0x3F));
		Result.Components[2] = (u8)(0x80 | (CodePoint & 0x3F));
	}else if(CodePoint < 0x200000){
		Result.Components[0] = (u8)(0xF0 | ((CodePoint >> 18) & 0x7));
		Result.Components[1] = (u8)(0x80 | ((CodePoint >> 12) & 0x3F));
		Result.Components[2] = (u8)(0x80 | ((CodePoint >> 6) & 0x3F));
		Result.Components[3] = (u8)(0x80 | (CodePoint & 0x3F));
	}else{
		Result.Components[0] = '?';
	}

	return Result;
}

INLINE u32 Utf8StringLength(struct string Str){
	u32 Len = 0;

	for(usize i = 0; i < Str.Length; ++i)
		Len += Utf8CharSize(Str.Data[i]);

	return Len;
}

END_API

#endif // LEL_STRING_INCLUDED
