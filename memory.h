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
	struct platform_interface* Platform;
	struct memory_block        Block;        // Initial block. Not stored within allocated memory
	struct memory_block*       CurrentBlock; // Current allocated block. NULL if no blocks were allocated past the initial one
	arena_type                 Type;         // Type determines how the arena manages it's memory
};

void          InitializeStaticArena(struct memory_arena* Arena, void* Mem, mem_size Size);
void          InitializeDynamicArena(struct memory_arena* Arena, mem_size InitialBlockSize, struct platform_interface* Platform);
void          InitializeDynamicCommitArena(struct memory_arena* Arena, mem_size TotalSize, struct platform_interface* Platform);
b8            ExpandArena(struct memory_arena* Arena, mem_size Size, u32 Alignment);
void          FreeArena(struct memory_arena* Arena);
void*         PushBytes(struct memory_arena* Arena, mem_size Size);
void*         PushBytesAligned(struct memory_arena* Arena, mem_size Size, u32 Alignment);
struct string PushString(struct memory_arena* Arena, struct string Str);
#ifndef NO_CRT
struct string VARARGS_CALL PushStringf(struct memory_arena* Arena, const char* Fmt, ...);
#endif

#define PUSH_TYPE(arena, type)         (type*)PushBytesAligned((arena), sizeof(type), ALIGNOF(type))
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

enum{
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

#ifndef CopyMemory
INLINE void CopyMemory(void* Dest, const void* Src, mem_size Size){
	const u8* SrcByte = Src;
	u8* DestByte = Dest;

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
INLINE void ZeroMemory(void* Dest, mem_size Size){
	u8* DestByte = Dest;

	while(Size){
		*DestByte = 0;
		++DestByte;
		--Size;
	}
}
#endif

#ifndef FillMemory
INLINE void FillMemory(void* Dest, mem_size Size, u8 Fill){
	u8* DestByte = Dest;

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
		char* Data = AllocateHeapMemory(Heap, Str.Length);

		if(Data){
			CopyMemory(Data, Str.Data, Str.Length);
			Result.Data = Data;
			Result.Length = Str.Length;
		}
	}

	return Result;
}

END_API

#endif // LEL_MEMORY_INCLUDED
