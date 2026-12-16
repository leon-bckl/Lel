#ifndef LEL_STR_H
#define LEL_STR_H

#include "global.h"

BEGIN_API

/*
 * NOTE:
 *  - All strings are utf-8
 *  - Case insensitive functions (prefixed with "i", e.g. str_icmp) only work correctly in the Latin-1 range
 *  - Functions that take a StrBuf will always push their result into it so multiple calls can be used to concatenate the resulting strings
 *  - The only exception are the str_cat and path_join functions which might not push the first string again if it is the last one that was pushed to the buffer.
 */

/*
 * Chars
 */

INLINE b32 ascii_isupr(u32 c){ return c >= 'A' && c <= 'Z'; }
INLINE b32 ascii_islwr(u32 c){ return c >= 'a' && c <= 'z'; }
INLINE u32 ascii_upr(u32 c){ return ascii_islwr(c) ? c - 32 : c; }
INLINE u32 ascii_lwr(u32 c){ return ascii_isupr(c) ? c + 32 : c; }
INLINE b32 ascii_isprint(u32 c){ return c >= 0x20 && c <= 0x7E; }
INLINE b32 ascii_isspace(u32 c){ return c == ' ' || c == '\t' || c == '\n' || c == '\r' || c == '\v' || c == '\f'; }
INLINE b32 ascii_isdigit(u32 c){ return c >= '0' && c <= '9'; }
INLINE b32 ascii_isalpha(u32 c){ return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z'); }
INLINE b32 ascii_isalnum(u32 c){ return ascii_isalpha(c) || ascii_isdigit(c); }
INLINE b32 latin1_isupr(u32 c){ return c >= 0xC0 && c <= 0xDE && c != 0xD7; }
INLINE b32 latin1_islwr(u32 c){ return c >= 0xE0 && c <= 0xFE && c != 0xF7; }
INLINE u32 latin1_upr(u32 c){ return ascii_islwr(c) || latin1_islwr(c) ? c - 32 : c; }
INLINE u32 latin1_lwr(u32 c){ return ascii_isupr(c) || latin1_isupr(c) ? c + 32 : c; }
INLINE b32 latin1_isprint(u32 c){ return ascii_isprint(c) || (c >= 0xA1 && c <= 0xFF); }

API b32 CALL ascii_isbasedigit(u32 c, u32 base);

/*
 * String buffer
 */

typedef struct StrBuf{
	u8*   data;
	usize size;
	usize used;
} StrBuf;

INLINE StrBuf make_strbuf(void* data, usize size)
{
	StrBuf result;
	result.data = (u8*)data;
	result.size = size;
	result.used = 0;
	return result;
}

#ifdef __cplusplus
	#define STR_BUF(buf) make_strbuf(buf, sizeof(buf))
#else
	#define STR_BUF(buf) (StrBuf){buf, sizeof(buf), 0}
#endif

API u8*  CALL str_push_raw(StrBuf* buffer, usize size);
API Str  CALL str_push(StrBuf* buffer, Str str);
API void CALL str_clear(StrBuf* buffer);

/*
 * String
 */

API usize CALL cstr_len(const char* str);
API Str   CALL str_from_cstr(const char* cStr);
API Str   CALL str_mid(Str str, usize first, usize count);
API Str   CALL str_left(Str str, usize count);
API Str   CALL str_right(Str str, usize count);
API Str   CALL str_ltrim(Str str);
API Str   CALL str_rtrim(Str str);
API Str   CALL str_trim(Str str);
API i32   CALL str_cmp(Str s1, Str s2);
API i32   CALL str_icmp(Str s1, Str s2);
API b32   CALL str_eq(Str s1, Str s2);
API b32   CALL str_ieq(Str s1, Str s2);
API b32   CALL str_prefix(Str str, Str prefix);
API b32   CALL str_iprefix(Str str, Str prefix);
API b32   CALL str_suffix(Str str, Str suffix);
API b32   CALL str_isuffix(Str str, Str suffix);
API b32   CALL str_contains(Str s1, Str s2);
API b32   CALL str_icontains(Str s1, Str s2);
API isize CALL str_find(Str haystack, Str needle);
API isize CALL str_ifind(Str haystack, Str needle);
API Str   CALL str_upr(Str str, StrBuf* buffer);
API Str   CALL str_lwr(Str str, StrBuf* buffer);
API Str   CALL str_cat(Str s1, Str s2, StrBuf* buffer);
API Str   CALL str_repl(Str pattern, Str replacement, Str str, StrBuf* buffer);
API Str   CALL str_irepl(Str pattern, Str replacement, Str str, StrBuf* buffer);
API Str   CALL str_esc(Str str, StrBuf* buffer);
API Str   CALL str_unesc(Str str, StrBuf* buffer);
API Str   CALL str_fmt(StrBuf* buffer, Str fmt, Str* args, u32 argCount);
API Str   CALL str_fmt1(StrBuf* buffer, Str fmt, Str arg);
API Str   CALL str_fmt2(StrBuf* buffer, Str fmt, Str arg1, Str arg2);
API Str   CALL str_fmt3(StrBuf* buffer, Str fmt, Str arg1, Str arg2, Str arg3);
API Str   CALL str_fmt4(StrBuf* buffer, Str fmt, Str arg1, Str arg2, Str arg3, Str arg4);
API u32   CALL str_hash(Str str);
API u32   CALL str_ihash(Str str);

/*
 * File path operations
 */

INLINE b32 path_issep(u32 c)
{
#ifdef OS_WINDOWS
	return c == '/' || c == '\\';
#else
	return c == '/';
#endif
}

API Str CALL path_ext(Str path);
API Str CALL path_filename(Str path);
API Str CALL path_stripext(Str path);
API Str CALL path_dir(Str path);
API Str CALL path_join(Str p1, Str p2, StrBuf* buffer);

/*
 * Conversion
 */

ENUM(StrToNumErr, u32){
	StrToNum_NoError,
	StrToNum_Overflow,
	StrToNum_InvalidBase,
	StrToNum_Syntax
};

API i64 CALL str_to_i64(Str str, u32 base, StrToNumErr* error);
API u64 CALL str_to_u64(Str str, u32 base, StrToNumErr* error);
API f64 CALL str_to_f64(Str str, StrToNumErr* error);
API Str CALL str_from_i64(i64 number, u32 base, StrBuf* buffer);
API Str CALL str_from_u64(u64 number, u32 base, StrBuf* buffer);
API Str CALL str_from_f64(f64 number, u32 precision, StrBuf* buffer);

/*
 * UTF-8
 */

INLINE u32 utf8_charsize(u8 c)
{
	if((c & 0xF8) == 0xF0)
		return 4;
	else if((c & 0xF0) == 0xE0)
		return 3;
	else if((c & 0xE0) == 0xC0)
		return 2;

	return 1;
}

API u32 CALL utf8_decode(const u8* ch);
API u32 CALL utf8_encode(u32 codepoint, u8* buffer);

END_API

#endif /* LEL_STR_H */
