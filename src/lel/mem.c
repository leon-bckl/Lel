#include "mem.h"

#define CACHE_LINE_SIZE 64
#define MIN_ALLOCATION_SIZE 128

#ifdef COMPILER_MSVC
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
#ifdef COMPILER_MSVC
#pragma warning(pop)
#endif

#define ALLOCATION_HEADER_SIZE ALIGN_POW2_UP(OFFSETOF(struct AllocationHeader, prevFree), (usize)MAX_ALIGN)
#define POINTER_FROM_HEADER(header) (void*)((u8*)(header) + ALLOCATION_HEADER_SIZE)
#define HEADER_FROM_POINTER(ptr) ((AllocationHeader*)((u8*)(ptr) - ALLOCATION_HEADER_SIZE))

static void freelist_remove(Heap* heap, AllocationHeader* header)
{
	if(header == heap->freeList)
		heap->freeList = header->nextFree;

	if(header->prevFree)
		header->prevFree->nextFree = header->nextFree;

	if(header->nextFree)
		header->nextFree->prevFree = header->prevFree;
}

static void freelist_add(Heap* heap, AllocationHeader* header)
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

static inline void merge_consecutive_free_headers(Heap* heap, AllocationHeader* header)
{
	for(AllocationHeader* next = header->next; next && !next->isAllocated; next = next->next)
	{
		freelist_remove(heap, next);
		header->size += ALLOCATION_HEADER_SIZE + next->size;
		header->next = next->next;
	}
}

static void header_split(Heap* heap, AllocationHeader* header, usize usedSize)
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

	freelist_add(heap, newHeader);

	header->size = newHeaderOffset;
	header->next = newHeader;
}

/*
 * Memory interface
 */

#define WORD uptr
STATIC_ASSERT(sizeof(WORD) <= 8, MemWordSize);
STATIC_ASSERT(IS_POW2(sizeof(WORD)), MemWordSizePow2);

void* CALL mem_copy_impl(void* restrict dest, const void* restrict src, usize size)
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

void* CALL mem_move_impl(void* dest, const void* src, usize size)
{
	if(dest == src || size == 0)
		return dest;

	if((const u8*)src > (u8*)dest || (u8*)dest >= (const u8*)src + size)
	{
		mem_copy(dest, src, size);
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

void* CALL mem_fill_impl(void* dest, usize size, u8 fill)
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

Arena CALL make_arena(void* mem, usize size)
{
	ASSERT(mem || size == 0);
	Arena arena;
	arena.mem = mem;
	arena.size = size;
	arena.used = 0;
	return arena;
}

void* CALL arena_push(Arena* arena, usize size)
{
	if(arena->size - arena->used < size)
		return NULL;

	void* result = (u8*)arena->mem + arena->used;
	arena->used += size;

	return result;
}

void* CALL arena_push_aligned(Arena* arena, usize size, usize alignment)
{
	ASSERT(IS_POW2(alignment));
	u8* ptr = (u8*)arena->mem + arena->used;
	usize alignmentOffset = ALIGN_POW2_UP((uptr)ptr, (uptr)alignment) - (uptr)ptr;
	size += alignmentOffset;

	if(arena->size - arena->used < size)
		return NULL;

	void* result = (u8*)arena->mem + arena->used + alignmentOffset;
	arena->used += size;
	ASSERT(((uptr)result & ((uptr)alignment - 1)) == 0);

	return result;
}

void* CALL arena_push_zeroed(Arena* arena, usize size)
{
	void* result = arena_push(arena, size);

	if(result)
		mem_zero(result, size);

	return result;
}

void* CALL arena_push_aligned_zeroed(Arena* arena, usize size, usize alignment)
{
	void* result = arena_push_aligned(arena, size, alignment);

	if(result)
		mem_zero(result, size);

	return result;
}

void CALL arena_pop(Arena* arena, usize size)
{
	arena->used -= size;
}

Str CALL arena_push_str(Arena* arena, Str str)
{
	u8* buffer = (u8*)arena_push(arena, str.len);
	Str result;

	if(buffer)
	{
		mem_copy(buffer, str.data, str.len);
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

void CALL arena_temp_begin(ArenaTemp* tempMem, Arena* arena)
{
	tempMem->arena = arena;
	tempMem->used = arena->used;
}

void CALL arena_temp_end(ArenaTemp* tempMem)
{
	if(!tempMem->arena)
		return;

	tempMem->arena->used = tempMem->used;
}

void CALL arena_temp_keep(ArenaTemp* tempMem)
{
	tempMem->arena = NULL;
	tempMem->used = 0;
}

void CALL heap_init(Heap* heap, Arena* arena, usize initialSize, u32 flags)
{
	ASSERT(initialSize > ALLOCATION_HEADER_SIZE);

	AllocationHeader* header = arena_push_aligned(arena, initialSize, MAX_ALIGN);

	heap->arena = arena;
	heap->freeList = header;
	heap->freeList->size = initialSize - ALLOCATION_HEADER_SIZE;
	heap->last = heap->freeList;
	heap->flags = flags;
}

void CALL heap_init_static(Heap* heap, void* mem, usize size, u32 flags)
{
	ASSERT(size > ALLOCATION_HEADER_SIZE);

	heap->arena = NULL;
	heap->freeList = mem;
	heap->freeList->size = size - ALLOCATION_HEADER_SIZE;
	heap->last = heap->freeList;
	heap->flags = flags;
}

void* CALL heap_alloc(Heap* heap, usize size)
{
	ASSERT(size > 0);

	AllocationHeader* header = NULL;

	for(AllocationHeader* tmp = heap->freeList; tmp; tmp = tmp->nextFree)
	{
		merge_consecutive_free_headers(heap, tmp);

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

		header = arena_push_aligned(heap->arena, ALLOCATION_HEADER_SIZE + MAX(size, MIN_ALLOCATION_SIZE), MAX_ALIGN);

		if(!header)
			return NULL;
	}

	header->isAllocated = true;

	freelist_remove(heap, header);
	header_split(heap, header, size);

	return POINTER_FROM_HEADER(header);
}

void* CALL heap_realloc(Heap* heap, void* ptr, usize newSize)
{
	if(!ptr)
		return heap_alloc(heap, newSize);

	if(newSize == 0)
	{
		heap_free(heap, ptr);

		return NULL;
	}

	AllocationHeader* header = HEADER_FROM_POINTER(ptr);

	ASSERT(header->isAllocated);

	if(newSize > header->size)
	{
		if(header->next && !header->next->isAllocated && header->size + header->next->size + ALLOCATION_HEADER_SIZE >= newSize){ // Merge header with next free one
			freelist_remove(heap, header->next);

			header->size += header->next->size + ALLOCATION_HEADER_SIZE;
			header->next = header->next->next;

			header_split(heap, header, newSize);
		}
		else{ // Allocate new block and copy bytes over
			void* tmp = heap_alloc(heap, newSize);

			if(tmp)
				mem_copy(tmp, ptr, header->size);

			heap_free(heap, ptr);
			ptr = tmp;
		}
	}
	else if((heap->flags & Heap_NoShrink) == 0){ // Shrink existing allocation
		header_split(heap, header, newSize);
	}

	return ptr;
}


void* CALL heap_alloc_zeroed(Heap* heap, usize size)
{
	void* result = heap_alloc(heap, size);

	if(result)
		mem_zero(result, size);

	return result;
}

void* CALL heap_realloc_zeroed(Heap* heap, void* ptr, usize newSize)
{
	if(!ptr)
		return heap_alloc_zeroed(heap, newSize);

	usize oldSize = HEADER_FROM_POINTER(ptr)->size;
	void* result = heap_realloc(heap, ptr, newSize);

	if(result && newSize > oldSize)
		mem_zero((u8*)result + oldSize, newSize - oldSize);

	return result;
}

void CALL heap_free(Heap* heap, void* ptr)
{
	if(!ptr)
		return;

	AllocationHeader* header = HEADER_FROM_POINTER(ptr);

	ASSERT(header->isAllocated);

	header->isAllocated = false;

	freelist_add(heap, header);
	merge_consecutive_free_headers(heap, header);
}

void* CALL heap_alloc_max(Heap* heap, usize* size)
{
	AllocationHeader* max = heap->freeList;
	void* result = NULL;

	for(AllocationHeader* tmp = heap->freeList; tmp; tmp = tmp->nextFree)
	{
		merge_consecutive_free_headers(heap, tmp);

		if(tmp->size > max->size)
			max = tmp;
	}

	if(max)
	{
		if(size)
			*size = max->size;

		freelist_remove(heap, max);

		max->isAllocated = true;
		result = POINTER_FROM_HEADER(max);
	}

	return result;
}

Str CALL heap_alloc_str(Heap* heap, Str str)
{
	Str result = {0};

	if(str.len > 0)
	{
		u8* data = (u8*)heap_alloc(heap, str.len);

		if(data)
		{
			mem_copy(data, str.data, str.len);
			result.data = data;
			result.len = str.len;
		}
	}

	return result;
}
