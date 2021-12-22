#ifndef LEL_STRING_INCLUDED
#define LEL_STRING_INCLUDED

#include "global.h"

BEGIN_API

INLINE b8 IsWhitespace(char c){ return c == ' ' || c == '\t' || c == '\n' || c == '\r'; }
INLINE b8 IsDigit(char c){ return c >= '0' && c <= '9'; }
INLINE b8 IsAlpha(char c){ return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z'); }
INLINE b8 IsAlphanumeric(char c){ return IsAlpha(c) || IsDigit(c); }

INLINE char ToUpper(char c){ return c >= 'a' && c <= 'z' ? c - 32 : c; }
INLINE char ToLower(char c){ return c >= 'A' && c <= 'Z' ? c + 32 : c; }

INLINE i32 CompareStrings(struct string S1, struct string S2){
	i32 Result = 0;

	for(mem_size i = 0; i < MIN(S1.Size, S2.Size); ++i){
		if(S1.Data[i] != S2.Data[i]){
			Result = S1.Data[i] - S2.Data[i];

			break;
		}
	}

	if(Result == 0){
		if(S1.Size > S2.Size)
			Result = 1;
		else if(S1.Size > S2.Size)
			Result = -1;
	}

	return Result;
}

INLINE i32 CompareStringsCaseInsensitive(struct string S1, struct string S2){
	i32 Result = 0;

	for(mem_size i = 0; i < MIN(S1.Size, S2.Size); ++i){
		char Lower1 = ToLower(S1.Data[i]);
		char Lower2 = ToLower(S2.Data[i]);

		if(Lower1 !=  Lower2){
			Result = Lower1 - Lower2;

			break;
		}
	}

	if(Result == 0){
		if(S1.Size > S2.Size)
			Result = 1;
		else if(S1.Size > S2.Size)
			Result = -1;
	}

	return Result;
}

// Hash function from https://stackoverflow.com/a/7666577/5257359
// Good enough for now...

INLINE u32 HashString(struct string Str){
	u32 Hash = 5381;

	for(mem_size i = 0; i < Str.Size; ++i)
		Hash = ((Hash << 5) + Hash) + Str.Data[i];

	return Hash;
}

INLINE u32 HashStringCaseInsensitive(struct string Str){
	u32 Hash = 5381;

	for(mem_size i = 0; i < Str.Size; ++i)
		Hash = ((Hash << 5) + Hash) + ToLower(Str.Data[i]);

	return Hash;
}

INLINE struct string MakeString(const char* Data, mem_size Size){
	struct string Result;

	Result.Data = Data;
	Result.Size = Size;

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
	Result.Size = CStringLength(CStr);

	return Result;
}

#define C_STR(str) StringFromCString(str)

/*
 * File path operations
 */

INLINE struct string FileExtensionFromPath(struct string Path){
	for(mem_size i = Path.Size; i > 0; --i){
		if(Path.Data[i - 1] == '.'){
			return MakeString(Path.Data + i, Path.Size - i);
		}else if(Path.Data[i - 1] == '/'
#if PLATFORM_WINDOWS
				|| Path.Data[i -1] == '\\'
#endif
		){
			break;
		}
	}

	return STR_LIT("");
}

INLINE struct string FileNameFromPath(struct string Path){
	for(mem_size i = Path.Size; i > 0; --i){
		if(Path.Data[i - 1] == '/'
#if PLATFORM_WINDOWS
		   || Path.Data[i - 1] == '\\'
#endif
		){
			Path.Data += i;
			Path.Size -= i;
			break;
		}
	}

	return Path;
}

INLINE struct string PathWithoutFileName(struct string Path){
	for(mem_size i = Path.Size; i > 0; --i){
		if(Path.Data[i - 1] == '/'
#if PLATFORM_WINDOWS
		   || Path.Data[i - 1] == '\\'
#endif
		){
			Path.Size = i;

			return Path;
		}
	}

	return STR_LIT("");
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

	for(mem_size i = 0; i < Str.Size; ++i)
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

END_API

#endif // LEL_STRING_INCLUDED
