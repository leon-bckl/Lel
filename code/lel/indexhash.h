#ifndef LEL_INDEX_HASH_INCLUDED
#define LEL_INDEX_HASH_INCLUDED

#include "global.h"

struct index_hash{
	i32* HashIndices;
	i32* Indices;
	u32  HashCount;
	u32  IndexCount;
};

INLINE void InitializeIndexHash(struct index_hash* Hash, i32* HashIndices, u32 HashCount, i32* Indices, u32 IndexCount){
	ASSERT(IS_POW2(HashCount));

	Hash->HashIndices = HashIndices;
	Hash->Indices = Indices;
	Hash->HashCount = HashCount;
	Hash->IndexCount = IndexCount;

	for(u32 i = 0; i < Hash->HashCount; ++i)
		Hash->HashIndices[i] = INVALID_INDEX;
}

INLINE void InsertHashIndex(struct index_hash* Hash, u64 HashValue, i32 Index){
	ASSERT(Hash->IndexCount > (u32)Index);

	u32 HashIndex = (u32)(HashValue & (Hash->HashCount - 1));
	Hash->Indices[Index] = Hash->HashIndices[HashIndex];
	Hash->HashIndices[HashIndex] = Index;
}

INLINE void AppendHashIndex(struct index_hash* Hash, u64 HashValue, i32 Index){
	ASSERT(Hash->IndexCount > (u32)Index);

	u32 HashIndex = (u32)(HashValue & (Hash->HashCount - 1));
	i32* Tmp = &Hash->HashIndices[HashIndex];

	if(*Tmp == INVALID_INDEX){
		Hash->HashIndices[HashIndex] = Index;
		Hash->Indices[Index] = INVALID_INDEX;
	}else{
		while(Hash->Indices[*Tmp] != INVALID_INDEX)
			Tmp = &Hash->Indices[*Tmp];

		Hash->Indices[*Tmp] = Index;
		Hash->Indices[Index] = INVALID_INDEX;
	}
}

INLINE void RemoveHashIndex(struct index_hash* Hash, i32 Index){
	i32* Tmp = NULL;

	/* Search for Index in the hash array */

	for(u32 i = 0; i < Hash->HashCount; ++i){
		if(Hash->HashIndices[i] == Index){
			Tmp = &Hash->HashIndices[i];
			break;
		}
	}

	/* If not found, search for Index in the Indices array */

	if(!Tmp){
		for(u32 i = 0; i < Hash->IndexCount; ++i){
			if(Hash->Indices[i] == Index){
				Tmp = &Hash->Indices[i];
				break;
			}
		}
	}

	/* If found, remove Index and replace with next value */

	if(Tmp){
		do{
			i32* NextIndex = &Hash->Indices[*Tmp];

			*Tmp = *NextIndex;
			Tmp = NextIndex;
		}while(*Tmp != INVALID_INDEX);
	}
}

INLINE i32 FirstHashIndex(const struct index_hash* Hash, u64 HashValue){
	return Hash->HashCount > 0 ? Hash->HashIndices[HashValue & (Hash->HashCount - 1)] : INVALID_INDEX;
}

INLINE i32 NextHashIndex(const struct index_hash* Hash, i32 Index){
	return Hash->Indices[Index];
}

#endif /* LEL_INDEX_HASH_INCLUDED */
