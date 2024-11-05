#ifndef LEL_STRING_INCLUDED
#define LEL_STRING_INCLUDED

#include "global.h"

BEGIN_API

/*
 * NOTE:
 *   - All strings are utf-8
 *   - Anything called 'case insensitive' only works correctly in the Latin-1 range
 *   - Functions that take a string_buffer will always push their result into it so multiple calls can be used to concatenate the resulting strings
 *   - The only exception are the ConcatenateStrings and ConcantenatePaths functions which might only push the second string if the first is the one that was most recently pushed for more efficient buffer usage
 */

/*
 * Chars
 */

INLINE b32 IsUpperAscii(u32 C){ return C >= 'A' && C <= 'Z'; }
INLINE b32 IsLowerAscii(u32 C){ return C >= 'a' && C <= 'z'; }
INLINE u32 ToUpperAscii(u32 C){ return IsLowerAscii(C) ? C - 32 : C; }
INLINE u32 ToLowerAscii(u32 C){ return IsUpperAscii(C) ? C + 32 : C; }
INLINE b32 IsPrintableAscii(u32 C){ return C >= 0x20 && C <= 0x7E; }
INLINE b32 IsWhitespaceAscii(u32 C){ return C == ' ' || C == '\t' || C == '\n' || C == '\r' || C == '\v' || C == '\f'; }
INLINE b32 IsDigitAscii(u32 C){ return C >= '0' && C <= '9'; }
INLINE b32 IsAlphaAscii(u32 C){ return (C >= 'a' && C <= 'z') || (C >= 'A' && C <= 'Z'); }
INLINE b32 IsAlphanumericAscii(u32 C){ return IsAlphaAscii(C) || IsDigitAscii(C); }
INLINE b32 IsUpperLatin1(u32 C){ return C >= 0xC0 && C <= 0xDE && C != 0xD7; }
INLINE b32 IsLowerLatin1(u32 C){ return C >= 0xE0 && C <= 0xFE && C != 0xF7; }
INLINE u32 ToUpperLatin1(u32 C){ return IsLowerAscii(C) || IsLowerLatin1(C) ? C - 32 : C; }
INLINE u32 ToLowerLatin1(u32 C){ return IsUpperAscii(C) || IsUpperLatin1(C) ? C + 32 : C; }
INLINE b32 IsPrintableLatin1(u32 C){ return IsPrintableAscii(C) || (C >= 0xA1 && C <= 0xFF); }

API b32 CALL IsDigitForBaseAscii(u32 C, u32 Base);

/*
 * String buffer
 */

struct string_buffer{
	u8*   Data;
	usize Size;
	usize Used;
};

INLINE struct string_buffer MakeStringBuffer(void* Data, usize Size)
{
	struct string_buffer Result;
	Result.Data = (u8*)Data;
	Result.Size = Size;
	Result.Used = 0;
	return Result;
}

#ifdef __cplusplus
	#define STR_BUFFER(buf) MakeStringBuffer(buf, sizeof(buf))
#else
	#define STR_BUFFER(buf) (struct string_buffer){buf, sizeof(buf), 0}
#endif

/*
 * String buffer
 */

API u8*           CALL StringBufferPushRaw(struct string_buffer* Buffer, usize Size);
API struct string CALL StringBufferPush(struct string_buffer* Buffer, struct string Str);
API void          CALL StringBufferClear(struct string_buffer* Buffer);

/*
 * String
 */

API usize         CALL CStringLength(const char* Str);
API struct string CALL StringFromCString(const char* CStr);
API struct string CALL Substring(struct string Str, usize First, usize Count);
API struct string CALL StringLeft(struct string Str, usize Count);
API struct string CALL StringRight(struct string Str, usize Count);
API struct string CALL TrimStringLeft(struct string Str);
API struct string CALL TrimStringRight(struct string Str);
API struct string CALL TrimString(struct string Str);
API i32           CALL CompareStrings(struct string S1, struct string S2);
API i32           CALL CompareStringsCaseInsensitive(struct string S1, struct string S2);
API b32           CALL StringsAreEqual(struct string S1, struct string S2);
API b32           CALL StringsAreEqualCaseInsensitive(struct string S1, struct string S2);
API b32           CALL StringStartsWith(struct string Str, struct string Start);
API b32           CALL StringStartsWithCaseInsensitive(struct string Str, struct string Start);
API b32           CALL StringEndsWith(struct string Str, struct string End);
API b32           CALL StringEndsWithCaseInsensitive(struct string Str, struct string End);
API b32           CALL StringContains(struct string S1, struct string S2);
API b32           CALL StringContainsCaseInsensitive(struct string S1, struct string S2);
API isize         CALL FindStringIndex(struct string Haystack, struct string Needle);
API isize         CALL FindStringIndexCaseInsensitive(struct string Haystack, struct string Needle);
API struct string CALL StringToUpper(struct string Str, struct string_buffer* Buffer);
API struct string CALL StringToLower(struct string Str, struct string_buffer* Buffer);
API struct string CALL ConcatenateStrings(struct string S1, struct string S2, struct string_buffer* Buffer);
API struct string CALL ReplaceString(struct string Pattern, struct string Replacement, struct string Str, struct string_buffer* Buffer);
API struct string CALL ReplaceStringCaseInsensitive(struct string Pattern, struct string Replacement, struct string Str, struct string_buffer* Buffer);
API struct string CALL EscapeString(struct string Str, struct string_buffer* Buffer);
API struct string CALL UnescapeString(struct string Str, struct string_buffer* Buffer);
API struct string CALL FormatString(struct string_buffer* Buffer, struct string Fmt, struct string* Args, u32 ArgCount);
API struct string CALL FormatString1(struct string_buffer* Buffer, struct string Fmt, struct string Arg);
API struct string CALL FormatString2(struct string_buffer* Buffer, struct string Fmt, struct string Arg1, struct string Arg2);
API struct string CALL FormatString3(struct string_buffer* Buffer, struct string Fmt, struct string Arg1, struct string Arg2, struct string Arg3);
API struct string CALL FormatString4(struct string_buffer* Buffer, struct string Fmt, struct string Arg1, struct string Arg2, struct string Arg3, struct string Arg4);
API u32           CALL HashString(struct string Str);
API u32           CALL HashStringCaseInsensitive(struct string Str);

/*
 * File path operations
 */

INLINE b32 IsPathSeparator(u32 C)
{
#if PLATFORM_WINDOWS
	return C == '/' || C == '\\';
#else
	return C == '/';
#endif
}

API struct string CALL FileExtensionFromPath(struct string Path);
API struct string CALL FileNameFromPath(struct string Path);
API struct string CALL FileNameWithoutExtension(struct string Path);
API struct string CALL PathWithoutFileName(struct string Path);
API struct string CALL ConcatenatePaths(struct string P1, struct string P2, struct string_buffer* Buffer);
API struct string CALL MakeValidDirectoryOrFileName(struct string Name, b32 AllowSpaces, struct string_buffer* Buffer);

/*
 * Conversion
 */

ENUM(string_to_number_error, u32){
	StringToNumberError_NoError,
	StringToNumberError_Overflow,
	StringToNumberError_InvalidBase,
	StringToNumberError_Syntax
};

API i64           CALL StringToI64(struct string Str, u32 Base, enum_string_to_number_error* Error);
API u64           CALL StringToU64(struct string Str, u32 Base, enum_string_to_number_error* Error);
API f64           CALL StringToF64(struct string Str, enum_string_to_number_error* Error);
API struct string CALL I64ToString(i64 Number, u32 Base, struct string_buffer* Buffer);
API struct string CALL U64ToString(u64 Number, u32 Base, struct string_buffer* Buffer);
API struct string CALL F64ToString(f64 Number, u32 Precision, struct string_buffer* Buffer);

/*
 * UTF-8
 */

INLINE u32 Utf8CharSize(u8 c)
{
	if((c & 0xF8) == 0xF0)
		return 4;
	else if((c & 0xF0) == 0xE0)
		return 3;
	else if((c & 0xE0) == 0xC0)
		return 2;

	return 1;
}

API u32 CALL CodepointToUtf8(u32 Codepoint, u8* Buffer);
API u32 CALL Utf8ToCodepoint(const u8* Char);

END_API

#endif /* LEL_STRING_INCLUDED */
