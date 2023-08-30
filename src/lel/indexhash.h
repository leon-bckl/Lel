#ifndef LEL_INDEX_HASH_INCLUDED
#define LEL_INDEX_HASH_INCLUDED

#include "global.h"

struct index_hash{
	i32* HashIndices;
	i32* Indices;
	u32  HashCount;
	u32  IndexCount;
};

API void CALL InitializeIndexHash(struct index_hash* Hash, i32* HashIndices, u32 HashCount, i32* Indices, u32 IndexCount);
API void CALL InsertHashIndex(struct index_hash* Hash, u64 HashValue, i32 Index);
API void CALL AppendHashIndex(struct index_hash* Hash, u64 HashValue, i32 Index);
API void CALL RemoveHashIndex(struct index_hash* Hash, i32 Index);

INLINE i32 FirstHashIndex(const struct index_hash* Hash, u64 HashValue){
	return Hash->HashCount > 0 ? Hash->HashIndices[HashValue & (Hash->HashCount - 1)] : INVALID_INDEX;
}

INLINE i32 NextHashIndex(const struct index_hash* Hash, i32 Index){
	return Hash->Indices[Index];
}

#endif /* LEL_INDEX_HASH_INCLUDED */
