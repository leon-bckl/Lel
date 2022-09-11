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
 * Chars
 */

INLINE u32 ToUpper(u32 C){ return (C >= 'a' && C <= 'z') || (C >= 0xE0 && C <= 0xFE && C != 0xF7) ? C - 32 : C; }
INLINE u32 ToLower(u32 C){ return (C >= 'A' && C <= 'Z') || (C >= 0xC0 && C <= 0xDE && C != 0xD7) ? C + 32 : C; }
INLINE b32 IsWhitespace(u8 C){ return C == ' ' || C == '\t' || C == '\n' || C == '\r' || C == '\v' || C == '\f'; }
INLINE b32 IsDigit(u8 C){ return C >= '0' && C <= '9'; }
INLINE b32 IsAlpha(u8 C){ return (C >= 'a' && C <= 'z') || (C >= 'A' && C <= 'Z'); }
INLINE b32 IsAlphanumeric(u8 C){ return IsAlpha(C) || IsDigit(C); }

INLINE b32 IsDigitForBase(u8 C, u32 Base){
	if(C >= '0' && C <= '9')
		return (u32)(C - '0') < Base;

	u32 Upper = ToUpper(C);

	if(Upper < 128 && IsAlpha((u8)Upper))
		return Upper - 'A' + 10 < Base;

	return false;
}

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

API i32           CALL CompareStrings(struct string S1, struct string S2);
API i32           CALL CompareStringsCaseInsensitive(struct string S1, struct string S2);
API u32           CALL HashString(struct string Str);
API u32           CALL HashStringCaseInsensitive(struct string Str);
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

INLINE struct string FormatString1(struct string_buffer* Buffer, struct string Fmt, struct string Arg){
	return FormatString(Buffer, Fmt, &Arg, 1);
}

INLINE struct string FormatString2(struct string_buffer* Buffer, struct string Fmt, struct string Arg1, struct string Arg2){
	struct string Args[2];

	Args[0] = Arg1;
	Args[1] = Arg2;

	return FormatString(Buffer, Fmt, Args, 2);
}

INLINE struct string FormatString3(struct string_buffer* Buffer, struct string Fmt, struct string Arg1, struct string Arg2, struct string Arg3){
	struct string Args[3];

	Args[0] = Arg1;
	Args[1] = Arg2;
	Args[2] = Arg3;

	return FormatString(Buffer, Fmt, Args, 3);
}

INLINE struct string FormatString4(struct string_buffer* Buffer, struct string Fmt, struct string Arg1, struct string Arg2, struct string Arg3, struct string Arg4){
	struct string Args[4];

	Args[0] = Arg1;
	Args[1] = Arg2;
	Args[2] = Arg3;
	Args[3] = Arg4;

	return FormatString(Buffer, Fmt, Args, 4);
}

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

INLINE b32 StringsAreEqual(struct string S1, struct string S2){
	return S1.Length == S2.Length && CompareStrings(S1, S2) == 0;
}

INLINE b32 StringsAreEqualCaseInsensitive(struct string S1, struct string S2){
	return S1.Length == S2.Length && CompareStringsCaseInsensitive(S1, S2) == 0;
}

INLINE b32 StringStartsWith(struct string Str, struct string Start){
	return Start.Length <= Str.Length && CompareStrings(StringLeft(Str, Start.Length), Start) == 0;
}

INLINE b32 StringStartsWithCaseInsensitive(struct string Str, struct string Start){
	return Start.Length <= Str.Length && CompareStringsCaseInsensitive(StringLeft(Str, Start.Length), Start) == 0;
}

INLINE b32 StringEndsWith(struct string Str, struct string End){
	return End.Length <= Str.Length && CompareStrings(StringRight(Str, End.Length), End) == 0;
}

INLINE b32 StringEndsWithCaseInsensitive(struct string Str, struct string End){
	return End.Length <= Str.Length && CompareStringsCaseInsensitive(StringRight(Str, End.Length), End) == 0;
}

INLINE b32 StringContains(struct string S1, struct string S2){
	return FindStringIndex(S1, S2) >= 0;
}

INLINE b32 StringContainsCaseInsensitive(struct string S1, struct string S2){
	return FindStringIndexCaseInsensitive(S1, S2) >= 0;
}

/*
 * File path operations
 */

INLINE b32 IsPathSeparator(u8 C){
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
	u8 C[4];
};

INLINE struct utf8_char CodePointToUtf8(u32 CodePoint){
	struct utf8_char Result;

	if(CodePoint < 0x80){
		Result.C[0] = (u8)CodePoint;
	}else if(CodePoint < 0x800){
		Result.C[0] = (u8)(0xC0 | ((CodePoint >> 6) & 0x1F));
		Result.C[1] = (u8)(0x80 | (CodePoint & 0x3F));
	}else if(CodePoint < 0x10000){
		Result.C[0] = (u8)(0xE0 | ((CodePoint >> 12) & 0xF));
		Result.C[1] = (u8)(0x80 | ((CodePoint >> 6) & 0x3F));
		Result.C[2] = (u8)(0x80 | (CodePoint & 0x3F));
	}else if(CodePoint < 0x200000){
		Result.C[0] = (u8)(0xF0 | ((CodePoint >> 18) & 0x7));
		Result.C[1] = (u8)(0x80 | ((CodePoint >> 12) & 0x3F));
		Result.C[2] = (u8)(0x80 | ((CodePoint >> 6) & 0x3F));
		Result.C[3] = (u8)(0x80 | (CodePoint & 0x3F));
	}else{
		Result.C[0] = '?';
	}

	return Result;
}

INLINE u32 Utf8StringLength(struct string Str){
	u32 Len = 0;

	for(usize i = 0; i < Str.Length; i += Utf8CharSize(Str.Data[i]))
		++Len;

	return Len;
}

/*
 * String buffer
 */

INLINE struct string_buffer MakeStringBuffer(void* Data, usize Size){
	struct string_buffer Result;

	Result.Data = (u8*)Data;
	Result.Size = Size;
	Result.Used = 0;

	return Result;
}

API u8*           CALL StringBufferPush(struct string_buffer* Buffer, usize Size);
API struct string CALL StringBufferPushString(struct string_buffer* Buffer, struct string Str);

END_API

#endif /* LEL_STRING_INCLUDED */
