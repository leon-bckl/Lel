#include "indexhash.h"

void CALL IndexHashInit(IndexHash* hash, i32* hashIndices, u32 hashCount, i32* indices, u32 indexCount)
{
	ASSERT(IS_POW2(hashCount));

	hash->hashIndices = hashIndices;
	hash->indices     = indices;
	hash->hashCount   = hashCount;
	hash->indexCount  = indexCount;

	for(u32 i = 0; i < hash->hashCount; ++i)
		hash->hashIndices[i] = INVALID_INDEX;
}

void CALL IndexHashInsert(IndexHash* hash, u64 hashValue, i32 index)
{
	ASSERT(hash->indexCount > (u32)index);

	u32 hashIndex = (u32)(hashValue & (hash->hashCount - 1));
	hash->indices[index] = hash->hashIndices[hashIndex];
	hash->hashIndices[hashIndex] = index;
}

void CALL IndexHashAppend(IndexHash* hash, u64 hashValue, i32 index)
{
	ASSERT(hash->indexCount > (u32)index);

	u32  hashIndex = (u32)(hashValue & (hash->hashCount - 1));
	i32* tmp = &hash->hashIndices[hashIndex];

	if(*tmp == INVALID_INDEX)
	{
		hash->hashIndices[hashIndex] = index;
		hash->indices[index] = INVALID_INDEX;
	}
	else
	{
		while(hash->indices[*tmp] != INVALID_INDEX)
			tmp = &hash->indices[*tmp];

		hash->indices[*tmp] = index;
		hash->indices[index] = INVALID_INDEX;
	}
}

void CALL IndexHashRemove(IndexHash* hash, i32 index)
{
	i32* tmp = NULL;

	/* Search for index in the hash array */

	for(u32 i = 0; i < hash->hashCount; ++i)
	{
		if(hash->hashIndices[i] == index)
		{
			tmp = &hash->hashIndices[i];
			break;
		}
	}

	/* If not found, search for index in the indices array */

	if(!tmp)
	{
		for(u32 i = 0; i < hash->indexCount; ++i)
		{
			if(hash->indices[i] == index)
			{
				tmp = &hash->indices[i];
				break;
			}
		}
	}

	/* If found, remove index and replace with next value */

	if(tmp)
	{
		do
		{
			i32* nextIndex = &hash->indices[*tmp];

			*tmp = *nextIndex;
			tmp = nextIndex;
		}
		while(*tmp != INVALID_INDEX);
	}
}
