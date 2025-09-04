#ifndef LEL_INDEX_HASH_INCLUDED
#define LEL_INDEX_HASH_INCLUDED

#include "global.h"

struct index_hash{
	i32* HashIndices;
	i32* Indices;
	u32  HashCount;
	u32  IndexCount;
};

API void CALL IndexHashInit(struct index_hash* Hash, i32* HashIndices, u32 HashCount, i32* Indices, u32 IndexCount);
API void CALL IndexHashInsert(struct index_hash* Hash, u64 HashValue, i32 Index);
API void CALL IndexHashAppend(struct index_hash* Hash, u64 HashValue, i32 Index);
API void CALL IndexHashRemove(struct index_hash* Hash, i32 Index);

INLINE i32 IndexHashFirst(const struct index_hash* Hash, u64 HashValue)
{
	return Hash->HashCount > 0 ? Hash->HashIndices[HashValue & (Hash->HashCount - 1)] : INVALID_INDEX;
}

INLINE i32 IndexHashNext(const struct index_hash* Hash, i32 Index)
{
	return Hash->Indices[Index];
}

#endif /* LEL_INDEX_HASH_INCLUDED */
