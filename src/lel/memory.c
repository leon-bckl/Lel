#include "memory.h"

#define CACHE_LINE_SIZE 64
#define MIN_ALLOCATION_SIZE 128

#if COMPILER_MSVC
#pragma warning(push)
#pragma warning(disable: 4214) // warning C4214: nonstandard extension used: bit field types other than int
#endif
struct AllocationHeader{
	usize size        : sizeof(usize) * 8 - 1;
	usize isAllocated : 1;
	struct AllocationHeader* next;
	// The following members are only valid if !isAllocated. Otherwise they are already part of the memory block
	struct AllocationHeader* prevFree;
	struct AllocationHeader* nextFree;
};
#if COMPILER_MSVC
#pragma warning(pop)
#endif

#define ALLOCATION_HEADER_SIZE ALIGN_POW2_UP(OFFSETOF(struct AllocationHeader, prevFree), (usize)MAX_ALIGN)
#define POINTER_FROM_HEADER(header) (void*)((u8*)(header) + ALLOCATION_HEADER_SIZE)
#define HEADER_FROM_POINTER(ptr) ((AllocationHeader*)((u8*)(ptr) - ALLOCATION_HEADER_SIZE))

static void RemoveFromFreelist(Heap* heap, AllocationHeader* header)
{
	if(header == heap->freeList)
		heap->freeList = header->nextFree;

	if(header->prevFree)
		header->prevFree->nextFree = header->nextFree;

	if(header->nextFree)
		header->nextFree->prevFree = header->prevFree;
}

static void AddToFreelist(Heap* heap, AllocationHeader* header)
{
	AllocationHeader** h = &heap->freeList;

	while(*h && (*h)->nextFree && (*h)->nextFree->size < header->size)
		h = &(*h)->nextFree;

	header->prevFree = *h;

	if(*h)
	{
		header->nextFree = (*h)->nextFree;
		(*h)->nextFree = header;

		if(header->nextFree)
			header->nextFree->prevFree = header;
	}
	else
	{
		header->nextFree = NULL;
		*h = header;
	}
}

static inline void MergeConsecutiveFreeHeaders(Heap* heap, AllocationHeader* header)
{
	for(AllocationHeader* next = header->next; next && !next->isAllocated; next = next->next)
	{
		RemoveFromFreelist(heap, next);
		header->size += ALLOCATION_HEADER_SIZE + next->size;
		header->next = next->next;
	}
}

static void SplitHeader(Heap* heap, AllocationHeader* header, usize usedSize)
{
	ASSERT(header->isAllocated);

	usize newHeaderOffset = ALIGN_POW2_UP(usedSize, (usize)MAX_ALIGN);
	usize newHeaderSize = header->size - newHeaderOffset - ALLOCATION_HEADER_SIZE;

	if(newHeaderOffset >= header->size || newHeaderSize < MIN_ALLOCATION_SIZE)
		return;

	AllocationHeader* newHeader = (AllocationHeader*)((u8*)POINTER_FROM_HEADER(header) + newHeaderOffset);

	newHeader->next = header->next;
	newHeader->size = newHeaderSize;
	newHeader->isAllocated = false;

	if(header == heap->last)
		heap->last = newHeader;

	AddToFreelist(heap, newHeader);

	header->size = newHeaderOffset;
	header->next = newHeader;
}

/*
 * Memory interface
 */

#define WORD uptr
STATIC_ASSERT(sizeof(WORD) <= 8, MemoryWordSize);
STATIC_ASSERT(IS_POW2(sizeof(WORD)), MemoryWordSizePow2);

void* CALL MemoryCopyImpl(void* restrict dest, const void* restrict src, usize size)
{
	const u8* restrict srcByte  = (const u8*)src;
	u8*       restrict destByte = (u8*)dest;

	// Can only do WORD copy if both dest and src have the same alignment
	if(size > sizeof(WORD) && ((uptr)dest & (sizeof(WORD) - 1)) == ((uptr)src & (sizeof(WORD) - 1)))
	{
		uptr alignmentOffset = (sizeof(WORD) - ((usize)dest & (sizeof(WORD) - 1))) & (sizeof(WORD) - 1);
		size -= alignmentOffset;
		while(alignmentOffset)
		{
			*destByte = *srcByte;
			++srcByte;
			++destByte;
			--alignmentOffset;
		}

		const WORD* restrict srcWord  = (const WORD*)srcByte;
		WORD*       restrict destWord = (WORD*)destByte;

		while(size >= sizeof(WORD))
		{
			*destWord = *srcWord;
			++srcWord;
			++destWord;
			size -= sizeof(WORD);
		}

		srcByte  = (const u8*)srcWord;
		destByte = (u8*)destWord;
	}

	while(size)
	{
		*destByte = *srcByte;
		++srcByte;
		++destByte;
		--size;
	}

	return dest;
}

void* CALL MemoryMoveImpl(void* dest, const void* src, usize size)
{
	if(dest == src || size == 0)
		return dest;

	if((const u8*)src > (u8*)dest || (u8*)dest >= (const u8*)src + size)
	{
		MemoryCopy(dest, src, size);
	}
	else
	{
		while(size)
		{
			--size;
			((u8*)dest)[size] = ((const u8*)src)[size];
		}
	}

	return dest;
}

void* CALL MemoryFillImpl(void* dest, usize size, u8 fill)
{
	u8* destByte = (u8*)dest;

	if(size > sizeof(WORD))
	{
		uptr alignmentOffset = (sizeof(WORD) - ((usize)dest & (sizeof(WORD) - 1))) & (sizeof(WORD) - 1);
		size -= alignmentOffset;
		while(alignmentOffset)
		{
			*destByte = fill;
			++destByte;
			--alignmentOffset;
		}

		BEGIN_IGNORE_WARNINGS // Cast truncates constant value
		const WORD fillWord = (WORD)fill * (WORD)0x0101010101010101;
		END_IGNORE_WARNINGS
		WORD*      destWord = (WORD*)destByte;

		while(size >= sizeof(WORD))
		{
			*destWord = fillWord;
			++destWord;
			size -= sizeof(WORD);
		}

		destByte = (u8*)destWord;
	}

	while(size)
	{
		*destByte = fill;
		++destByte;
		--size;
	}

	return dest;
}

#undef WORD

Arena CALL MakeArena(void* mem, usize size)
{
	ASSERT(mem || size == 0);
	Arena arena;
	arena.memory = mem;
	arena.size = size;
	arena.used = 0;
	return arena;
}

void* CALL ArenaPush(Arena* arena, usize size)
{
	if(arena->size - arena->used < size)
		return NULL;

	void* result = (u8*)arena->memory + arena->used;
	arena->used += size;

	return result;
}

void* CALL ArenaPushAligned(Arena* arena, usize size, usize alignment)
{
	ASSERT(IS_POW2(alignment));
	u8* ptr = (u8*)arena->memory + arena->used;
	usize alignmentOffset = ALIGN_POW2_UP((uptr)ptr, (uptr)alignment) - (uptr)ptr;
	size += alignmentOffset;

	if(arena->size - arena->used < size)
		return NULL;

	void* result = (u8*)arena->memory + arena->used + alignmentOffset;
	arena->used += size;
	ASSERT(((uptr)result & ((uptr)alignment - 1)) == 0);

	return result;
}

void* CALL ArenaPushZeroed(Arena* arena, usize size)
{
	void* result = ArenaPush(arena, size);

	if(result)
		MemoryZero(result, size);

	return result;
}

void* CALL ArenaPushAlignedZeroed(Arena* arena, usize size, usize alignment)
{
	void* result = ArenaPushAligned(arena, size, alignment);

	if(result)
		MemoryZero(result, size);

	return result;
}

void CALL ArenaPop(Arena* arena, usize size)
{
	arena->used -= size;
}

String CALL ArenaPushString(Arena* arena, String str)
{
	u8* buffer = (u8*)ArenaPush(arena, str.len);
	String result;

	if(buffer)
	{
		MemoryCopy(buffer, str.data, str.len);
		result.data = buffer;
		result.len = str.len;
	}
	else
	{
		result.data = NULL;
		result.len = 0;
	}

	return result;
}

void CALL ArenaBeginTemp(ArenaTemp* tempMem, Arena* arena)
{
	tempMem->arena = arena;
	tempMem->used = arena->used;
}

void CALL ArenaEndTemp(ArenaTemp* tempMem)
{
	if(!tempMem->arena)
		return;

	tempMem->arena->used = tempMem->used;
}

void CALL ArenaKeepTemp(ArenaTemp* tempMem)
{
	tempMem->arena = NULL;
	tempMem->used = 0;
}

void CALL HeapInit(Heap* heap, Arena* arena, usize initialSize, u32 flags)
{
	ASSERT(initialSize > ALLOCATION_HEADER_SIZE);

	AllocationHeader* header = ArenaPushAligned(arena, initialSize, MAX_ALIGN);

	heap->arena = arena;
	heap->freeList = header;
	heap->freeList->size = initialSize - ALLOCATION_HEADER_SIZE;
	heap->last = heap->freeList;
	heap->flags = flags;
}

void CALL HeapInitStatic(Heap* heap, void* memory, usize size, u32 flags)
{
	ASSERT(size > ALLOCATION_HEADER_SIZE);

	heap->arena = NULL;
	heap->freeList = memory;
	heap->freeList->size = size - ALLOCATION_HEADER_SIZE;
	heap->last = heap->freeList;
	heap->flags = flags;
}

void* CALL HeapAllocate(Heap* heap, usize size)
{
	ASSERT(size > 0);

	AllocationHeader* header = NULL;

	for(AllocationHeader* tmp = heap->freeList; tmp; tmp = tmp->nextFree)
	{
		MergeConsecutiveFreeHeaders(heap, tmp);

		if(tmp->size >= size)
		{
			header = tmp;

			break;
		}
	}

	if(!header)
	{
		if(!heap->arena || (heap->flags & Heap_DynamicExpand) == 0)
			return NULL;

		header = ArenaPushAligned(heap->arena, ALLOCATION_HEADER_SIZE + MAX(size, MIN_ALLOCATION_SIZE), MAX_ALIGN);

		if(!header)
			return NULL;
	}

	header->isAllocated = true;

	RemoveFromFreelist(heap, header);
	SplitHeader(heap, header, size);

	return POINTER_FROM_HEADER(header);
}

void* CALL HeapRealloc(Heap* heap, void* ptr, usize newSize)
{
	if(!ptr)
		return HeapAllocate(heap, newSize);

	if(newSize == 0)
	{
		HeapFree(heap, ptr);

		return NULL;
	}

	AllocationHeader* header = HEADER_FROM_POINTER(ptr);

	ASSERT(header->isAllocated);

	if(newSize > header->size)
	{
		if(header->next && !header->next->isAllocated && header->size + header->next->size + ALLOCATION_HEADER_SIZE >= newSize){ // Merge header with next free one
			RemoveFromFreelist(heap, header->next);

			header->size += header->next->size + ALLOCATION_HEADER_SIZE;
			header->next = header->next->next;

			SplitHeader(heap, header, newSize);
		}
		else{ // Allocate new block and copy bytes over
			void* tmp = HeapAllocate(heap, newSize);

			if(tmp)
				MemoryCopy(tmp, ptr, header->size);

			HeapFree(heap, ptr);
			ptr = tmp;
		}
	}
	else if((heap->flags & Heap_NoShrink) == 0){ // Shrink existing allocation
		SplitHeader(heap, header, newSize);
	}

	return ptr;
}


void* CALL HeapAllocateZeroed(Heap* heap, usize size)
{
	void* result = HeapAllocate(heap, size);

	if(result)
		MemoryZero(result, size);

	return result;
}

void* CALL HeapReallocZeroed(Heap* heap, void* ptr, usize newSize)
{
	if(!ptr)
		return HeapAllocateZeroed(heap, newSize);

	usize oldSize = HEADER_FROM_POINTER(ptr)->size;
	void* result = HeapRealloc(heap, ptr, newSize);

	if(result && newSize > oldSize)
		MemoryZero((u8*)result + oldSize, newSize - oldSize);

	return result;
}

void CALL HeapFree(Heap* heap, void* ptr)
{
	if(!ptr)
		return;

	AllocationHeader* header = HEADER_FROM_POINTER(ptr);

	ASSERT(header->isAllocated);

	header->isAllocated = false;

	AddToFreelist(heap, header);
	MergeConsecutiveFreeHeaders(heap, header);
}

void* CALL HeapAllocateMax(Heap* heap, usize* size)
{
	AllocationHeader* max = heap->freeList;
	void* result = NULL;

	for(AllocationHeader* tmp = heap->freeList; tmp; tmp = tmp->nextFree)
	{
		MergeConsecutiveFreeHeaders(heap, tmp);

		if(tmp->size > max->size)
			max = tmp;
	}

	if(max)
	{
		if(size)
			*size = max->size;

		RemoveFromFreelist(heap, max);

		max->isAllocated = true;
		result = POINTER_FROM_HEADER(max);
	}

	return result;
}

String CALL HeapAllocateString(Heap* heap, String str)
{
	String result = {0};

	if(str.len > 0)
	{
		u8* data = (u8*)HeapAllocate(heap, str.len);

		if(data)
		{
			MemoryCopy(data, str.data, str.len);
			result.data = data;
			result.len = str.len;
		}
	}

	return result;
}
