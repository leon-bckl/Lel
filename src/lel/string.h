#ifndef LEL_STRING_H
#define LEL_STRING_H

#include "global.h"

BEGIN_API

/*
 * NOTE:
 *  - All strings are utf-8
 *  - Anything called 'case insensitive' only works correctly in the Latin-1 range
 *  - Functions that take a StringBuffer will always push their result into it so multiple calls can be used to concatenate the resulting strings
 *  - The only exception are the StringConcat and PathConcat functions which might not push the first string again if it is the last one that was pushed to the buffer.
 */

/*
 * Chars
 */

INLINE b32 AsciiIsUpper(u32 c){ return c >= 'A' && c <= 'Z'; }
INLINE b32 AsciiIsLower(u32 c){ return c >= 'a' && c <= 'z'; }
INLINE u32 AsciiToUpper(u32 c){ return AsciiIsLower(c) ? c - 32 : c; }
INLINE u32 AsciiToLower(u32 c){ return AsciiIsUpper(c) ? c + 32 : c; }
INLINE b32 AsciiIsPrintable(u32 c){ return c >= 0x20 && c <= 0x7E; }
INLINE b32 AsciiIsWhitespace(u32 c){ return c == ' ' || c == '\t' || c == '\n' || c == '\r' || c == '\v' || c == '\f'; }
INLINE b32 AsciiIsDigit(u32 c){ return c >= '0' && c <= '9'; }
INLINE b32 AsciiIsAlpha(u32 c){ return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z'); }
INLINE b32 AsciiIsAlphanumeric(u32 c){ return AsciiIsAlpha(c) || AsciiIsDigit(c); }
INLINE b32 Latin1IsUpper(u32 c){ return c >= 0xC0 && c <= 0xDE && c != 0xD7; }
INLINE b32 Latin1IsLower(u32 c){ return c >= 0xE0 && c <= 0xFE && c != 0xF7; }
INLINE u32 Latin1ToUpper(u32 c){ return AsciiIsLower(c) || Latin1IsLower(c) ? c - 32 : c; }
INLINE u32 Latin1ToLower(u32 c){ return AsciiIsUpper(c) || Latin1IsUpper(c) ? c + 32 : c; }
INLINE b32 Latin1IsPrintable(u32 c){ return AsciiIsPrintable(c) || (c >= 0xA1 && c <= 0xFF); }

API b32 CALL AsciiIsDigitForBase(u32 c, u32 base);

/*
 * String buffer
 */

typedef struct StringBuffer{
	u8*   data;
	usize size;
	usize used;
} StringBuffer;

INLINE StringBuffer MakeStringBuffer(void* data, usize size)
{
	StringBuffer result;
	result.data = (u8*)data;
	result.size = size;
	result.used = 0;
	return result;
}

#ifdef __cplusplus
	#define STR_BUFFER(buf) MakeStringBuffer(buf, sizeof(buf))
#else
	#define STR_BUFFER(buf) (StringBuffer){buf, sizeof(buf), 0}
#endif

/*
 * String buffer
 */

API u8*     CALL StringBufferPushRaw(StringBuffer* buffer, usize size);
API String  CALL StringBufferPush(StringBuffer* buffer, String str);
API void    CALL StringBufferClear(StringBuffer* buffer);

/*
 * String
 */

API usize  CALL CStringLength(const char* str);
API String CALL StringFromCString(const char* cStr);
API String CALL StringMid(String str, usize first, usize count);
API String CALL StringLeft(String str, usize count);
API String CALL StringRight(String str, usize count);
API String CALL StringTrimLeft(String str);
API String CALL StringTrimRight(String str);
API String CALL StringTrim(String str);
API i32    CALL StringCompare(String s1, String s2);
API i32    CALL StringCompareCaseInsensitive(String s1, String s2);
API b32    CALL StringEqual(String s1, String s2);
API b32    CALL StringEqualCaseInsensitive(String s1, String s2);
API b32    CALL StringStartsWith(String str, String start);
API b32    CALL StringStartsWithCaseInsensitive(String str, String start);
API b32    CALL StringEndsWith(String str, String end);
API b32    CALL StringEndsWithCaseInsensitive(String str, String end);
API b32    CALL StringContains(String s1, String s2);
API b32    CALL StringContainsCaseInsensitive(String s1, String s2);
API isize  CALL StringFind(String haystack, String needle);
API isize  CALL StringFindCaseInsensitive(String haystack, String needle);
API String CALL StringToUpper(String str, StringBuffer* buffer);
API String CALL StringToLower(String str, StringBuffer* buffer);
API String CALL StringConcat(String s1, String s2, StringBuffer* buffer);
API String CALL StringReplace(String pattern, String replacement, String str, StringBuffer* buffer);
API String CALL StringReplaceCaseInsensitive(String pattern, String replacement, String str, StringBuffer* buffer);
API String CALL StringEscape(String str, StringBuffer* buffer);
API String CALL StringUnescape(String str, StringBuffer* buffer);
API String CALL StringFormat(StringBuffer* buffer, String fmt, String* args, u32 argCount);
API String CALL StringFormat1(StringBuffer* buffer, String fmt, String arg);
API String CALL StringFormat2(StringBuffer* buffer, String fmt, String arg1, String arg2);
API String CALL StringFormat3(StringBuffer* buffer, String fmt, String arg1, String arg2, String arg3);
API String CALL StringFormat4(StringBuffer* buffer, String fmt, String arg1, String arg2, String arg3, String arg4);
API u32    CALL StringHash(String str);
API u32    CALL StringHashCaseInsensitive(String str);

/*
 * File path operations
 */

INLINE b32 IsPathSeparator(u32 c)
{
#if PLATFORM_WINDOWS
	return c == '/' || c == '\\';
#else
	return c == '/';
#endif
}

API String CALL PathFileExtension(String path);
API String CALL PathFileName(String path);
API String CALL PathBaseName(String path);
API String CALL PathWithoutFileName(String path);
API String CALL PathConcat(String p1, String p2, StringBuffer* buffer);

/*
 * Conversion
 */

ENUM(StringToNumberError, u32){
	StringToNumberError_NoError,
	StringToNumberError_Overflow,
	StringToNumberError_InvalidBase,
	StringToNumberError_Syntax
};

API i64    CALL StringToI64(String str, u32 base, StringToNumberError* error);
API u64    CALL StringToU64(String str, u32 base, StringToNumberError* error);
API f64    CALL StringToF64(String str, StringToNumberError* error);
API String CALL I64ToString(i64 number, u32 base, StringBuffer* buffer);
API String CALL U64ToString(u64 number, u32 base, StringBuffer* buffer);
API String CALL F64ToString(f64 number, u32 precision, StringBuffer* buffer);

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

API u32 CALL Utf8ToCodepoint(const u8* ch);
API u32 CALL Utf8FromCodepoint(u32 codepoint, u8* buffer);

END_API

#endif /* LEL_STRING_H */
