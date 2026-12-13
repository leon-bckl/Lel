#ifndef LEL_HASH_H
#define LEL_HASH_H

#include "global.h"

BEGIN_API

typedef struct IndexHash{
	i32* hashIndices;
	i32* indices;
	u32  hashCount;
	u32  indexCount;
} IndexHash;

API void CALL hash_init(IndexHash* hash, i32* hashIndices, u32 hashCount, i32* indices, u32 indexCount);
API void CALL hash_insert(IndexHash* hash, u64 hashValue, i32 index);
API void CALL hash_append(IndexHash* hash, u64 hashValue, i32 index);
API void CALL hash_remove(IndexHash* hash, i32 index);

INLINE i32 hash_first(const IndexHash* hash, u64 hashValue)
{
	return hash->hashCount > 0 ? hash->hashIndices[hashValue & (hash->hashCount - 1)] : INVALID_INDEX;
}

INLINE i32 hash_next(const IndexHash* hash, i32 index)
{
	return hash->indices[index];
}

END_API

#endif /* LEL_HASH_H */
