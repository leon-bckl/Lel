#ifndef LEL_JSON_INCLUDED
#define LEL_JSON_INCLUDED

#include "global.h"

#include "indexHash.h"

BEGIN_API

struct memory_arena;

ENUM(json_value_type, u32){
	Json_Null,
	Json_Bool,
	Json_Number,
	Json_String,
	Json_Array,
	Json_Object
};

struct json_array_item;
struct json_property;

union json_value{
	json_value_type Type;

	struct{
		json_value_type          _Type;
	} Null;

	struct{
		json_value_type          _Type;
		b32                      Value;
	} Bool;

	struct{
		json_value_type          _Type;
		double                   Value;
	} Number;

	struct{
		json_value_type          _Type;
		struct string            Value;
	} String;

	struct{
		json_value_type          _Type;
		u32                      Count;
		struct json_array_item** Items;
	} Array;

	struct{
		json_value_type          _Type;
		u32                      PropertyCount;
		struct json_property**   Properties;
		struct index_hash        PropertyHash;
	} Object;
};

struct json_array_item{
	struct json_array_item* Next;
	union  json_value       Value;
};

struct json_property{
	struct json_property* Next;
	union  json_value     Value;
	struct string         Key;
};

ENUM(json_error_code, u32){
	JsonError_None,
	JsonError_Token,
	JsonError_InvalidKey,
	JsonError_InvalidValue,
	JsonError_UnmatchedArray,
	JsonError_UnmatchedObject,
	JsonError_MissingComma,
	JsonError_MissingColon,
	JsonError_OutOfMemory
};

struct json_error{
	json_error_code Code;
	u32             Line;
	u32             Column;
	struct string   Str;
};

union json_value* ParseJson(struct memory_arena* Arena, struct string Text, struct json_error* Error);
union json_value* FindJsonValue(union json_value* Parent, struct string Key);
struct string     JsonToString(struct memory_arena* Arena, const union json_value* Json, struct string Indent);

END_API

#endif // LEL_JSON_INCLUDED
