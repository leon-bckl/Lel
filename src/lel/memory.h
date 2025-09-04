#ifndef LEL_MEMORY_INCLUDED
#define LEL_MEMORY_INCLUDED

#include "global.h"

BEGIN_API

#if COMPILER_MSVC
	/* Need to declare memset, memcpy and memmove to get rid of warning C4164: intrinsic function not declared */
	void* CDECL memset(void* Dest, int Fill, usize Size);
	void* CDECL memcpy(void* Dest, const void* Src, usize Size);
	void* CDECL memmove(void* Dest, const void* Src, usize Size);
	#pragma intrinsic(memset,memcpy,memmove)

	#ifndef MemoryCopy
		#define MemoryCopy(dest, src, size) memcpy(dest, src, size)
	#endif
	#ifndef MemoryMove
		#define MemoryMove(dest, src, size) memmove(dest, src, size)
	#endif
	#ifndef MemoryZero
		#define MemoryZero(dest, size) memset(dest, 0, size)
	#endif
	#ifndef MemoryFill
		#define MemoryFill(dest, size, fill) memset(dest, fill, size)
	#endif
#endif

/* Copy, move, zero and fill memory */

#ifndef MemoryCopy
#define MemoryCopy MemoryCopyImpl
#endif
void* CALL MemoryCopyImpl(void* restrict Dest, const void* restrict Src, usize Size);

#ifndef MemoryMove
#define MemoryMove MemoryMoveImpl
#endif
void* CALL MemoryMoveImpl(void* Dest, const void* Src, usize Size);

#ifndef MemoryFill
#define MemoryFill MemoryFillImpl
#endif
void* CALL MemoryFillImpl(void* Dest, usize Size, u8 Fill);

#ifndef MemoryZero
#define MemoryZero MemoryZeroImpl
#endif
INLINE void* MemoryZeroImpl(void* Dest, usize Size)
{
	return MemoryFill(Dest, Size, 0);
}

/* Arena */

struct memory_arena{
	void* Memory;
	usize Size;
	usize Used;
};

INLINE struct memory_arena MakeArena(void* Mem, usize Size)
{
	ASSERT(Mem || Size == 0);
	struct memory_arena Arena;
	Arena.Memory = Mem;
	Arena.Size = Size;
	Arena.Used = 0;
	return Arena;
}

INLINE void* ArenaPush(struct memory_arena* Arena, usize Size)
{
	if(Arena->Size - Arena->Used < Size)
		return NULL;

	void* Result = (u8*)Arena->Memory + Arena->Used;
	Arena->Used += Size;

	return Result;
}

INLINE void* ArenaPushAligned(struct memory_arena* Arena, usize Size, usize Alignment)
{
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

INLINE void* ArenaPushZeroed(struct memory_arena* Arena, usize Size)
{
	void* Result = ArenaPush(Arena, Size);

	if(Result)
		MemoryZero(Result, Size);

	return Result;
}

INLINE void* ArenaPushAlignedZeroed(struct memory_arena* Arena, usize Size, usize Alignment)
{
	void* Result = ArenaPushAligned(Arena, Size, Alignment);

	if(Result)
		MemoryZero(Result, Size);

	return Result;
}

INLINE void ArenaPop(struct memory_arena* Arena, usize Size)
{
	Arena->Used -= Size;
}

INLINE struct string ArenaPushString(struct memory_arena* Arena, struct string Str)
{
	u8* Buffer = (u8*)ArenaPush(Arena, Str.Length);
	struct string Result;

	if(Buffer)
	{
		MemoryCopy(Buffer, Str.Data, Str.Length);
		Result.Data = Buffer;
		Result.Length = Str.Length;
	}
	else
	{
		Result.Data = NULL;
		Result.Length = 0;
	}

	return Result;
}

#define PUSH_TYPE(arena, type)                (type*)ArenaPushAligned((arena), sizeof(type), ALIGNOF(type))
#define PUSH_TYPE_ZEROED(arena, type)         (type*)ArenaPushAlignedZeroed((arena), sizeof(type), ALIGNOF(type))
#define PUSH_ARRAY(arena, type, count)        (type*)ArenaPushAligned((arena), (count) * sizeof(type), ALIGNOF(type))
#define PUSH_ARRAY_ZEROED(arena, type, count) (type*)ArenaPushAligned((arena), (count) * sizeof(type), ALIGNOF(type))

/* Temporary memory */

struct arena_temp{
	struct memory_arena* Arena;
	usize                Used;
};

INLINE void ArenaBeginTemp(struct arena_temp* TempMem, struct memory_arena* Arena)
{
	TempMem->Arena = Arena;
	TempMem->Used = Arena->Used;
}

INLINE void ArenaEndTemp(struct arena_temp* TempMem)
{
	if(!TempMem->Arena)
		return;

	TempMem->Arena->Used = TempMem->Used;
}

INLINE void ArenaKeepTemp(struct arena_temp* TempMem)
{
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

API void          CALL MemoryHeapInit(struct memory_heap* Heap, struct memory_arena* Arena, usize InitialSize, u32 Flags);
API void          CALL MemoryHeapInitStatic(struct memory_heap* Heap, void* Memory, usize Size, u32 Flags);
API void*         CALL MemoryHeapAllocate(struct memory_heap* Heap, usize Size);
API void*         CALL MemoryHeapRealloc(struct memory_heap* Heap, void* Ptr, usize NewSize);
API void*         CALL MemoryHeapAllocateZeroed(struct memory_heap* Heap, usize Size);
API void*         CALL MemoryHeapReallocZeroed(struct memory_heap* Heap, void* Ptr, usize NewSize);
API void          CALL MemoryHeapFree(struct memory_heap*, void* Ptr);
API void*         CALL MemoryHeapAllocateMax(struct memory_heap* Heap, usize* Size);
API struct string CALL MemoryHeapAllocateString(struct memory_heap* Heap, struct string Str);

END_API

#endif /* LEL_MEMORY_INCLUDED */
