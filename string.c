#include "string.h"
#include "memory.h"

struct string StringBufferPush(struct string_buffer* Buffer, struct string Str){
	mem_size PushSize = Buffer->Size - Buffer->Used;

	PushSize = MIN(Str.Length, PushSize);
	CopyMemory(Buffer->Data + Buffer->Used, Str.Data, PushSize);
	Buffer->Used += PushSize;

	return MakeString(Buffer->Data + Buffer->Used - PushSize, PushSize);
}

struct string StringToUpper(struct string Str, struct string_buffer* Buffer){
	char* Data = Buffer->Data + Buffer->Used;
	mem_size Length = MIN(Str.Length, Buffer->Size - Buffer->Used);

	for(mem_size i = 0; i < Length; ++i)
		Data[i] = ToUpper(Str.Data[i]);

	Buffer->Used += Length;

	return MakeString(Data, Length);
}

struct string StringToLower(struct string Str, struct string_buffer* Buffer){
	char* Data = Buffer->Data + Buffer->Used;
	mem_size Length = MIN(Str.Length, Buffer->Size - Buffer->Used);

	for(mem_size i = 0; i < Length; ++i)
		Data[i] = ToLower(Str.Data[i]);

	Buffer->Used += Length;

	return MakeString(Data, Length);
}

struct string ConcatenateStrings(struct string S1, struct string S2, struct string_buffer* Buffer){
	mem_size CopySize;
	mem_size ResultSize;

	if(S1.Data != Buffer->Data + Buffer->Used - S1.Length){
		CopySize = Buffer->Size - Buffer->Used;
		CopySize = MIN(S1.Length, CopySize);
		CopyMemory(Buffer->Data + Buffer->Used, S1.Data, CopySize);
		Buffer->Used += CopySize;
		ResultSize = CopySize;
	}else{
		ResultSize = S1.Length;
	}

	CopySize = Buffer->Size - Buffer->Used;
	CopySize = MIN(S2.Length, CopySize);
	CopyMemory(Buffer->Data + Buffer->Used, S2.Data, CopySize);
	Buffer->Used += CopySize;
	ResultSize += CopySize;

	return MakeString(Buffer->Data + Buffer->Used - ResultSize, ResultSize);
}

i32 CompareStrings(struct string S1, struct string S2){
	i32 Result = 0;

	for(mem_size i = 0; i < MIN(S1.Length, S2.Length); ++i){
		if(S1.Data[i] != S2.Data[i]){
			Result = S1.Data[i] - S2.Data[i];

			break;
		}
	}

	if(Result == 0){
		if(S1.Length > S2.Length)
			Result = 1;
		else if(S1.Length > S2.Length)
			Result = -1;
	}

	return Result;
}

i32 CompareStringsCaseInsensitive(struct string S1, struct string S2){
	i32 Result = 0;

	for(mem_size i = 0; i < MIN(S1.Length, S2.Length); ++i){
		char Lower1 = ToLower(S1.Data[i]);
		char Lower2 = ToLower(S2.Data[i]);

		if(Lower1 !=  Lower2){
			Result = Lower1 - Lower2;

			break;
		}
	}

	if(Result == 0){
		if(S1.Length > S2.Length)
			Result = 1;
		else if(S1.Length > S2.Length)
			Result = -1;
	}

	return Result;
}

// Hash function from https://stackoverflow.com/a/7666577/5257359
// Good enough for now...

u32 HashString(struct string Str){
	u32 Hash = 5381;

	for(mem_size i = 0; i < Str.Length; ++i)
		Hash = ((Hash << 5) + Hash) + Str.Data[i];

	return Hash;
}

u32 HashStringCaseInsensitive(struct string Str){
	u32 Hash = 5381;

	for(mem_size i = 0; i < Str.Length; ++i)
		Hash = ((Hash << 5) + Hash) + ToLower(Str.Data[i]);

	return Hash;
}
INLINE b8 IsHexDigit(char C){
	return IsDigit(C) || (C >= 'A' && C <= 'Z') || (C >= 'a' && C <= 'z');
}

u64 StringToU64Impl(struct string Str, int IsSigned, b8* Error){
	TrimStringLeft(Str);

	if(Str.Length == 0)
		return 0;

	int IsNegative = 0;

	if(*Str.Data == '-' || *Str.Data == '+'){
		IsNegative = *Str.Data == '-';
		++Str.Data;
		--Str.Length;
		TrimStringLeft(Str);

		if(Str.Length == 0)
			return 0;
	}

	u64 Result = 0;

	if(Str.Length > 2 && *Str.Data == '0' && (Str.Data[1] == 'x' || Str.Data[1] == 'X') && IsHexDigit(Str.Data[2])){
		Str.Data += 2; // Skip 0x
		Str.Length -= 2;

		while(Str.Length && IsHexDigit(*Str.Data)){
			u64 OverflowCheck = Result;

			Result *= 16;

			if(Result < OverflowCheck){
				if(Error)
					*Error = true;

				return 0;
			}

			if(*Str.Data >= 'a')
				Result += *Str.Data - 'a' + 10;
			else if(*Str.Data >= 'A')
				Result += *Str.Data - 'A' + 10;
			else if(*Str.Data >= '0')
				Result += *Str.Data - '0';

			if(IsSigned && Result > (u64)I64_MAX + IsNegative){
				if(Error)
					*Error = true;

				return 0;
			}

			++Str.Data;
			--Str.Length;
		}
	}else{
		while(Str.Length && IsDigit(*Str.Data)){
			u64 OverflowCheck = Result;

			Result *= 10;

			if(Result < OverflowCheck){
				if(Error)
					*Error = true;

				return 0;
			}

			Result += *Str.Data - '0';

			if(IsSigned && Result > (u64)I64_MAX + IsNegative){
				if(Error)
					*Error = true;

				return 0;
			}

			++Str.Data;
			--Str.Length;
		}
	}

	if(IsNegative)
		Result = ~Result + 1; // Same as -Result but avoids compiler warning

	if(Error)
		*Error = false;

	return (i64)Result;
}

i64 StringToI64(struct string Str, b8* Error){
	return (i64)StringToU64Impl(Str, true, Error);
}

u64 StringToU64(struct string Str, b8* Error){
	return StringToU64Impl(Str, false, Error);
}

struct string I64ToString(i64 Number, struct string_buffer* Buffer){
	if(Number == 0)
		return STR("0");

	if(Buffer->Used >= Buffer->Size)
		return STR("");

	b8 Signed = Number < 0;

	Buffer->Used += Signed;

	mem_size BufferFirst = Buffer->Used;
	u32 Size = 0;
	i64 Remainder;

	if(Signed)
		Number = -Number;

	while(Number > 0 && Buffer->Size > BufferFirst + Size){
		Remainder = Number % 10;
		Number /= 10;
		Buffer->Data[BufferFirst + Size] = '0' + (char)Remainder;
		++Size;
	}

	Buffer->Used += Size;

	for(u32 i = 0, j = Size - 1; i < Size / 2; ++i, --j){
		char Temp = Buffer->Data[BufferFirst + i];

		Buffer->Data[BufferFirst + i] = Buffer->Data[BufferFirst + j];
		Buffer->Data[BufferFirst + j] = Temp;
	}

	if(Signed){
		--BufferFirst;
		++Size;
		Buffer->Data[BufferFirst] = '-';
	}

	return MakeString(Buffer->Data + BufferFirst, Size);
}

struct string U64ToString(u64 Number, struct string_buffer* Buffer){
	if(Number == 0)
		return STR("0");

	if(Buffer->Used >= Buffer->Size)
		return STR("");

	u32 Size = 0;
	u64 Remainder;
	mem_size BufferFirst = Buffer->Used;

	while(Number > 0 && BufferFirst + Size < Buffer->Size){
		Remainder = Number % 10;
		Number /= 10;
		Buffer->Data[BufferFirst + Size] = '0' + (char)Remainder;
		++Size;
	}

	Buffer->Used += Size;

	for(u32 i = 0, j = Size - 1; i < Size / 2; ++i, --j){
		char Temp = Buffer->Data[BufferFirst + i];

		Buffer->Data[BufferFirst + i] = Buffer->Data[BufferFirst + j];
		Buffer->Data[BufferFirst + j] = Temp;
	}

	return MakeString(Buffer->Data + BufferFirst, Size);
}
