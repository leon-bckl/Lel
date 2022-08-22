#ifndef LEL_MEMORY_INCLUDED
#define LEL_MEMORY_INCLUDED

#include "global.h"

BEGIN_API

struct platform_interface;

/* Arena */

struct memory_block{
	struct memory_block* Prev;
	void*                Memory;
	usize                Size;      /* Total size of the memory block */
	usize                Committed; /* Size of actually usable memory */
	usize                Used;      /* Amount of memory that is currently used */
};

ENUM(arena_type, u32){
	Arena_Static,       /* Fixed size memory block that does not grow */
	Arena_Dynamic,      /* A new memory block will be allocated if the current one is not enough for an allocation */
	Arena_DynamicCommit /* A Fixed size memory block is reserved and parts of it are committed as needed */
};

struct memory_arena{
	struct platform_interface* Platform;     /* Platform memory allocation for dynamic arenas */
	struct memory_block        Block;        /* Initial block. Not stored within allocated memory */
	struct memory_block*       CurrentBlock; /* Current allocated block. NULL if no blocks were allocated past the initial one */
	enum_arena_type            Type;         /* Type determines how the arena manages it's memory */
};

API void          CALL InitializeStaticArena(struct memory_arena* Arena, void* Mem, usize Size);
API void          CALL InitializeDynamicArena(struct memory_arena* Arena, usize InitialBlockSize, struct platform_interface* Platform);
API void          CALL InitializeDynamicCommitArena(struct memory_arena* Arena, usize TotalSize, struct platform_interface* Platform);
API b32           CALL ExpandArena(struct memory_arena* Arena, usize Size, u32 Alignment);
API void          CALL FreeArena(struct memory_arena* Arena);
API void*         CALL PushBytes(struct memory_arena* Arena, usize Count);
API void*         CALL PushBytesAligned(struct memory_arena* Arena, usize Count, u32 Alignment);
API void*         CALL PushBytesZeroed(struct memory_arena* Arena, usize Count);
API void*         CALL PushBytesZeroedAligned(struct memory_arena* Arena, usize Count, u32 Alignment);
API struct string CALL PushString(struct memory_arena* Arena, struct string Str);
#ifndef NO_CRT
struct string VARARGS_CALL PushStringf(struct memory_arena* Arena, const char* Fmt, ...);
#endif

#define PUSH_TYPE(arena, type)                (type*)PushBytesAligned((arena), sizeof(type), ALIGNOF(type))
#define PUSH_TYPE_ZEROED(arena, type)         (type*)PushBytesZeroedAligned((arena), sizeof(type), ALIGNOF(type))
#define PUSH_ARRAY(arena, type, count)        (type*)PushBytesAligned((arena), (count) * sizeof(type), ALIGNOF(type))
#define PUSH_ARRAY_ZEROED(arena, type, count) (type*)PushBytesAlignedZeroed((arena), (count) * sizeof(type), ALIGNOF(type))

API void CALL PopBytes(struct memory_arena* Arena, usize Count);

/* Temporary memory */

struct temporary_memory{
	struct memory_arena* Arena;
	struct memory_block* Block;
	usize                Used;
};

API void CALL BeginTemporaryMemory(struct temporary_memory* TempMem, struct memory_arena* Arena);
API void CALL EndTemporaryMemory(struct temporary_memory* TempMem);
API void CALL KeepTemporaryMemory(struct temporary_memory* TempMem);

/* Heap Allocator */

enum{
	Heap_NoShrink      = BIT(0), /* Realloc will not shrink allocations */
	Heap_DynamicExpand = BIT(1), /* A new block is allocated if the current one is exhausted */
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

/* Helper functions */

#ifndef CopyMemory
INLINE void CopyMemory(void* Dest, const void* Src, usize Size){
	const u8* SrcByte = (u8*)Src;
	u8* DestByte = (u8*)Dest;

	while(Size){
		*DestByte = *SrcByte;
		++DestByte;
		++SrcByte;
		--Size;
	}
}
#endif

#ifndef MoveMemory
INLINE void MoveMemory(void* Dest, const void* Src, usize Size){
	if(Dest == Src || Size == 0)
		return;

	if((u8*)Dest >= (u8*)Src + Size || Dest > Src){
		CopyMemory(Dest, Src, Size);
	}else{
		while(Size){
			--Size;
			((u8*)Dest)[Size] = ((u8*)Src)[Size];
		}
	}
}
#endif

#ifndef ZeroMemory
INLINE void ZeroMemory(void* Dest, usize Size){
	u8* DestByte = (u8*)Dest;

	while(Size){
		*DestByte = 0;
		++DestByte;
		--Size;
	}
}
#endif

#ifndef FillMemory
INLINE void FillMemory(void* Dest, usize Size, u8 Fill){
	u8* DestByte = (u8*)Dest;

	while(Size){
		*DestByte = Fill;
		++DestByte;
		--Size;
	}
}
#endif

INLINE struct string HeapAllocateString(struct memory_heap* Heap, struct string Str){
	struct string Result = {0};

	if(Str.Length > 0){
		u8* Data = (u8*)AllocateHeapMemory(Heap, Str.Length);

		if(Data){
			CopyMemory(Data, Str.Data, Str.Length);
			Result.Data = Data;
			Result.Length = Str.Length;
		}
	}

	return Result;
}

END_API

#endif /* LEL_MEMORY_INCLUDED */
