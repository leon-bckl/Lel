#ifndef LEL_MEMORY_H
#define LEL_MEMORY_H

#include "global.h"

BEGIN_API

#if COMPILER_MSVC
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
#define MemoryZeroImpl(dest, size) (MemoryFill(dest, size, 0))

/* Arena */

struct memory_arena{
	void* Memory;
	usize Size;
	usize Used;
};

API struct memory_arena CALL MakeArena(void* Mem, usize Size);
API void*               CALL ArenaPush(struct memory_arena* Arena, usize Size);
API void*               CALL ArenaPushAligned(struct memory_arena* Arena, usize Size, usize Alignment);
API void*               CALL ArenaPushZeroed(struct memory_arena* Arena, usize Size);
API void*               CALL ArenaPushAlignedZeroed(struct memory_arena* Arena, usize Size, usize Alignment);
void                    CALL ArenaPop(struct memory_arena* Arena, usize Size);
struct string           CALL ArenaPushString(struct memory_arena* Arena, struct string Str);

#define PUSH_TYPE(arena, type)                (type*)ArenaPushAligned((arena), sizeof(type), ALIGNOF(type))
#define PUSH_TYPE_ZEROED(arena, type)         (type*)ArenaPushAlignedZeroed((arena), sizeof(type), ALIGNOF(type))
#define PUSH_ARRAY(arena, type, count)        (type*)ArenaPushAligned((arena), (count) * sizeof(type), ALIGNOF(type))
#define PUSH_ARRAY_ZEROED(arena, type, count) (type*)ArenaPushAligned((arena), (count) * sizeof(type), ALIGNOF(type))

/* Temporary memory */

struct arena_temp{
	struct memory_arena* Arena;
	usize                Used;
};

API void CALL ArenaBeginTemp(struct arena_temp* TempMem, struct memory_arena* Arena);
API void CALL ArenaEndTemp(struct arena_temp* TempMem);
API void CALL ArenaKeepTemp(struct arena_temp* TempMem);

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

#endif /* LEL_MEMORY_H */
