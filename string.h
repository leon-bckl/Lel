#ifndef LEL_STRING_INCLUDED
#define LEL_STRING_INCLUDED

#include "global.h"

BEGIN_API

struct string_buffer{
	char*    Data;
	mem_size Size;
	mem_size Used;
};

#ifdef __cplusplus
	#define STR_BUFFER(buf) {buf, sizeof(buf), 0}
#else
	#define STR_BUFFER(buf) (struct string_buffer){buf, sizeof(buf), 0}
#endif

INLINE struct string_buffer MakeStringBuffer(char* Data, mem_size Size){
	struct string_buffer Result;

	Result.Data = Data;
	Result.Size = Size;
	Result.Used = 0;

	return Result;
}

INLINE b8 IsWhitespace(char c){ return c == ' ' || c == '\t' || c == '\n' || c == '\r'; }
INLINE b8 IsDigit(char c){ return c >= '0' && c <= '9'; }
INLINE b8 IsAlpha(char c){ return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z'); }
INLINE b8 IsAlphanumeric(char c){ return IsAlpha(c) || IsDigit(c); }
INLINE b8 IsAlphaLatin1(char c){ return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || ((u8)c >= 0xE0 && (u8)c <= 0xFE && (u8)c != 0xF7) || ((u8)c >= 0xC0 && (u8)c <= 0xDE && (u8)c != 0xD7); }
INLINE char ToUpper(char c){ return (c >= 'a' && c <= 'z') || ((u8)c >= 0xE0 && (u8)c <= 0xFE && (u8)c != 0xF7) ? (char)(u8)c - 32 : c; }
INLINE char ToLower(char c){ return (c >= 'A' && c <= 'Z') || ((u8)c >= 0xC0 && (u8)c <= 0xDE && (u8)c != 0xD7) ? (char)(u8)c + 32 : c; }

INLINE struct string MakeString(const char* Data, mem_size Size){
	struct string Result;

	Result.Data = Data;
	Result.Length = Size;

	return Result;
}

INLINE mem_size CStringLength(const char* Str){
	const char* P = Str;

	while(*P)
		++P;

	return (mem_size)(P - Str);
}

INLINE struct string StringFromCString(const char* CStr){
	struct string Result;

	Result.Data = CStr;
	Result.Length = CStringLength(CStr);

	return Result;
}

#define C_STR(str) StringFromCString(str)

INLINE struct string Substring(struct string Str, mem_size First, mem_size Count){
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

struct string StringBufferPush(struct string_buffer* Buffer, struct string Str);
struct string StringToUpper(struct string Str, struct string_buffer* Buffer);
struct string StringToLower(struct string Str, struct string_buffer* Buffer);
struct string ConcatenateStrings(struct string S1, struct string S2, struct string_buffer* Buffer);
i32 CompareStrings(struct string S1, struct string S2);
i32 CompareStringsCaseInsensitive(struct string S1, struct string S2);
u32 HashString(struct string Str);
u32 HashStringCaseInsensitive(struct string Str);

INLINE struct string StringLeft(struct string Str, mem_size Count){
	Str.Length = MIN(Str.Length, Count);

	return Str;
}

INLINE struct string StringRight(struct string Str, mem_size Count){
	mem_size Length = MIN(Str.Length, Count);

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

/*
 * File path operations
 */

INLINE b8 IsPathSeparator(char C){
#if PLATFORM_WINDOWS
	return C == '/' || C == '\\';
#else
	return C == '/';
#endif
}

INLINE struct string FileExtensionFromPath(struct string Path){
	for(mem_size i = Path.Length; i > 0; --i){
		if(Path.Data[i - 1] == '.')
			return MakeString(Path.Data + i, Path.Length - i);
		else if(IsPathSeparator(Path.Data[i - 1]))
			break;
	}

	return STR("");
}

INLINE struct string FileNameFromPath(struct string Path){
	for(mem_size i = Path.Length; i > 0; --i){
		if(IsPathSeparator(Path.Data[i - 1])){
			Path.Data += i;
			Path.Length -= i;
			break;
		}
	}

	return Path;
}

INLINE struct string FileNameWithoutExtension(struct string Path){
	for(mem_size i = Path.Length; i > 0; --i){
		if(Path.Data[i - 1] == '.'){
			Path.Length = i - 1;
			break;
		}else if(IsPathSeparator(Path.Data[i - 1])){
			break;
		}
	}

	return Path;
}

INLINE struct string PathWithoutFileName(struct string Path){
	for(mem_size i = Path.Length; i > 0; --i){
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
 * UTF-8
 */

INLINE u32 Utf8CharSize(char c){
	if((c & 0xF8) == 0xF0)
		return 4;
	else if((c & 0xF0) == 0xE0)
		return 3;
	else if((c & 0xE0) == 0xC0)
		return 2;

	return 1;
}

INLINE u32 Utf8StringLength(struct string Str){
	u32 Len = 0;

	for(mem_size i = 0; i < Str.Length; ++i)
		Len  += Utf8CharSize(Str.Data[i]);

	return Len;
}

INLINE u32 CodePointFromUtf8(const char* Char){
	u32 Size = Utf8CharSize(*Char);
	u32 Result = 0;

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
	}

	return Result;
}

/*
 * String to int
 */

i64           StringToI64(struct string Str, b8* Error);
u64           StringToU64(struct string Str, b8* Error);
struct string I64ToString(i64 Number, struct string_buffer* Buffer);
struct string U64ToString(u64 Number, struct string_buffer* Buffer);

END_API

#endif // LEL_STRING_INCLUDED
