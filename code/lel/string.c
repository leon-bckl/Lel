#include "string.h"
#include "memory.h"

/*
 * Helpers
 */

static inline b32 DigitValueForBase(u8 C, u32 Base, u32* Value){
	if(C >= '0' && C <= '9'){
		*Value = C - '0';

		return *Value < Base;
	}

	u32 Upper = ToUpper(C);

	if(Upper >= 'A' && Upper <= 'Z'){
		*Value = Upper - 'A' + 10;

		return *Value < Base;
	}

	return false;
}

/*
 * String interface
 */

i32 CALL CompareStrings(struct string S1, struct string S2){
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

i32 CALL CompareStringsCaseInsensitive(struct string S1, struct string S2){
	i32 Result = 0;
	u32 S1Index = 0;
	u32 S2Index = 0;

	for(;;){
		if(S1Index >= S1.Length || S2Index >= S2.Length)
			break;

		u32 Lower1 = ToLower(Utf8ToCodePoint(S1.Data + S1Index));
		u32 Lower2 = ToLower(Utf8ToCodePoint(S2.Data + S2Index));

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

u32 CALL HashString(struct string Str){
	u32 Hash = 5381;

	for(usize i = 0; i < Str.Length; ++i)
		Hash = ((Hash << 5) + Hash) + Str.Data[i];

	return Hash;
}

u32 CALL HashStringCaseInsensitive(struct string Str){
	u32 Hash = 5381;

	for(usize i = 0; i < Str.Length; i += Utf8CharSize(Str.Data[i]))
		Hash = ((Hash << 5) + Hash) + ToLower(Utf8ToCodePoint(Str.Data + i));

	return Hash;
}

isize CALL FindStringIndex(struct string Haystack, struct string Needle){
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

isize CALL FindStringIndexCaseInsensitive(struct string Haystack, struct string Needle){
	if(Needle.Length > Haystack.Length)
		return INVALID_INDEX;

	if(Needle.Length == 0)
		return 0;

	u32 First = ToLower(Utf8ToCodePoint(Needle.Data));
	u32 Last  = ToLower(Utf8ToCodePoint(Needle.Data + Needle.Length - 1));

	for(usize i = 0; i <= Haystack.Length - Needle.Length; i += Utf8CharSize(*(Haystack.Data + i))){
		if(ToLower(Utf8ToCodePoint(Haystack.Data + i)) == First &&
		   (Needle.Length == 1 || (ToLower(Utf8ToCodePoint(Haystack.Data + i + Needle.Length - 1)) == Last &&
		                           (Needle.Length == 2 || StringsAreEqualCaseInsensitive(Needle, MakeString(Haystack.Data + i, Needle.Length))))
		   )){
			return (isize)i;
		}
	}

	return INVALID_INDEX;
}

struct string CALL StringToUpper(struct string Str, struct string_buffer* Buffer){
	u8* Data = Buffer->Data + Buffer->Used;
	usize Length = 0;

	for(usize i = 0; i < Str.Length; i += Utf8CharSize(Str.Data[i])){
		struct utf8_char Char = CodePointToUtf8(ToUpper(Utf8ToCodePoint(Str.Data + i)));
		u32 CharSize = Utf8CharSize(Char.C[0]);

		if(Buffer->Used + CharSize >= Buffer->Size)
			break;

		for(u32 c = 0; c < CharSize; ++c)
			Buffer->Data[Length + c] = Char.C[c];

		Length += CharSize;
		Buffer->Used += CharSize;
	}

	return MakeString(Data, Length);
}

struct string CALL StringToLower(struct string Str, struct string_buffer* Buffer){
	u8* Data = Buffer->Data + Buffer->Used;
	usize Length = 0;

	for(usize i = 0; i < Str.Length; i += Utf8CharSize(Str.Data[i])){
		struct utf8_char Char = CodePointToUtf8(ToLower(Utf8ToCodePoint(Str.Data + i)));
		u32 CharSize = Utf8CharSize(Char.C[0]);

		if(Buffer->Used + CharSize >= Buffer->Size)
			break;

		for(u32 c = 0; c < CharSize; ++c)
			Buffer->Data[Length + c] = Char.C[c];

		Length += CharSize;
		Buffer->Used += CharSize;
	}

	return MakeString(Data, Length);
}

struct string CALL ConcatenateStrings(struct string S1, struct string S2, struct string_buffer* Buffer){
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

struct string CALL ReplaceString(struct string Str, struct string Pattern, struct string Replacement, struct string_buffer* Buffer){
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

struct string CALL ReplaceStringCaseInsensitive(struct string Str, struct string Pattern, struct string Replacement, struct string_buffer* Buffer){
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

struct string CALL EscapeString(struct string Str, struct string_buffer* Buffer){
	usize BufferSize = Buffer->Size - Buffer->Used;

	BufferSize = MIN(BufferSize, Str.Length);

	u8* Dest = StringBufferPushChars(Buffer, BufferSize);
	usize DestIndex = 0;
	u32 ExtraChars = 0;

	for(usize i = 0; i < Str.Length; ++i){
		u8 Char;

		switch(Str.Data[i]){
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

		if(DestIndex + !!Char >= BufferSize){
			if(ExtraChars == 0 || !StringBufferPushChars(Buffer, ExtraChars))
				break; // Ran out of space in the buffer so just return

			BufferSize += ExtraChars;
			ExtraChars = 0;
		}

		if(Char){
			Dest[DestIndex] = '\\';
			Dest[DestIndex + 1] = Char;
			DestIndex += 2;
			++ExtraChars;
		}else{
			Dest[DestIndex] = Str.Data[i];
			++DestIndex;
		}
	}

	return MakeString(Dest, DestIndex);
}

struct string CALL UnescapeString(struct string Str, struct string_buffer* Buffer){
	usize BufferSize = Buffer->Size - Buffer->Used;

	BufferSize = MIN(BufferSize, Str.Length);

	u8* Dest = StringBufferPushChars(Buffer, BufferSize);
	usize DestIndex = 0;

	for(usize i = 0; i < Str.Length; ++i){
		struct utf8_char Char;
		u32 CharSize = 1;

		if(Str.Data[i] == '\\' && i + 1 < Str.Length){
			++i; // Skip '\'

			switch(Str.Data[i]){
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

					while(MaxDigits > 0 && i < Str.Length && DigitValueForBase(Str.Data[i], 8, &DigitValue)){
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

					if(i + 1 < Str.Length && DigitValueForBase(Str.Data[i + 1], 16, &DigitValue)){
						u32 CharValue = 0;

						do{
							++i;
							CharValue *= 16;
							CharValue += DigitValue;
						}while(i + 1 < Str.Length && DigitValueForBase(Str.Data[i + 1], 16, &DigitValue));

						Char.C[0] = (u8)CharValue;
					}else{
						Char.C[0] = Str.Data[i];
					}

					break;
				}
			case 'u':
			case 'U':
				{
					u32 DigitValue;

					if(i + 1 < Str.Length && DigitValueForBase(Str.Data[i + 1], 16, &DigitValue)){
						u32 RemainingDigits = Str.Data[i] == 'u' ? 3 : 7; // Initial digit was already parsed so start at max - 1
						u32 CodePoint = 0;

						do{
							++i;
							CodePoint *= 16;
							CodePoint += DigitValue;
							--RemainingDigits;
						}while(RemainingDigits > 0 && i + 1 < Str.Length && DigitValueForBase(Str.Data[i + 1], 16, &DigitValue));

						Char = CodePointToUtf8(CodePoint);
						CharSize = Utf8CharSize(Char.C[0]);
					}else{
						Char.C[0] = Str.Data[i];
					}

					break;
				}
			default:
				Char.C[0] = Str.Data[i];
			}
		}else{
			Char.C[0] = Str.Data[i];
		}

		if(DestIndex + CharSize - 1 >= BufferSize){
			if(!StringBufferPushChars(Buffer, DestIndex + CharSize - BufferSize))
				break;
		}

		CopyMemory(Dest + DestIndex, Char.C, CharSize);
		DestIndex += CharSize;
	}

	return MakeString(Dest, DestIndex);
}

struct string CALL FormatString(struct string_buffer* Buffer, struct string Fmt, struct string* Args, u32 ArgCount){
	struct string Result = MakeString(Buffer->Data + Buffer->Used, 0);

	for(isize Index = FindStringIndex(Fmt, STR("%")); Index >= 0; Index = FindStringIndex(Fmt, STR("%"))){
		u32 DigitCount = 0;

		if((usize)Index + 1 < Fmt.Length && Fmt.Data[Index + 1] == '%'){ // '%%' is expanded to a single '%'
			++Index;
			Result.Length += StringBufferPush(Buffer, StringLeft(Fmt, Index)).Length;
		}else{
			u32 ArgIndex = 0;

			for(usize i = (usize)Index + 1; i < Fmt.Length && IsDigit(Fmt.Data[i]); ++i){
				ArgIndex *= 10;
				ArgIndex += Fmt.Data[i] - '0';
				++DigitCount;
			}

			if(ArgIndex >= 1 && ArgIndex <= ArgCount){
				Result.Length += StringBufferPush(Buffer, StringLeft(Fmt, Index)).Length;
				Result.Length += StringBufferPush(Buffer, Args[ArgIndex - 1]).Length;
			}else{
				Result.Length += StringBufferPush(Buffer, StringLeft(Fmt, Index + DigitCount + 1)).Length;
			}
		}

		Fmt = StringRight(Fmt, Fmt.Length - Index - DigitCount - 1);
	}

	Result.Length += StringBufferPush(Buffer, Fmt).Length;

	return Result;
}

static u64 StringToU64Impl(struct string Str, u32 Base, enum_string_to_number_error* Error, b32 IsSigned){
	Str = TrimStringLeft(Str);

	if(Str.Length == 0){
		if(Error)
			*Error = StringToNumberError_Syntax;

		return 0;
	}

	b32 IsNegative = 0;

	if(*Str.Data == '-' || *Str.Data == '+'){
		IsNegative = *Str.Data == '-';
		++Str.Data;
		--Str.Length;
		Str = TrimStringLeft(Str);

		if(Str.Length == 0){
			if(Error)
				*Error = StringToNumberError_Syntax;

			return 0;
		}
	}

	if(Base == 0){
		if(Str.Length >= 2 && *Str.Data == '0'){
			// Detect base from prefix
			switch(ToLower(Str.Data[1])){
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

			if(Base != 10){
				// Strip prefix if a valid one was found
				Str.Length -= 2;
				Str.Data += 2;
			}
		}else if(IsDigit(*Str.Data)){
			Base = 10;
		}else{
			if(Error)
				*Error = StringToNumberError_Syntax;

			return 0;
		}
	}else if(Str.Length >= 2 && Str.Data[0] == '0' &&
	         ((Base == 16 && (Str.Data[1] == 'x' || Str.Data[1] == 'X')) ||
	          (Base == 8 && (Str.Data[1] == 'o' || Str.Data[1] == 'O')) ||
	          (Base == 2 && (Str.Data[1] == 'b' || Str.Data[1] == 'B')))){
	    // Strip optional base prefix
		Str.Length -= 2;
		Str.Data += 2;
	}

	if(Base < 2 || Base > 36){
		if(Error)
			*Error = StringToNumberError_InvalidBase;

		return 0;
	}

	u64 Result = 0;
	u32 DigitValue;

	while(Str.Length && DigitValueForBase(*Str.Data, Base, &DigitValue)){
		u64 OverflowCheck = Result;

		Result *= Base;

		if(Result < OverflowCheck){
			if(Error)
				*Error = StringToNumberError_Overflow;

			return 0;
		}

		Result += DigitValue;

		if(IsSigned && Result > (u64)I64_MAX + IsNegative){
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

i64 CALL StringToI64(struct string Str, u32 Base, enum_string_to_number_error* Error){
	return (i64)StringToU64Impl(Str, Base, Error, true);
}

u64 CALL StringToU64(struct string Str, u32 Base, enum_string_to_number_error* Error){
	return StringToU64Impl(Str, Base, Error, false);
}

f64 CALL StringToF64(struct string Str, enum_string_to_number_error* Error){
	Str = TrimStringLeft(Str);

	if(Str.Length == 0){
		if(Error)
			*Error = StringToNumberError_Syntax;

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

	Str = TrimStringLeft(Str);

	if(Str.Length == 0){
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

	while(DigitCount < Str.Length && IsDigit(Str.Data[DigitCount]))
		++DigitCount;

	enum_string_to_number_error TempError;

	if(DigitCount == 0 && Str.Data[0] == '.'){
		Result = 0.0;
	}else{
		Result = (f64)StringToU64(StringLeft(Str, DigitCount), 10, &TempError);

		if(TempError != StringToNumberError_NoError){
			if(Error)
				*Error = TempError;

			return 0.0;
		}
	}

	if(DigitCount < Str.Length && Str.Data[DigitCount] == '.'){
		Str = StringRight(Str, Str.Length - DigitCount - 1);

		DigitCount = 0;

		while(DigitCount < Str.Length && IsDigit(Str.Data[DigitCount]))
			++DigitCount;

		if(DigitCount > 0){
			f64 FractionalPart = (f64)StringToU64(StringLeft(Str, DigitCount), 10, &TempError);

			if(TempError != StringToNumberError_NoError){
				if(Error)
					*Error = TempError;

				return 0.0;
			}

			for(u32 i = 0; i < DigitCount; ++i)
				FractionalPart *= 0.1;

			Result += FractionalPart;
		}
	}

	if(DigitCount < Str.Length && (Str.Data[DigitCount] == 'e' || Str.Data[DigitCount] == 'E')){
		Str = StringRight(Str, Str.Length - DigitCount - 1);

		i64 Exponent = StringToI64(Str, 10, &TempError);

		if(TempError != StringToNumberError_NoError){
			if(Error)
				*Error = TempError;

			return 0.0;
		}

		while(Exponent > 0){
			--Exponent;
			Result *= 10;
		}

		while(Exponent < 0){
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

static struct string U64ToStringImpl(u64 Number, u32 Base, struct string_buffer* Buffer, b32 Signed){
	ASSERT(Base >= 2 && Base <= 36);

	if(Base < 2 || Base > 36)
		return STR("");

	u8 TempBuffer[65]; // Worst-case scenario: base 2 + sign = 65 chars
	u32 Size = 0;

	do{
		u64 Remainder = Number % Base;
		Number /= Base;
		TempBuffer[ARRAY_COUNT(TempBuffer) - 1 - Size] = "0123456789ABCDEFGHIJKLMNOPQRSTUVWXYZ"[Remainder];
		++Size;
	}while(Number > 0);

	if(Signed){
		TempBuffer[ARRAY_COUNT(TempBuffer) - 1 - Size] = '-';
		++Size;
	}

	struct string Result = {0};
	u8* ResultBuffer = StringBufferPushChars(Buffer, Size);

	if(ResultBuffer){
		CopyMemory(ResultBuffer, &TempBuffer[ARRAY_COUNT(TempBuffer) - Size], Size);
		Result = MakeString(ResultBuffer, Size);
	}

	return Result;
}

struct string CALL I64ToString(i64 Number, u32 Base, struct string_buffer* Buffer){
	b32 Signed = Number < 0;

	return U64ToStringImpl(Signed ? (u64)-Number : (u64)Number, Base, Buffer, Signed);
}

struct string CALL U64ToString(u64 Number, u32 Base, struct string_buffer* Buffer){
	return U64ToStringImpl(Number, Base, Buffer, false);
}

struct string CALL F64ToString(f64 Number, u32 Precision, struct string_buffer* Buffer){
	if(IS_NAN(Number))
		return StringBufferPush(Buffer, STR("nan"));

	b32 Signed = false;

	if(Number < 0){
		Signed = true;
		Number = -Number;
	}

	// Not correct but it is just assumed that all floats are < U64_MAX which they are in pretty much any real use case
	if(Number > U64_MAX)
		return StringBufferPush(Buffer, Signed ? STR("-inf") : STR("inf"));

	u8 TempBufferData[32];
	struct string_buffer TempBuffer = STR_BUFFER(TempBufferData);
	struct string Result = {0};

	if(Signed)
		Result = StringBufferPush(Buffer, STR("-"));

	Result = ConcatenateStrings(Result, U64ToString((u64)Number, 10, &TempBuffer), Buffer);

	if(Precision > 0){
		f64 FractionalPart = Number - (f64)(u64)Number;

		Precision = MIN(Precision, 20); // 20 is the max length of U64

		while(Precision > 0 && FractionalPart * 10 < U64_MAX){
			FractionalPart *= 10;
			--Precision;
		}

		Result = ConcatenateStrings(Result, StringBufferPush(Buffer, STR(".")), Buffer);
		Result = ConcatenateStrings(Result, U64ToString((u64)FractionalPart, 10, &TempBuffer), Buffer);
	}

	return Result;
}

u8* CALL StringBufferPushChars(struct string_buffer* Buffer, usize Size){
	u8* Result = NULL;

	if(Buffer->Size - Buffer->Used >= Size){
		Result = Buffer->Data + Buffer->Used;
		Buffer->Used += Size;
	}

	return Result;
}

struct string CALL StringBufferPush(struct string_buffer* Buffer, struct string Str){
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
