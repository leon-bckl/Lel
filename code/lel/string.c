#include "string.h"
#include "memory.h"

static inline u32 CodePointToUpper(u32 C){
	return (C >= 'a' && C <= 'z') || (C >= 0xE0 && C <= 0xFE && C != 0xF7) ? C - 32 : C;
}

static inline u32 CodePointToLower(u32 C){
	return (C >= 'A' && C <= 'Z') || (C >= 0xC0 && C <= 0xDE && C != 0xD7) ? C + 32 : C;
}

/*
 * String interface
 */

struct string StringToUpper(struct string Str, struct string_buffer* Buffer){
	u8* Data = Buffer->Data + Buffer->Used;
	usize Length = 0;

	for(usize i = 0; i < Str.Length; i += Utf8CharSize(Str.Data[i])){
		struct utf8_char Char = CodePointToUtf8(CodePointToUpper(Utf8ToCodePoint(Str.Data + i)));
		u32 CharSize = Utf8CharSize(Char.Components[0]);

		if(Buffer->Used + CharSize >= Buffer->Size)
			break;

		for(u32 c = 0; c < CharSize; ++c)
			Buffer->Data[Length + c] = Char.Components[c];

		Length += CharSize;
		Buffer->Used += CharSize;
	}

	return MakeString(Data, Length);
}

struct string StringToLower(struct string Str, struct string_buffer* Buffer){
	u8* Data = Buffer->Data + Buffer->Used;
	usize Length = 0;

	for(usize i = 0; i < Str.Length; i += Utf8CharSize(Str.Data[i])){
		struct utf8_char Char = CodePointToUtf8(CodePointToLower(Utf8ToCodePoint(Str.Data + i)));
		u32 CharSize = Utf8CharSize(Char.Components[0]);

		if(Buffer->Used + CharSize >= Buffer->Size)
			break;

		for(u32 c = 0; c < CharSize; ++c)
			Buffer->Data[Length + c] = Char.Components[c];

		Length += CharSize;
		Buffer->Used += CharSize;
	}

	return MakeString(Data, Length);
}

struct string ConcatenateStrings(struct string S1, struct string S2, struct string_buffer* Buffer){
	usize CopySize;
	usize ResultSize;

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

	for(usize i = 0; i < MIN(S1.Length, S2.Length); ++i){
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
	u32 S1Index = 0;
	u32 S2Index = 0;

	for(usize MaxLength = MIN(S1Index, S2Index); MaxLength > 0; --MaxLength){
		u32 Lower1 = CodePointToLower(Utf8ToCodePoint(S1.Data + S1Index));
		u32 Lower2 = CodePointToLower(Utf8ToCodePoint(S2.Data + S2Index));

		if(Lower1 != Lower2){
			Result = (i32)Lower1 - (i32)Lower2;
			break;
		}

		S1Index += Utf8CharSize(S1.Data[S1Index]);
		S2Index += Utf8CharSize(S2.Data[S2Index]);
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

	for(usize i = 0; i < Str.Length; ++i)
		Hash = ((Hash << 5) + Hash) + Str.Data[i];

	return Hash;
}

u32 HashStringCaseInsensitive(struct string Str){
	u32 Hash = 5381;

	for(usize i = 0; i < Str.Length; i += Utf8CharSize(Str.Data[i]))
		Hash = ((Hash << 5) + Hash) + CodePointToLower(Utf8ToCodePoint(Str.Data + i));

	return Hash;
}

isize FindStringIndex(struct string Haystack, struct string Needle){
	if(Needle.Length > Haystack.Length)
		return INVALID_INDEX;

	if(Needle.Length == 0)
		return 0;

	u8 First = Needle.Data[0];
	u8 Last  = Needle.Data[Needle.Length - 1];

	for(usize i = 0; i <= Haystack.Length - Needle.Length; i += Utf8CharSize(*(Haystack.Data + i))){
		if(Haystack.Data[i] == First &&
		   (Needle.Length == 1 || (Haystack.Data[i + Needle.Length - 1] == Last &&
		                           (Needle.Length == 2 || StringsAreEqual(Needle, MakeString(Haystack.Data + i, Needle.Length))))
		   )){
			return (isize)i;
		}
	}

	return INVALID_INDEX;
}

isize FindStringIndexCaseInsensitive(struct string Haystack, struct string Needle){
	if(Needle.Length > Haystack.Length)
		return INVALID_INDEX;

	if(Needle.Length == 0)
		return 0;

	u32 First = CodePointToLower(Utf8ToCodePoint(Needle.Data));
	u32 Last  = CodePointToLower(Utf8ToCodePoint(Needle.Data + Needle.Length - 1));

	for(usize i = 0; i <= Haystack.Length - Needle.Length; i += Utf8CharSize(*(Haystack.Data + i))){
		if(CodePointToLower(Utf8ToCodePoint(Haystack.Data + i)) == First &&
		   (Needle.Length == 1 || (CodePointToLower(Utf8ToCodePoint(Haystack.Data + i + Needle.Length - 1)) == Last &&
		                           (Needle.Length == 2 || StringsAreEqualCaseInsensitive(Needle, MakeString(Haystack.Data + i, Needle.Length))))
		   )){
			return (isize)i;
		}
	}

	return INVALID_INDEX;
}

struct string ReplaceString(struct string Str, struct string Pattern, struct string Replacement, struct string_buffer* Buffer){
	if(Pattern.Length == 0)
		return StringBufferPush(Buffer, Str);

	struct string Result = MakeString(Buffer->Data + Buffer->Used, 0);

	for(isize Index = FindStringIndex(Str, Pattern); Index >= 0; Index = FindStringIndex(Str, Pattern)){
		Result.Length += StringBufferPush(Buffer, StringLeft(Str, Index)).Length;
		Result.Length += StringBufferPush(Buffer, Replacement).Length;
		Str = StringRight(Str, Str.Length - Index - Pattern.Length);
	}

	Result.Length += StringBufferPush(Buffer, Str).Length;

	return Result;
}

struct string ReplaceStringCaseInsensitive(struct string Str, struct string Pattern, struct string Replacement, struct string_buffer* Buffer){
	if(Pattern.Length == 0)
		return StringBufferPush(Buffer, Str);

	struct string Result = MakeString(Buffer->Data + Buffer->Used, 0);

	for(isize Index = FindStringIndexCaseInsensitive(Str, Pattern); Index >= 0; Index = FindStringIndexCaseInsensitive(Str, Pattern)){
		Result.Length += StringBufferPush(Buffer, StringLeft(Str, Index)).Length;
		Result.Length += StringBufferPush(Buffer, Replacement).Length;
		Str = StringRight(Str, Str.Length - Index - Pattern.Length);
	}

	Result.Length += StringBufferPush(Buffer, Str).Length;

	return Result;
}

static inline b32 IsHexDigit(u8 C){
	return IsDigit(C) || (C >= 'A' && C <= 'Z') || (C >= 'a' && C <= 'z');
}

static u64 StringToU64Impl(struct string Str, b32 IsSigned, b32* Error){
	TrimStringLeft(Str);

	if(Str.Length == 0){
		if(Error)
			*Error = true;

		return 0;
	}

	int IsNegative = 0;

	if(*Str.Data == '-' || *Str.Data == '+'){
		IsNegative = *Str.Data == '-';
		++Str.Data;
		--Str.Length;
		TrimStringLeft(Str);

		if(Str.Length == 0){
			if(Error)
				*Error = true;

			return 0;
		}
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
	}else if(Str.Length > 2 && *Str.Data == '0' && (Str.Data[1] == 'b' || Str.Data[1] == 'B') && IsDigit(Str.Data[2])){
		Str.Data += 2; // Skip 0b
		Str.Length -= 2;

		usize i = 0;

		while(i < Str.Length && IsDigit(Str.Data[i])){
			if(i >= 64 || (Str.Data[i] >= '2' && Str.Data[i] <= '9')){
				if(Error)
					*Error = true;

				return 0;
			}

			Result <<= 1;
			Result |= Str.Data[i] == '1';
			++i;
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

i64 StringToI64(struct string Str, b32* Error){
	return (i64)StringToU64Impl(Str, true, Error);
}

u64 StringToU64(struct string Str, b32* Error){
	return StringToU64Impl(Str, false, Error);
}

f64 StringToF64(struct string Str, b32* Error){
	Str = TrimStringLeft(Str);

	if(Str.Length == 0){
		if(Error)
			*Error = true;

		return 0.0;
	}

	b32 Signed = false;

	if(Str.Data[0] == '-'){
		Signed = true;
		++Str.Data;
		--Str.Length;
	}else if(Str.Data[0] == '+'){
		++Str.Data;
		--Str.Length;
	}

	if(Str.Length == 0){
		if(Error)
			*Error = true;

		return 0.0;
	}

	usize DigitCount = 0;
	f64 Result;

	while(DigitCount < Str.Length && IsDigit(Str.Data[DigitCount]))
		++DigitCount;

	b32 TempError = false;

	if(DigitCount == 0 && Str.Data[0] == '.'){
		Result = 0.0;
	}else{
		Result = (f64)StringToU64(StringLeft(Str, DigitCount), &TempError);

		if(TempError){
			if(Error)
				*Error = true;

			return 0.0;
		}
	}

	if(DigitCount < Str.Length && Str.Data[DigitCount] == '.'){
		Str = StringRight(Str, Str.Length - DigitCount - 1);

		DigitCount = 0;

		while(DigitCount < Str.Length && IsDigit(Str.Data[DigitCount]))
			++DigitCount;

		if(DigitCount > 0){
			f64 FractionalPart = (f64)StringToU64(StringLeft(Str, DigitCount), &TempError);

			if(TempError){
				if(Error)
					*Error = TempError;

				return 0.0;
			}

			for(u32 i = 0; i < DigitCount; ++i)
				FractionalPart *= 0.1;

			Result += FractionalPart;
		}
	}

	if(Signed)
		Result = -Result;

	if(Error)
		*Error = false;

	return Result;
}

struct string I64ToString(i64 Number, struct string_buffer* Buffer){
	if(Number == 0)
		return STR("0");

	if(Buffer->Used >= Buffer->Size)
		return STR("");

	b32 Signed = Number < 0;

	Buffer->Used += Signed;

	usize BufferFirst = Buffer->Used;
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
	usize BufferFirst = Buffer->Used;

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

struct string F64ToString(f64 Number, u32 Precision, struct string_buffer* Buffer){
	b32 Signed = false;

	if(Number < 0){
		Signed = true;
		Number = -Number;
	}

	// Not correct but it is just assumed that all floats are < U64_MAX which they are in pretty much any real use case
	if(Number > U64_MAX)
		return Signed ? STR("-INF") : STR("INF");

	u8 TempBufferData[32];
	struct string_buffer TempBuffer = STR_BUFFER(TempBufferData);
	struct string Result = {0};

	if(Signed)
		Result = StringBufferPush(Buffer, STR("-"));

	Result = ConcatenateStrings(Result, U64ToString((u64)Number, &TempBuffer), Buffer);

	if(Precision > 0){
		f64 FractionalPart = Number - (u64)Number;

		Precision = MIN(Precision, 20); // 20 is the max length of U64

		while(Precision > 0 && FractionalPart * 10 < U64_MAX){
			FractionalPart *= 10;
			--Precision;
		}

		Result = ConcatenateStrings(Result, StringBufferPush(Buffer, STR(".")), Buffer);
		Result = ConcatenateStrings(Result, U64ToString((u64)FractionalPart, &TempBuffer), Buffer);
	}

	return Result;
}

struct string StringBufferPush(struct string_buffer* Buffer, struct string Str){
	usize PushSize = Buffer->Size - Buffer->Used;

	PushSize = MIN(Str.Length, PushSize);

	if(PushSize > 0){
		// Make sure the buffer does not end with a partial utf8 character
		if((Str.Data[PushSize - 1] & 0xC0) == 0x80 || Utf8CharSize(Str.Data[PushSize - 1]) > 1){
			while(PushSize > 0 && (Str.Data[PushSize] & 0xC0) == 0x80){
				ASSERT(PushSize > 0);
				--PushSize;
			}
		}

		CopyMemory(Buffer->Data + Buffer->Used, Str.Data, PushSize);
		Buffer->Used += PushSize;
	}

	return MakeString(Buffer->Data + Buffer->Used - PushSize, PushSize);
}
