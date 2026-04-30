#ifndef LEL_INDEX_HASH_H
#define LEL_INDEX_HASH_H

#include "global.h"

typedef struct IndexHash{
	i32* hashIndices;
	i32* indices;
	u32  hashCount;
	u32  indexCount;
} IndexHash;

API void CALL IndexHashInit(IndexHash* hash, i32* hashIndices, u32 hashCount, i32* indices, u32 indexCount);
API void CALL IndexHashInsert(IndexHash* hash, u64 hashValue, i32 index);
API void CALL IndexHashAppend(IndexHash* hash, u64 hashValue, i32 index);
API void CALL IndexHashRemove(IndexHash* hash, i32 index);

INLINE i32 IndexHashFirst(const IndexHash* hash, u64 hashValue)
{
	return hash->hashCount > 0 ? hash->hashIndices[hashValue & (hash->hashCount - 1)] : INVALID_INDEX;
}

INLINE i32 IndexHashNext(const IndexHash* hash, i32 index)
{
	return hash->indices[index];
}

#endif /* LEL_INDEX_HASH_H */
