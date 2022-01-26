#include "json.h"

#include "math.h"
#include "string.h"
#include "memory.h"
#include <stdlib.h>
#include <errno.h>

/*
 * Lexer
 */

enum{
	JsonToken_Invalid = -1,
	JsonToken_EndOfFile,

	// ASCII values

	// General tokens
	JsonToken_Identifier = 128, // Only needed for FindJsonValue
	JsonToken_Null,             // null
	JsonToken_True,             // true
	JsonToken_False,            // false
	JsonToken_Number,           // 12345, 123.45 or 12.3e45
	JsonToken_String,           // "Hello World!"
};

struct json_lexer_token{
	struct string Str;
	u32           Line;
	u32           Column;
	i32           Type;
};

enum json_lexer_error{
	JsonLexer_NoError,
	JsonLexer_InvalidIdentifier,
	JsonLexer_UnmatchedMultilineComment,
	JsonLexer_AdditionalDecimal,
	JsonLexer_DecimalExponent,
	JsonLexer_NoDigitAfterDecimal,
	JsonLexer_InvalidFloat,
	JsonLexer_MissingExponent,
	JsonLexer_InvalidNumber,
	JsonLexer_UnmatchedDoubleQuote,
	JsonLexer_InvalidToken
};

struct json_lexer{
	const char*           Pos;
	const char*           End;
	enum json_lexer_error Error;
	u32                   Line;
	u32                   Column;
	b32                   ParseIdentifiers;
};

static void JsonLexerInitialize(struct json_lexer* Lexer, struct string Text, b32 ParseIdentifiers){
	Lexer->Pos = Text.Data;
	Lexer->End = Text.Data + Text.Length;
	Lexer->Error = JsonLexer_NoError;
	Lexer->Line = 1;
	Lexer->Column = 1;
	Lexer->ParseIdentifiers = ParseIdentifiers;
}

static void JsonLexerUpdateLineAndColumn(struct json_lexer* Lexer, const char* PrevPos){
	ASSERT(PrevPos <= Lexer->Pos);

	while(PrevPos != Lexer->Pos){
		if(*PrevPos == '\n'){
			++Lexer->Line;
			Lexer->Column = 1;
		}else if(*PrevPos != '\r'){
			++Lexer->Column;
		}

		PrevPos += Utf8CharSize(*PrevPos);
	}
}

static b8 IsValidJsonToken(char C){
	return C == ',' || C == ':' || C == '{' || C == '}' || C == '[' || C == ']';
}

static b8 LexerNextToken(struct json_lexer* Lexer, struct json_lexer_token* Token){
	const char* PrevPos = Lexer->Pos;

	Lexer->Error = JsonLexer_NoError;

	// Skip whitespace and comments

	while(IsWhitespace(*Lexer->Pos))
		++Lexer->Pos;

	while(Lexer->Pos < Lexer->End){
		if(*Lexer->Pos == '/'){
			if(Lexer->Pos[1] == '/'){
				JsonLexerUpdateLineAndColumn(Lexer, PrevPos);
				PrevPos = Lexer->Pos;

				while(*Lexer->Pos != '\n' && Lexer->Pos < Lexer->End)
					++Lexer->Pos;
			}else if(Lexer->Pos[1] == '*'){
				JsonLexerUpdateLineAndColumn(Lexer, PrevPos);
				PrevPos = Lexer->Pos;
				Lexer->Pos += 2;

				for(;;){
					if(Lexer->Pos[0] == '*' && Lexer->Pos[1] == '/')
						Lexer->Pos += 2;

					if(Lexer->Pos >= Lexer->End){
						Lexer->Error = JsonLexer_UnmatchedMultilineComment;

						goto error;
					}

					++Lexer->Pos;
				}
			}
		}

		if(IsWhitespace(*Lexer->Pos)){
			while(IsWhitespace(*Lexer->Pos))
				++Lexer->Pos;
		}else{
			break;
		}
	}

	JsonLexerUpdateLineAndColumn(Lexer, PrevPos);

	PrevPos = Lexer->Pos;
	Token->Str.Data = Lexer->Pos;
	Token->Str.Length = 0;
	Token->Line = Lexer->Line;
	Token->Column = Lexer->Column;
	Token->Type = JsonToken_Invalid;

	if(Lexer->Pos >= Lexer->End){
		Token->Type = JsonToken_EndOfFile;

		return false;
	}

	if(IsAlpha(*Lexer->Pos)){
		mem_size RemainingLength = (mem_size)(Lexer->End - Lexer->Pos);

		if(Lexer->ParseIdentifiers){
			while(Lexer->Pos < Lexer->End && (IsAlphanumeric(*Lexer->Pos) || *Lexer->Pos == '_'))
				++Lexer->Pos;

			Token->Type = JsonToken_Identifier;
		}else{
			if(RemainingLength >= 4 && CompareStrings(MakeString(Lexer->Pos, 4), STR_LIT("true")) == 0){
				Token->Type = JsonToken_True;
				Lexer->Pos += 4;
			}else if(RemainingLength >= 5 && CompareStrings(MakeString(Lexer->Pos, 5), STR_LIT("false")) == 0){
				Token->Type = JsonToken_False;
				Lexer->Pos += 5;
			}else if(RemainingLength >= 4 && CompareStrings(MakeString(Lexer->Pos, 4), STR_LIT("null")) == 0){
				Token->Type = JsonToken_Null;
				Lexer->Pos += 4;
			}

			if(!IsValidJsonToken(*Lexer->Pos)){
				Lexer->Error = JsonLexer_InvalidIdentifier;

				goto error;
			}
		}
	}else if(IsDigit(*Lexer->Pos)){
		Token->Type = JsonToken_Number;

		b8 HasDecimalPoint = false;
		b8 IsScientific = false;

		while(Lexer->Pos < Lexer->End && !IsWhitespace(*Lexer->Pos)){
			if(!IsDigit(*Lexer->Pos)){
				if(*Lexer->Pos == '.'){
					if(HasDecimalPoint){
						Lexer->Error = JsonLexer_AdditionalDecimal;
						++Lexer->Pos;

						goto error;
					}else if(IsScientific){
						Lexer->Error = JsonLexer_DecimalExponent;

						goto error;
					}

					if(!IsDigit(Lexer->Pos[1])){
						Lexer->Error = JsonLexer_NoDigitAfterDecimal;
						++Lexer->Pos;

						goto error;
					}

					HasDecimalPoint = true;
				}else if(*Lexer->Pos == 'e' || *Lexer->Pos == 'E'){
					if(IsScientific){
						Lexer->Error = JsonLexer_InvalidFloat;

						goto error;
					}

					if(Lexer->Pos[1] == '-'){
						++Lexer->Pos;
					}if(!IsDigit(Lexer->Pos[1])){
						Lexer->Error = JsonLexer_MissingExponent;

						goto error;
					}

					IsScientific = true;
				}else if(!IsValidJsonToken(*Lexer->Pos)){
					Lexer->Error = JsonLexer_InvalidNumber;

					goto error;
				}else{
					break;
				}
			}

			++Lexer->Pos;
		}
	}else if(*Lexer->Pos == '\"'){
		for(;;){
			Lexer->Pos += Utf8CharSize(*Lexer->Pos);

			if(*Lexer->Pos == '\n' || Lexer->Pos >= Lexer->End){
				Lexer->Error = JsonLexer_UnmatchedDoubleQuote;

				goto error;
			}

			if(*Lexer->Pos == '\\' && (*(Lexer->Pos + 1) == '\\' || *(Lexer->Pos + 1) == '\"')){
				++Lexer->Pos;
			}else if(*Lexer->Pos == '\"'){
				++Lexer->Pos;

				break;
			}
		}

		Token->Type = JsonToken_String;
	}else{
		if(IsValidJsonToken(*Lexer->Pos)){
			Token->Type = *Lexer->Pos;
		}else{
			Lexer->Error = JsonLexer_InvalidToken;

			goto error;
		}

		++Lexer->Pos;
	}

	Token->Str.Length = (mem_size)(int_ptr)(Lexer->Pos - PrevPos);

	ASSERT(Token->Str.Length > 0);
	ASSERT(Token->Type != JsonToken_Invalid);

	JsonLexerUpdateLineAndColumn(Lexer, PrevPos);

	return true;

error:
	ASSERT(Lexer->Error != JsonLexer_NoError); // There should always be an error message if something went wrong

	// Update line and column to make them point to the error except for 'unmatched' cases where the start token should be the error location
	if(Lexer->Error != JsonLexer_UnmatchedMultilineComment && Lexer->Error != JsonLexer_UnmatchedDoubleQuote)
		JsonLexerUpdateLineAndColumn(Lexer, PrevPos);

	Token->Str.Length = (mem_size)(int_ptr)(Lexer->Pos - PrevPos);
	Token->Type = JsonToken_Invalid;

	return false;
}

/*
 * Parser
 */

struct json_parser{
	struct json_lexer       Lexer;
	struct json_lexer_token CurrentToken;
	struct json_error       Error;
};

static void JsonSetError(struct json_parser* Parser, u32 Line, u32 Column, json_error_code Code){
	Parser->Error.Code = Code;
	Parser->Error.Line = Line;
	Parser->Error.Column = Column;

	switch(Code){
	case JsonError_None:
		Parser->Error.Str = STR_LIT("No error");
		break;
	case JsonError_Token:
		{
			ASSERT(Parser->Lexer.Error != JsonLexer_NoError);
			struct string ErrorStr;

			switch(Parser->Lexer.Error){
			case JsonLexer_NoError:
				ErrorStr = STR_LIT("No error");
				break;
			case JsonLexer_UnmatchedMultilineComment:
				ErrorStr = STR_LIT("Unmatched '/*'");
				break;
			case JsonLexer_AdditionalDecimal:
				ErrorStr = STR_LIT("Additional '.' in float literal");
				break;
			case JsonLexer_DecimalExponent:
				ErrorStr = STR_LIT("Exponent cannot contain '.'");
				break;
			case JsonLexer_NoDigitAfterDecimal:
				ErrorStr = STR_LIT("Decimal point must be followed by at least one digit");
				break;
			case JsonLexer_InvalidFloat:
				ErrorStr = STR_LIT("Invalid characters in float literal");
				break;
			case JsonLexer_MissingExponent:
				ErrorStr = STR_LIT("Exponent must consist of at least one digit");
				break;
			case JsonLexer_InvalidNumber:
				ErrorStr = STR_LIT("Invalid characters following number literal");
				break;
			case JsonLexer_UnmatchedDoubleQuote:
				ErrorStr = STR_LIT("Unmatched '\"'");
				break;
			case JsonLexer_InvalidToken:
				ErrorStr = STR_LIT("Invalid token");
				break;
			default:
				ErrorStr = STR_LIT("Invalid error code");
			}

			Parser->Error.Str = ErrorStr;
			break;
		}
	case JsonError_InvalidKey:
		Parser->Error.Str = STR_LIT("Key must be a string");
		break;
	case JsonError_InvalidValue:
		Parser->Error.Str = STR_LIT("Expected value");
		break;
	case JsonError_UnmatchedArray:
		Parser->Error.Str = STR_LIT("Unmatched '['");
		break;
	case JsonError_UnmatchedObject:
		Parser->Error.Str = STR_LIT("Unmatched '{'");
		break;
	case JsonError_MissingComma:
		Parser->Error.Str = STR_LIT("Expected ','");
		break;
	case JsonError_MissingColon:
		Parser->Error.Str = STR_LIT("Expected ':'");
		break;
	case JsonError_OutOfMemory:
		Parser->Error.Str = STR_LIT("Out of memory");
		break;
	default:
		ASSERT(!"Invalid json error");
	}
}


static void* JsonPushBytes(struct json_parser* Parser, struct memory_arena* Arena, mem_size Size, u32 Alignment){
	void* Mem = PushBytesAligned(Arena, Size, Alignment);

	if(!Mem)
		JsonSetError(Parser, Parser->Lexer.Line, Parser->Lexer.Column, JsonError_OutOfMemory);

	return Mem;
}

struct string JsonPushString(struct json_parser* Parser, struct memory_arena* Arena, struct string Str){
	struct string Result = PushString(Arena, Str);

	if(Result.Length == 0 && Str.Length > 0)
		JsonSetError(Parser, Parser->Lexer.Line, Parser->Lexer.Column, JsonError_OutOfMemory);

	return Result;
}

#define JSON_PUSH_TYPE(parser, arena, type, out) \
	(out) = JsonPushBytes((parser), (arena), sizeof(type), ALIGNOF(type)); \
	if(!(out)) \
		return false

#define JSON_PUSH_ARRAY(parser, arena, type, count, out) \
	(out) = JsonPushBytes((parser), (arena), sizeof(type) * (count), ALIGNOF(type)); \
	if(!(out)) \
		return false

#define JSON_PUSH_STRING(parser, arena, str, out) \
	(out) = JsonPushString((parser), (arena), (str)); \
	if(!(out).Data) \
		return false

static b8 JsonNextToken(struct json_parser* Parser){
	if(!LexerNextToken(&Parser->Lexer, &Parser->CurrentToken) && Parser->CurrentToken.Type != JsonToken_EndOfFile){
		JsonSetError(Parser, Parser->Lexer.Line, Parser->Lexer.Column, JsonError_Token);

		return false;
	}

	return true;
}

static void InitializeJsonParser(struct json_parser* Parser, struct string Text){
	JsonLexerInitialize(&Parser->Lexer, Text, false);
	JsonNextToken(Parser);
	Parser->Error = (struct json_error){0};
}

static b8 ParseJsonValue(struct json_parser* Parser, union json_value* Out, struct memory_arena* Arena);

static b8 ParseJsonArray(struct json_parser* Parser, union json_value* Out, struct memory_arena* Arena){
	ASSERT(Parser->CurrentToken.Type == '[');

	u32 Line = Parser->CurrentToken.Line;
	u32 Column = Parser->CurrentToken.Column;

	if(!JsonNextToken(Parser))
		return false;

	Out->Type = Json_Array;

	if(Parser->CurrentToken.Type != ']'){
		struct json_array_item* FirstItem;
		JSON_PUSH_TYPE(Parser, Arena, struct json_array_item, FirstItem);

		if(!FirstItem)
			return false;

		struct json_array_item** Item = &FirstItem;
		u32                      ItemCount = 1;

		for(;;){
			if(!ParseJsonValue(Parser, &(*Item)->Value, Arena))
				return false;

			if(Parser->CurrentToken.Type == ','){
				JsonNextToken(Parser);
				Item = &(*Item)->Next;
				JSON_PUSH_TYPE(Parser, Arena, struct json_array_item, *Item);

				if(!*Item)
					return false;

				++ItemCount;
			}else if(Parser->CurrentToken.Type == JsonToken_EndOfFile || Parser->CurrentToken.Type == '}'){ // '}' is an indication for missing ]
				JsonSetError(Parser, Line, Column, JsonError_UnmatchedArray);

				return false;
			}else if(Parser->CurrentToken.Type != ']'){
				JsonSetError(Parser, Parser->CurrentToken.Line, Parser->CurrentToken.Column, JsonError_MissingComma);

				return false;
			}else{
				break;
			}
		}

		JSON_PUSH_ARRAY(Parser, Arena, struct json_array_item*, ItemCount, Out->Array.Items );

		if(!Out->Array.Items)
			return false;

		Out->Array.Count = ItemCount;

		struct json_array_item** ItemPtr = Out->Array.Items;

		for(struct json_array_item* It = FirstItem; It; It = It->Next){
			*ItemPtr = It;
			++ItemPtr;
		}
	}

	JsonNextToken(Parser);

	return true;
}

static b8 ParseJsonObject(struct json_parser* Parser, union json_value* Out, struct memory_arena* Arena){
	ASSERT(Parser->CurrentToken.Type == '{');

	u32 Line = Parser->CurrentToken.Line;
	u32 Column = Parser->CurrentToken.Column;

	if(!JsonNextToken(Parser))
		return false;

	Out->Type = Json_Object;

	if(Parser->CurrentToken.Type != '}'){
		struct json_property* FirstProperty;
		JSON_PUSH_TYPE(Parser, Arena, struct json_property, FirstProperty);

		if(!FirstProperty)
			return false;

		struct json_property** Property = &FirstProperty;
		u32                    PropertyCount = 1;

		for(;;){
			if(Parser->CurrentToken.Type != JsonToken_String){
				JsonSetError(Parser, Parser->CurrentToken.Line, Parser->CurrentToken.Column, JsonError_InvalidKey);
				return false;
			}

			struct string Key = Parser->CurrentToken.Str;

			++Key.Data;
			Key.Length -= 2;
			JSON_PUSH_STRING(Parser, Arena, Key, (*Property)->Key);

			if(!JsonNextToken(Parser))
				return false;

			if(Parser->CurrentToken.Type != ':'){
				JsonSetError(Parser, Parser->CurrentToken.Line, Parser->CurrentToken.Column, JsonError_MissingColon);

				return false;
			}

			if(!JsonNextToken(Parser))
				return false;

			if(!ParseJsonValue(Parser, &(*Property)->Value, Arena))
				return false;

			if(Parser->CurrentToken.Type == ','){
				JsonNextToken(Parser);
				Property = &(*Property)->Next;
				JSON_PUSH_TYPE(Parser, Arena, struct json_property, *Property);

				if(!*Property)
					return false;

				++PropertyCount;
			}else if(Parser->CurrentToken.Type == JsonToken_EndOfFile || Parser->CurrentToken.Type == ']'){ // ']' is an indication for missing }
				JsonSetError(Parser, Line, Column, JsonError_UnmatchedObject);

				return false;
			}else if(Parser->CurrentToken.Type != '}'){
				JsonSetError(Parser, Parser->CurrentToken.Line, Parser->CurrentToken.Column, JsonError_MissingComma);

				return false;
			}else{
				break;
			}
		}

		JSON_PUSH_ARRAY(Parser, Arena, struct json_property*, PropertyCount, Out->Object.Properties);

		if(!Out->Object.Properties)
			return false;

		Out->Object.PropertyCount = PropertyCount;

		u32 PropertyHashSize = NearestPowerOfTwo(PropertyCount);
		u32 NumIndices = MAX(PropertyHashSize, PropertyCount);
		i32* Indices;
		JSON_PUSH_ARRAY(Parser, Arena, i32, PropertyHashSize + NumIndices, Indices);

		if(!Indices)
			return false;

		InitializeIndexHash(&Out->Object.PropertyHash, Indices, PropertyHashSize, Indices + PropertyHashSize, NumIndices);

		i32 Index = 0;

		for(struct json_property* It = FirstProperty; It; It = It->Next){
			AddHashIndex(&Out->Object.PropertyHash, HashString(It->Key), Index);
			Out->Object.Properties[Index] = It;
			++Index;
		}
	}

	JsonNextToken(Parser);

	return true;
}

static b8 ParseJsonValue(struct json_parser* Parser, union json_value* Out, struct memory_arena* Arena){
	switch(Parser->CurrentToken.Type){
	case JsonToken_Null:
		Out->Type = Json_Null;
		JsonNextToken(Parser);
		return true;
	case JsonToken_True:
		Out->Type = Json_Bool;
		Out->Bool.Value = true;
		JsonNextToken(Parser);
		return true;
	case JsonToken_False:
		Out->Type = Json_Bool;
		Out->Bool.Value = false;
		JsonNextToken(Parser);
		return true;
	case JsonToken_Number:
		{
			b8 Result = false;
			char TempBuffer[64];

			errno = 0;

			if(Parser->CurrentToken.Str.Length >= ARRAY_COUNT(TempBuffer) - 1){
				Result = false; // Unreasonably large number
			}else{
				// Workaround for GCC on windows:
				// strtold crashes due to a stack overflow if the input string is very large.
				// This is fixed by only copying the part we care about to a temporary zero terminated buffer.
				CopyMemory(TempBuffer, Parser->CurrentToken.Str.Data, Parser->CurrentToken.Str.Length);
				TempBuffer[Parser->CurrentToken.Str.Length] = '\0';

				long double Number = strtold(TempBuffer, NULL);

				if(errno == 0){
					Out->Type = Json_Number;
					Out->Number.Value = (double)Number;
					Result = true;
				}
			}

			if(!Result)
				JsonSetError(Parser, Parser->CurrentToken.Line, Parser->CurrentToken.Column, JsonError_InvalidValue);

			JsonNextToken(Parser);

			return Result;
		}
	case JsonToken_String:
		{
			struct string String = Parser->CurrentToken.Str;

			++String.Data;
			String.Length -= 2;
			Out->Type = Json_String;
			JSON_PUSH_STRING(Parser, Arena, String, Out->String.Value);

			if(!Out->String.Value.Data)
				return false;

			JsonNextToken(Parser);

			return true;
		}
	case '[':
		return ParseJsonArray(Parser, Out, Arena);
	case '{':
		return ParseJsonObject(Parser, Out, Arena);
	}

	JsonSetError(Parser, Parser->CurrentToken.Line, Parser->CurrentToken.Column, JsonError_InvalidValue);

	return false;
}

static mem_size PushJsonValueString(struct memory_arena* Arena, const union json_value* Value, struct string Indent, u32 NumIndents){
	mem_size UsedSize = 0;

#define DO_INDENT(num) \
	for(u32 IndentIndex = 0; IndentIndex < (num); ++IndentIndex) \
		PushString(Arena, Indent); \
	UsedSize += (num) * Indent.Length

#define DO_NEWLINE \
	if(Indent.Length > 0) \
		UsedSize += PushString(Arena, STR_LIT("\n")).Length

	switch(Value->Type){
	case Json_Null:
		UsedSize += PushString(Arena, STR_LIT("null")).Length;
		break;
	case Json_Bool:
		UsedSize += PushString(Arena, Value->Bool.Value ? STR_LIT("true") : STR_LIT("false")).Length;
		break;
	case Json_Number:
		{
			char TempBuffer[256];
			struct memory_arena TempArena;

			InitializeStaticArena(&TempArena, TempBuffer, sizeof(TempBuffer));

			struct string Number = PushStringf(&TempArena, "%Lf", Value->Number.Value);
			mem_size NumberSize = Number.Length;

			// Strip trailing zeroes behind decimal point
			for(mem_size i = Number.Length; i > 0; --i){
				if(Number.Data[i - 1] == '.'){
					--Number.Length;
					break;
				}else if(Number.Data[i - 1] == '0'){
					--Number.Length;
				}else{
					// Prevent stripping when there is no decimal point
					while(i > 0){
						--i;

						if(Number.Data[i] == '.')
							break;
						else if(i == 0)
							Number.Length = NumberSize;
					}

					break;
				}
			}

			UsedSize += PushString(Arena, Number).Length;
			break;
		}
	case Json_String: // TODO: Escape special characters in string
		UsedSize += PushStringf(Arena, "\"%.*s\"", EXPAND_STRING(Value->String.Value)).Length;
		break;
	case Json_Array:
		UsedSize += PushString(Arena, STR_LIT("[")).Length;

		for(u32 i = 0; i < Value->Array.Count; ++i){
			DO_NEWLINE;
			DO_INDENT(NumIndents + 1);

			mem_size Size = PushJsonValueString(Arena, &Value->Array.Items[i]->Value, Indent, NumIndents + 1);

			if(Size == 0)
				return 0;

			UsedSize += Size;

			if(i != Value->Array.Count - 1){
				UsedSize += PushString(Arena, STR_LIT(",")).Length;
			}else{
				DO_NEWLINE;
				DO_INDENT(NumIndents);
				break;
			}
		}

		UsedSize += PushString(Arena, STR_LIT("]")).Length;
		break;
	case Json_Object:
		UsedSize += PushString(Arena, STR_LIT("{")).Length;

		for(u32 i = 0; i < Value->Object.PropertyCount; ++i){
			DO_NEWLINE;
			DO_INDENT(NumIndents + 1);
			UsedSize += PushStringf(Arena, "\"%.*s\":%s", EXPAND_STRING(Value->Object.Properties[i]->Key), Indent.Length > 0 ? " " : "").Length;

			mem_size Size = PushJsonValueString(Arena, &Value->Object.Properties[i]->Value, Indent, NumIndents + 1);

			if(Size == 0)
				return 0;

			UsedSize += Size;

			if(i != Value->Object.PropertyCount - 1){
				UsedSize += PushString(Arena, STR_LIT(",")).Length;
			}else{
				DO_NEWLINE;
				DO_INDENT(NumIndents);
				break;
			}
		}

		UsedSize += PushString(Arena, STR_LIT("}")).Length;
	}

#undef DO_NEWLINE
#undef DO_INDENT

	return UsedSize;
}

/*
 * Json interface
 */

union json_value* ParseJson(struct memory_arena* Arena, struct string Text, struct json_error* Error){
	struct temporary_memory TempMem;
	struct json_parser Parser;

	InitializeJsonParser(&Parser, Text);
	BeginTemporaryMemory(&TempMem, Arena);

	union json_value* Result = PUSH_TYPE(Arena, union json_value);

	if(!Result){
		JsonSetError(&Parser, 0, 0, JsonError_OutOfMemory);

		goto error;
	}

	if(ParseJsonValue(&Parser, Result, Arena)){
		KeepTemporaryMemory(&TempMem);
	}else{
error:
		ASSERT(Parser.Error.Code != JsonError_None);

		Result = NULL;
		EndTemporaryMemory(&TempMem);

		if(Error)
			*Error = Parser.Error;
	}

	return Result;
}

union json_value* FindJsonValue(union json_value* Parent, struct string Key){
	if(Parent->Type != Json_Object && Parent->Type != Json_Array)
		return NULL;

	struct json_lexer Lexer;
	struct json_lexer_token Token;

	JsonLexerInitialize(&Lexer, Key, true);
	LexerNextToken(&Lexer, &Token);

	union json_value* Value = Parent;

	do{
		if(Token.Type == '.')
			LexerNextToken(&Lexer, &Token);

		switch(Token.Type){
		case JsonToken_Identifier:
			{
				if(Value->Type != Json_Object)
					return NULL;

				struct index_hash* Hash = &Value->Object.PropertyHash;
				union json_value* Temp = NULL;

				for(i32 Index = FirstHashIndex(Hash, HashString(Token.Str)); Index != INVALID_INDEX; Index = NextHashIndex(Hash, Index)){
					if(CompareStrings(Token.Str, Value->Object.Properties[Index]->Key) == 0){
						Temp = &Value->Object.Properties[Index]->Value;
						break;
					}
				}

				Value = Temp;

				if(!Value)
					return NULL;

				break;
			}
		case '[':
			LexerNextToken(&Lexer, &Token);

			if(Token.Type == JsonToken_Number){
				unsigned long Index = strtoul(Token.Str.Data, NULL, 0);

				if(Value->Type == Json_Array && Index < Value->Array.Count)
					Value = &Value->Array.Items[Index]->Value;
				else if(Value->Type == Json_Object && Index < Value->Object.PropertyCount)
					Value = &Value->Object.Properties[Index]->Value;
				else
					return NULL;
			}else if(Token.Type == JsonToken_String){
				if(Value->Type != Json_Object)
					return NULL;

				struct string KeyStr = Token.Str;

				++KeyStr.Data;
				KeyStr.Length -= 2;

				struct index_hash* Hash = &Value->Object.PropertyHash;
				union json_value* Temp = NULL;

				for(i32 Index = FirstHashIndex(Hash, HashString(KeyStr)); Index != INVALID_INDEX; Index = NextHashIndex(Hash, Index)){
					if(CompareStrings(KeyStr, Value->Object.Properties[Index]->Key) == 0){
						Temp = &Value->Object.Properties[Index]->Value;
						break;
					}
				}

				Value = Temp;

				if(!Value)
					return NULL;
			}else{
				return NULL;
			}

			LexerNextToken(&Lexer, &Token);

			if(Token.Type != ']')
				return NULL;

			break;
		case JsonToken_EndOfFile:
			break;
		default:
			return NULL;
		}
	}while(LexerNextToken(&Lexer, &Token));

	if(Token.Type == JsonToken_Invalid)
		return NULL;

	return Value;
}

struct string JsonToString(struct memory_arena* Arena, const union json_value* Json, struct string Indent){
	struct string Result;
	arena_type ArenaType = Arena->Type;

	// We need a contiguous buffer for the output string, so we temporarily set the arena type to static to prevent it from allocating blocks
	if(Arena->Type == Arena_Dynamic)
		Arena->Type = Arena_Static;

	struct temporary_memory TempMem;

	BeginTemporaryMemory(&TempMem, Arena);

	Result = PushString(Arena, STR_LIT(""));
	Result.Length = PushJsonValueString(Arena, Json, Indent, 0);

	if(Result.Length > 0)
		KeepTemporaryMemory(&TempMem);
	else
		EndTemporaryMemory(&TempMem);

	Arena->Type = ArenaType;

	return Result;
}
