#ifndef LEL_JSON_INCLUDED
#define LEL_JSON_INCLUDED

#include "global.h"

#include "indexhash.h"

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
	enum_json_value_type Type;

	struct{
		enum_json_value_type     _Type;
	} Null;

	struct{
		enum_json_value_type     _Type;
		b32                      Value;
	} Bool;

	struct{
		enum_json_value_type     _Type;
		f64                      Value;
	} Number;

	struct{
		enum_json_value_type     _Type;
		struct string            Value;
	} String;

	struct{
		enum_json_value_type     _Type;
		u32                      Count;
		struct json_array_item** Items;
	} Array;

	struct{
		enum_json_value_type     _Type;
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
	enum_json_error_code Code;
	u32                  Line;
	u32                  Column;
	struct string        Str;
};

API union json_value* CALL ParseJson(struct memory_arena* Arena, struct string Text, struct json_error* Error);
API union json_value* CALL FindJsonValue(union json_value* Parent, struct string Key);
API struct string     CALL JsonToString(struct memory_arena* Arena, const union json_value* Json, struct string Indent);

END_API

#endif /* LEL_JSON_INCLUDED */
