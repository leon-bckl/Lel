#ifndef LEL_MEM_H
#define LEL_MEM_H

#include "global.h"

BEGIN_API

#ifdef COMPILER_MSVC
	#ifndef mem_copy
		#define mem_copy(dest, src, size) memcpy(dest, src, size)
	#endif
	#ifndef mem_move
		#define mem_move(dest, src, size) memmove(dest, src, size)
	#endif
	#ifndef mem_zero
		#define mem_zero(dest, size) memset(dest, 0, size)
	#endif
	#ifndef mem_fill
		#define mem_fill(dest, size, fill) memset(dest, fill, size)
	#endif
#endif

/* Copy, move, zero and fill memory */

#ifndef mem_copy
#define mem_copy mem_copy_impl
#endif
void* CALL mem_copy_impl(void* restrict dest, const void* restrict src, usize size);

#ifndef mem_move
#define mem_move mem_move_impl
#endif
void* CALL mem_move_impl(void* dest, const void* src, usize size);

#ifndef mem_fill
#define mem_fill mem_fill_impl
#endif
void* CALL mem_fill_impl(void* dest, usize size, u8 fill);

#ifndef mem_zero
#define mem_zero mem_zero_impl
#endif
#define mem_zero_impl(dest, size) (mem_fill(dest, size, 0))

/* Arena */

typedef struct Arena{
	void* mem;
	usize size;
	usize used;
} Arena;

API Arena  CALL make_arena(void* mem, usize size);
API void*  CALL arena_push(Arena* arena, usize size);
API void*  CALL arena_push_aligned(Arena* arena, usize size, usize alignment);
API void*  CALL arena_push_zeroed(Arena* arena, usize size);
API void*  CALL arena_push_aligned_zeroed(Arena* arena, usize size, usize alignment);
void       CALL arena_pop(Arena* arena, usize size);
Str        CALL arena_push_str(Arena* arena, Str str);

#define ARENA_PUSH_TYPE(arena, type)                (type*)arena_push_aligned((arena), sizeof(type), ALIGNOF(type))
#define ARENA_PUSH_TYPE_ZEROED(arena, type)         (type*)arena_push_aligned_zeroed((arena), sizeof(type), ALIGNOF(type))
#define ARENA_PUSH_ARRAY(arena, type, count)        (type*)arena_push_aligned((arena), (count) * sizeof(type), ALIGNOF(type))
#define ARENA_PUSH_ARRAY_ZEROED(arena, type, count) (type*)arena_push_aligned_zeroed((arena), (count) * sizeof(type), ALIGNOF(type))

/* Temporary memory */

typedef struct ArenaTemp{
	Arena* arena;
	usize  used;
} ArenaTemp;

API void CALL arena_temp_begin(ArenaTemp* tempMem, Arena* arena);
API void CALL arena_temp_end(ArenaTemp* tempMem);
API void CALL arena_temp_keep(ArenaTemp* tempMem);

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

API void   CALL heap_init(Heap* heap, Arena* arena, usize initialSize, u32 flags);
API void   CALL heap_init_static(Heap* heap, void* mem, usize size, u32 flags);
API void*  CALL heap_alloc(Heap* heap, usize size);
API void*  CALL heap_realloc(Heap* heap, void* ptr, usize newSize);
API void*  CALL heap_alloc_zeroed(Heap* heap, usize size);
API void*  CALL heap_realloc_zeroed(Heap* heap, void* ptr, usize newSize);
API void   CALL heap_free(Heap* heap, void* ptr);
API void*  CALL heap_alloc_max(Heap* heap, usize* size);
API Str    CALL heap_alloc_str(Heap* heap, Str str);

END_API

#endif /* LEL_MEM_H */
