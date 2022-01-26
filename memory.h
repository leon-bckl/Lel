#ifndef LEL_MEMORY_INCLUDED
#define LEL_MEMORY_INCLUDED

#include "global.h"

BEGIN_API

struct platform_interface;

// Arena

struct memory_block{
	struct memory_block* Prev;
	void*                Memory;
	mem_size             Size;      // Total size of the memory block
	mem_size             Committed; // Size of actually usable memory
	mem_size             Used;      // Amount of memory that is currently used
};

ENUM(arena_type, u32){
	Arena_Static,       // Fixed size memory block that does not grow
	Arena_Dynamic,      // A new memory block will be allocated if the current one is not enough for an allocation
	Arena_DynamicCommit // A Fixed size memory block is reserved and parts of it are committed as needed
};

struct memory_arena{
	const struct platform_interface* Platform;
	struct memory_block              Block;        // Initial block. Not stored within allocated memory
	struct memory_block*             CurrentBlock; // Current allocated block. NULL if no blocks were allocated past the initial one
	arena_type                       Type;         // Type determines how the arena manages it's memory
};

INLINE struct memory_block* GetArenaCurrentBlock(struct memory_arena* Arena){
	return Arena->CurrentBlock ? Arena->CurrentBlock : &Arena->Block;
}

void          InitializeStaticArena(struct memory_arena* Arena, void* Mem, mem_size Size);
void          InitializeDynamicArena(struct memory_arena* Arena, mem_size InitialBlockSize, const struct platform_interface* Platform);
void          InitializeDynamicCommitArena(struct memory_arena* Arena, mem_size TotalSize, const struct platform_interface* Platform);
b8            ExpandArena(struct memory_arena* Arena, mem_size Size, u32 Alignment);
void          FreeArena(struct memory_arena* Arena);
struct string PushString(struct memory_arena* Arena, struct string Str);
#ifndef NO_CRT
struct string PushStringf(struct memory_arena* Arena, const char* Fmt, ...);
#endif

INLINE void* PushBytes(struct memory_arena* Arena, mem_size Size){
	struct memory_block* Block = GetArenaCurrentBlock(Arena);

	if(Block->Committed - Block->Used < Size){
		if(!ExpandArena(Arena, Size, 1))
			return NULL;

		Block = GetArenaCurrentBlock(Arena);
	}

	void* Result = (u8*)Block->Memory + Block->Used;

	Block->Used += Size;

	return Result;
}

INLINE void* PushBytesAligned(struct memory_arena* Arena, mem_size Size, u32 Alignment){
	ASSERT(IS_POW2(Alignment));

	struct memory_block* Block = GetArenaCurrentBlock(Arena);
	b8* Ptr = (u8*)Block->Memory + Block->Used;
	mem_size AlignmentOffset = ALIGN_POW2((uint_ptr)Ptr, (uint_ptr)Alignment) - (uint_ptr)Ptr;

	Size += AlignmentOffset;

	if(Block->Committed - Block->Used < Size){
		if(!ExpandArena(Arena, Size, Alignment))
			return NULL;

		Block = GetArenaCurrentBlock(Arena);
		Ptr = (u8*)Block->Memory + Block->Used;
		AlignmentOffset = ALIGN_POW2((uint_ptr)Ptr, (uint_ptr)Alignment) - (uint_ptr)Ptr;
	}

	void* Result = (u8*)Block->Memory + Block->Used + AlignmentOffset;

	Block->Used += Size;

	ASSERT(((uint_ptr)Result & ((uint_ptr)Alignment - 1)) == 0);

	return Result;
}

#define PUSH_TYPE(arena, type) (type*)PushBytesAligned((arena), sizeof(type), ALIGNOF(type))
#define PUSH_ARRAY(arena, type, count) (type*)PushBytesAligned((arena), (count) * sizeof(type), ALIGNOF(type))

// Temporary memory

struct temporary_memory{
	struct memory_arena* Arena;
	struct memory_block* Block;
	mem_size             Used;
};

void BeginTemporaryMemory(struct temporary_memory* TempMem, struct memory_arena* Arena);
void EndTemporaryMemory(struct temporary_memory* TempMem);
void KeepTemporaryMemory(struct temporary_memory* TempMem);

// Heap Allocator

ENUM(heap_flags, u32){
	Heap_NoShrink      = 0x1, // Realloc will not shrink allocations
	Heap_DynamicExpand = 0x2, // A new block is allocated if the current one is exhausted
	Heap_ForceZeroed   = 0x4  // Newly allocated memory is guaranteed to be zeroed
};

struct memory_heap{
	struct memory_arena*      Arena;
	struct allocation_header* FreeList;
	struct allocation_header* Last;
	u32                       Flags;
};

void  InitializeHeap(struct memory_heap* Heap, struct memory_arena* Arena, mem_size InitialSize, u32 Flags);
void  InitializeStaticHeap(struct memory_heap* Heap, void* Memory, mem_size Size, u32 Flags);
void* AllocateHeapMemory(struct memory_heap* Heap, mem_size Size);
void* ReallocateHeapMemory(struct memory_heap* Heap, void* Ptr, mem_size NewSize);
void  FreeHeapMemory(struct memory_heap*, void* Ptr);
void* AllocateMaxHeapMemory(struct memory_heap* Heap, mem_size* Size);

// Helper functions

#ifndef NO_CRT
#include <string.h>
#ifndef CopyMemory
	#define CopyMemory(dest, src, size) memcpy(dest, src, size)
#endif
#ifndef MoveMemory
	#define MoveMemory(dest, src, size) memmove(dest, src, size)
#endif
#ifndef ZeroMemory
	#define ZeroMemory(dest, size) memset(dest, 0, size)
#endif
#ifndef FillMemory
	#define FillMemory(dest, size, fill) memset(dest, fill, size)
#endif
#endif

#ifndef CopyMemory
INLINE void CopyMemory(void* Dest, const void* Src, mem_size Size){
	const byte* SrcByte = Src;
	byte* DestByte = Dest;

	while(Size){
		*DestByte = *SrcByte;
		++DestByte;
		++SrcByte;
		--Size;
	}
}
#endif

#ifndef MoveMemory
INLINE void MoveMemory(void* Dest, const void* Src, mem_size Size){
	if(Dest == Src || Size == 0)
		return;

	if((byte*)Dest >= (byte*)Src + Size || Dest > Src){
		CopyMemory(Dest, Src, Size);
	}else{
		while(Size){
			--Size;
			((byte*)Dest)[Size] = ((byte*)Src)[Size];
		}
	}
}
#endif

#ifndef ZeroMemory
INLINE void ZeroMemory(void* Dest, mem_size Size){
	byte* DestByte = Dest;

	while(Size){
		*DestByte = 0;
		++DestByte;
		--Size;
	}
}
#endif

#ifndef FillMemory
INLINE void FillMemory(void* Dest, mem_size Size, byte Fill){
	byte* DestByte = Dest;

	while(Size){
		*DestByte = Fill;
		++DestByte;
		--Size;
	}
}
#endif

END_API

#endif // LEL_MEMORY_INCLUDED
