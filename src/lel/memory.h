#ifndef LEL_MEMORY_INCLUDED
#define LEL_MEMORY_INCLUDED

#include "global.h"

BEGIN_API

/* Arena */

struct memory_arena{
	void* Memory;
	usize Size;
	usize Used;
};

INLINE void CALL InitializeArena(struct memory_arena* Arena, void* Mem, usize Size){
	ASSERT(Mem || Size == 0);
	Arena->Memory = Mem;
	Arena->Size = Size;
	Arena->Used = 0;
}

INLINE void* CALL PushMemory(struct memory_arena* Arena, usize Size){
	if(Arena->Size - Arena->Used < Size)
		return NULL;

	void* Result = (u8*)Arena->Memory + Arena->Used;
	Arena->Used += Size;

	return Result;
}

INLINE void* CALL PushMemoryAligned(struct memory_arena* Arena, usize Size, usize Alignment){
	ASSERT(IS_POW2(Alignment));
	u8* Ptr = (u8*)Arena->Memory + Arena->Used;
	usize AlignmentOffset = ALIGN_POW2_UP((uptr)Ptr, (uptr)Alignment) - (uptr)Ptr;
	Size += AlignmentOffset;

	if(Arena->Size - Arena->Used < Size)
		return NULL;

	void* Result = (u8*)Arena->Memory + Arena->Used + AlignmentOffset;
	Arena->Used += Size;
	ASSERT(((uptr)Result & ((uptr)Alignment - 1)) == 0);

	return Result;
}

INLINE void* CALL PushMemoryZeroed(struct memory_arena* Arena, usize Size){
	void* Result = PushMemory(Arena, Size);

	if(Result)
		ZeroMemory(Result, Size);

	return Result;
}

INLINE void* CALL PushMemoryAlignedZeroed(struct memory_arena* Arena, usize Size, usize Alignment){
	void* Result = PushMemoryAligned(Arena, Size, Alignment);

	if(Result)
		ZeroMemory(Result, Size);

	return Result;
}

INLINE void CALL PopMemory(struct memory_arena* Arena, usize Size){
	Arena->Used -= Size;
}

INLINE struct string CALL PushString(struct memory_arena* Arena, struct string Str){
	u8* Buffer = (u8*)PushMemory(Arena, Str.Length);
	struct string Result;

	if(Buffer){
		CopyMemory(Buffer, Str.Data, Str.Length);
		Result.Data = Buffer;
		Result.Length = Str.Length;
	}else{
		Result.Data = NULL;
		Result.Length = 0;
	}

	return Result;
}

#define PUSH_TYPE(arena, type)                (type*)PushMemoryAligned((arena), sizeof(type), ALIGNOF(type))
#define PUSH_TYPE_ZEROED(arena, type)         (type*)PushMemoryAlignedZeroed((arena), sizeof(type), ALIGNOF(type))
#define PUSH_ARRAY(arena, type, count)        (type*)PushMemoryAligned((arena), (count) * sizeof(type), ALIGNOF(type))
#define PUSH_ARRAY_ZEROED(arena, type, count) (type*)PushMemoryAligned((arena), (count) * sizeof(type), ALIGNOF(type))

/* Temporary memory */

struct temporary_memory{
	struct memory_arena* Arena;
	usize                Used;
};

INLINE void CALL BeginTemporaryMemory(struct temporary_memory* TempMem, struct memory_arena* Arena){
	TempMem->Arena = Arena;
	TempMem->Used = Arena->Used;
}

INLINE void CALL EndTemporaryMemory(struct temporary_memory* TempMem){
	if(!TempMem->Arena)
		return;

	TempMem->Arena->Used = TempMem->Used;
}

INLINE void CALL KeepTemporaryMemory(struct temporary_memory* TempMem){
	TempMem->Arena = NULL;
	TempMem->Used = 0;
}

/* Heap Allocator */

enum{
	Heap_NoShrink      = BIT(0), /* Realloc will not shrink allocations */
	Heap_DynamicExpand = BIT(1)  /* A new block is allocated if the current one is exhausted */
};

struct memory_heap{
	struct memory_arena*      Arena;
	struct allocation_header* FreeList;
	struct allocation_header* Last;
	u32                       Flags;
};

API void  CALL InitializeHeap(struct memory_heap* Heap, struct memory_arena* Arena, usize InitialSize, u32 Flags);
API void  CALL InitializeStaticHeap(struct memory_heap* Heap, void* Memory, usize Size, u32 Flags);
API void* CALL AllocateHeapMemory(struct memory_heap* Heap, usize Size);
API void* CALL ReallocateHeapMemory(struct memory_heap* Heap, void* Ptr, usize NewSize);
API void* CALL AllocateZeroedHeapMemory(struct memory_heap* Heap, usize Size);
API void* CALL ReallocateZeroedHeapMemory(struct memory_heap* Heap, void* Ptr, usize NewSize);
API void  CALL FreeHeapMemory(struct memory_heap*, void* Ptr);
API void* CALL AllocateMaxHeapMemory(struct memory_heap* Heap, usize* Size);
API struct string CALL HeapAllocateString(struct memory_heap* Heap, struct string Str);

END_API

#endif /* LEL_MEMORY_INCLUDED */
