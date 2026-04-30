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
void* CALL MemoryCopyImpl(void* restrict dest, const void* restrict src, usize size);

#ifndef MemoryMove
#define MemoryMove MemoryMoveImpl
#endif
void* CALL MemoryMoveImpl(void* dest, const void* src, usize size);

#ifndef MemoryFill
#define MemoryFill MemoryFillImpl
#endif
void* CALL MemoryFillImpl(void* dest, usize size, u8 fill);

#ifndef MemoryZero
#define MemoryZero MemoryZeroImpl
#endif
#define MemoryZeroImpl(dest, size) (MemoryFill(dest, size, 0))

/* Arena */

typedef struct Arena{
	void* memory;
	usize size;
	usize used;
} Arena;

API Arena  CALL MakeArena(void* mem, usize size);
API void*  CALL ArenaPush(Arena* arena, usize size);
API void*  CALL ArenaPushAligned(Arena* arena, usize size, usize alignment);
API void*  CALL ArenaPushZeroed(Arena* arena, usize size);
API void*  CALL ArenaPushAlignedZeroed(Arena* arena, usize size, usize alignment);
void       CALL ArenaPop(Arena* arena, usize size);
String     CALL ArenaPushString(Arena* arena, String str);

#define PUSH_TYPE(arena, type)                (type*)ArenaPushAligned((arena), sizeof(type), ALIGNOF(type))
#define PUSH_TYPE_ZEROED(arena, type)         (type*)ArenaPushAlignedZeroed((arena), sizeof(type), ALIGNOF(type))
#define PUSH_ARRAY(arena, type, count)        (type*)ArenaPushAligned((arena), (count) * sizeof(type), ALIGNOF(type))
#define PUSH_ARRAY_ZEROED(arena, type, count) (type*)ArenaPushAligned((arena), (count) * sizeof(type), ALIGNOF(type))

/* Temporary memory */

typedef struct ArenaTemp{
	Arena* arena;
	usize  used;
} ArenaTemp;

API void CALL ArenaBeginTemp(ArenaTemp* tempMem, Arena* arena);
API void CALL ArenaEndTemp(ArenaTemp* tempMem);
API void CALL ArenaKeepTemp(ArenaTemp* tempMem);

/* Heap Allocator */

enum{
	Heap_NoShrink      = BIT(0), /* Realloc will not shrink allocations */
	Heap_DynamicExpand = BIT(1)  /* A new block is allocated if the current one is exhausted */
};

typedef struct AllocationHeader AllocationHeader;

typedef struct Heap{
	Arena*            arena;
	AllocationHeader* freeList;
	AllocationHeader* last;
	u32               flags;
} Heap;

API void   CALL HeapInit(Heap* heap, Arena* arena, usize initialSize, u32 flags);
API void   CALL HeapInitStatic(Heap* heap, void* memory, usize size, u32 flags);
API void*  CALL HeapAllocate(Heap* heap, usize size);
API void*  CALL HeapRealloc(Heap* heap, void* ptr, usize newSize);
API void*  CALL HeapAllocateZeroed(Heap* heap, usize size);
API void*  CALL HeapReallocZeroed(Heap* heap, void* ptr, usize newSize);
API void   CALL HeapFree(Heap*, void* ptr);
API void*  CALL HeapAllocateMax(Heap* heap, usize* size);
API String CALL HeapAllocateString(Heap* heap, String str);

END_API

#endif /* LEL_MEMORY_H */
