#ifndef LEL_MEMORY_INCLUDED
#define LEL_MEMORY_INCLUDED

#include "global.h"

BEGIN_API

struct platform_interface;

/* Allocator */

#define ALLOCATE_MEMORY_FUNC(name) void* CALL name(usize Size, void* UserData)
typedef ALLOCATE_MEMORY_FUNC(allocate_memory_func);

#define FREE_MEMORY_FUNC(name) void CALL name(void* Ptr, void* UserData)
typedef FREE_MEMORY_FUNC(free_memory_func);

struct memory_allocator{
	void*                 UserData;
	allocate_memory_func* Alloc;
	free_memory_func*     Free;
};

/* Arena */

struct memory_arena_block{
	struct memory_arena_block* Prev;
	void*                      Memory;
	usize                      Size;      /* Total size of the memory block */
	usize                      Committed; /* Size of actually usable memory */
	usize                      Used;      /* Amount of memory that is currently used */
};

ENUM(arena_type, u32){
	Arena_Static,       /* Fixed size memory block that does not grow */
	Arena_Dynamic,      /* A new memory block will be allocated if the current one is not enough for an allocation */
	Arena_DynamicCommit /* A Fixed size memory block is reserved and parts of it are committed as needed */
};

struct memory_arena{
	const struct platform_interface* Platform;     /* Platform memory allocation for dynamic arenas */
	struct memory_arena_block        Block;        /* Initial block. Not stored within allocated memory */
	struct memory_arena_block*       CurrentBlock; /* Current allocated block. NULL if no blocks were allocated past the initial one */
	enum_arena_type                  Type;         /* Type determines how the arena manages it's memory */
};

API void          CALL InitializeStaticArena(struct memory_arena* Arena, void* Mem, usize Size);
API b32           CALL InitializeDynamicArena(struct memory_arena* Arena, usize InitialBlockSize, const struct platform_interface* Platform);
API b32           CALL InitializeDynamicCommitArena(struct memory_arena* Arena, usize TotalSize, const struct platform_interface* Platform);
API b32           CALL ExpandArena(struct memory_arena* Arena, usize Size, u32 Alignment);
API void          CALL FreeArena(struct memory_arena* Arena);
API void*         CALL PushMemory(struct memory_arena* Arena, usize Size);
API void*         CALL PushMemoryAligned(struct memory_arena* Arena, usize Size, u32 Alignment);
API void*         CALL PushMemoryZeroed(struct memory_arena* Arena, usize Size);
API void*         CALL PushMemoryAlignedZeroed(struct memory_arena* Arena, usize Size, u32 Alignment);
API void          CALL PopMemory(struct memory_arena* Arena, usize Size);
API struct string CALL PushString(struct memory_arena* Arena, struct string Str);
#ifndef NO_CRT
struct string VARARGS_CALL PushStringf(struct memory_arena* Arena, const char* Fmt, ...);
#endif

#define PUSH_TYPE(arena, type)                (type*)PushMemoryAligned((arena), sizeof(type), ALIGNOF(type))
#define PUSH_TYPE_ZEROED(arena, type)         (type*)PushMemoryAlignedZeroed((arena), sizeof(type), ALIGNOF(type))
#define PUSH_ARRAY(arena, type, count)        (type*)PushMemoryAligned((arena), (count) * sizeof(type), ALIGNOF(type))
#define PUSH_ARRAY_ZEROED(arena, type, count) (type*)PushMemoryAligned((arena), (count) * sizeof(type), ALIGNOF(type))

/* Temporary memory */

struct temporary_memory{
	struct memory_arena* Arena;
	struct memory_arena_block* Block;
	usize                Used;
};

API void CALL BeginTemporaryMemory(struct temporary_memory* TempMem, struct memory_arena* Arena);
API void CALL EndTemporaryMemory(struct temporary_memory* TempMem);
API void CALL KeepTemporaryMemory(struct temporary_memory* TempMem);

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
