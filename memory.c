#include "memory.h"

#include "platform.h"
#include <stdarg.h>
#include <stdio.h>

#define CACHE_LINE_SIZE 64
#define MIN_ALLOCATION_SIZE 128

STATIC_ASSERT(sizeof(struct memory_block) <= CACHE_LINE_SIZE, MemoryBlockSize);

#if COMPILER_MSVC
#pragma warning(push)
#pragma warning(disable: 4214) // warning C4214: nonstandard extension used: bit field types other than int
#endif
struct allocation_header{
	mem_size Size        : sizeof(mem_size) * 8 - 1;
	mem_size IsAllocated : 1;
	struct allocation_header* Next;
	// The following members are only valid if !IsAllocated. Otherwise they are already part of the memory block
	struct allocation_header* PrevFree;
	struct allocation_header* NextFree;
};
#if COMPILER_MSVC
#pragma warning(pop)
#endif

#define ALLOCATION_HEADER_SIZE ALIGN_POW2(OFFSETOF(struct allocation_header, PrevFree), MAX_ALIGN)
#define POINTER_FROM_HEADER(header) (void*)((u8*)(header) + ALLOCATION_HEADER_SIZE)
#define HEADER_FROM_POINTER(ptr) ((struct allocation_header*)((u8*)(ptr) - ALLOCATION_HEADER_SIZE))

static void RemoveFromFreelist(struct memory_heap* Heap, struct allocation_header* Header){
	if(Header == Heap->FreeList)
		Heap->FreeList = Header->NextFree;

	if(Header->PrevFree)
		Header->PrevFree->NextFree = Header->NextFree;

	if(Header->NextFree)
		Header->NextFree->PrevFree = Header->PrevFree;
}

static void AddToFreelist(struct memory_heap* Heap, struct allocation_header* Header){
	struct allocation_header** h = &Heap->FreeList;

	while(*h && (*h)->NextFree && (*h)->NextFree->Size < Header->Size)
		h = &(*h)->NextFree;

	Header->PrevFree = *h;

	if(*h){
		Header->NextFree = (*h)->NextFree;
		(*h)->NextFree = Header;

		if(Header->NextFree)
			Header->NextFree->PrevFree = Header;
	}else{
		Header->NextFree = NULL;
		*h = Header;
	}
}

static inline void MergeConsecutiveFreeHeaders(struct memory_heap* Heap, struct allocation_header* Header){
	for(struct allocation_header* Next = Header->Next; Next && !Next->IsAllocated; Next = Next->Next){
		RemoveFromFreelist(Heap, Next);
		Header->Size += ALLOCATION_HEADER_SIZE + Next->Size;
		Header->Next = Next->Next;
	}
}

static void SplitHeader(struct memory_heap* Heap, struct allocation_header* Header, mem_size UsedSize){
	ASSERT(Header->IsAllocated);

	mem_size NewHeaderOffset = ALIGN_POW2(UsedSize, MAX_ALIGN);
	mem_size NewHeaderSize = Header->Size - NewHeaderOffset - ALLOCATION_HEADER_SIZE;

	if(NewHeaderOffset >= Header->Size || NewHeaderSize < MIN_ALLOCATION_SIZE)
		return;

	struct allocation_header* NewHeader = (struct allocation_header*)((u8*)POINTER_FROM_HEADER(Header) + NewHeaderOffset);

	NewHeader->Next = Header->Next;
	NewHeader->Size = NewHeaderSize;
	NewHeader->IsAllocated = false;

	if(Header == Heap->Last)
		Heap->Last = NewHeader;

	AddToFreelist(Heap, NewHeader);

	Header->Size = NewHeaderOffset;
	Header->Next = NewHeader;
}

// Allocates a new memory block of the given size. If Block is NULL the block itself is also allocated
static struct memory_block* AllocateBlock(mem_size Size, b8 Commit, struct memory_block* Block, const struct platform_interface* Platform){
	ASSERT(IS_POW2(Platform->AllocationGranularity));

	mem_size BlockSize = ALIGN_POW2(Size, Platform->AllocationGranularity);
	void* Mem = Platform->ReserveMemory(BlockSize);
	mem_size CommittedSize = 0;
	mem_size UsedSize = 0;

	if(!Mem)
		Platform->UserMessage(PlatformUserMessage_FatalError, STR_LIT("Failed to reserve memory"));

	if(Commit)
		CommittedSize = BlockSize;
	else if(!Block) // We still need to commit enough memory to store the block itself
		CommittedSize = ALIGN_POW2(sizeof(struct memory_block), Platform->AllocationGranularity);

	Platform->CommitMemory(Mem, CommittedSize);

	if(!Block){
		Block = Mem;
		UsedSize = ALIGN_POW2(sizeof(struct memory_block), CACHE_LINE_SIZE);
	}

	Block->Prev = NULL;
	Block->Memory = Mem;
	Block->Size = BlockSize;
	Block->Committed = CommittedSize;
	Block->Used = UsedSize;

	return Block;
}

static inline struct memory_block* GetArenaCurrentBlock(struct memory_arena* Arena){
	return Arena->CurrentBlock ? Arena->CurrentBlock : &Arena->Block;
}

/*
 * Memory interface
 */

void InitializeStaticArena(struct memory_arena* Arena, void* Mem, mem_size Size){
	ASSERT(Size > sizeof(struct memory_block));

	ZeroMemory(Mem, Size);

	Arena->Platform = NULL;
	Arena->Block.Prev = NULL;
	Arena->Block.Memory = Mem;
	Arena->Block.Size = Size;
	Arena->Block.Committed = Size;
	Arena->Block.Used = 0;
	Arena->CurrentBlock = NULL;
	Arena->Type = Arena_Static;
}

void InitializeDynamicArena(struct memory_arena* Arena, mem_size InitialBlockSize, const struct platform_interface* Platform){
	Arena->Platform = Platform;
	Arena->CurrentBlock = NULL;
	Arena->Type = Arena_Dynamic;
	AllocateBlock(InitialBlockSize, true, &Arena->Block, Platform);
}

void InitializeDynamicCommitArena(struct memory_arena* Arena, mem_size TotalSize, const struct platform_interface* Platform){
	Arena->Platform = Platform;
	Arena->CurrentBlock = NULL;
	Arena->Type = Arena_DynamicCommit;
	AllocateBlock(TotalSize, false, &Arena->Block, Platform);
}

b8 ExpandArena(struct memory_arena* Arena, mem_size Size, u32 Alignment){
	ASSERT(IS_POW2(Alignment));

	struct memory_block* Block = GetArenaCurrentBlock(Arena);

	if(Arena->Type == Arena_Dynamic){
		mem_size BlockSize = Block->Size;

		if(Size + sizeof(struct memory_block) > BlockSize)
			BlockSize = ALIGN_POW2(Size, Arena->Platform->AllocationGranularity) * 2;

		Block = AllocateBlock(BlockSize, true, NULL, Arena->Platform);
		Block->Prev = Arena->CurrentBlock;
		Arena->CurrentBlock = Block;
		Block->Used += ALIGN_POW2(Block->Used, (mem_size)Alignment) - Block->Used;
	}else if(Arena->Type == Arena_DynamicCommit){
		mem_size CommitSize = ALIGN_POW2(Size, Arena->Platform->AllocationGranularity);

		if(Block->Committed + CommitSize <= Block->Size){
			Arena->Platform->CommitMemory((u8*)Block->Memory + Block->Committed, CommitSize);
			Block->Committed += CommitSize;
			Block->Used += ALIGN_POW2(Block->Used, (mem_size)Alignment) - Block->Used;
		}else{
			return false;
		}
	}else{
		return false;
	}

	return true;
}

void FreeArena(struct memory_arena* Arena){
	if(Arena->Type != Arena_Static){
		struct memory_block* Block = Arena->CurrentBlock;

		while(Block){
			struct memory_block* Temp = Block->Prev;

			Arena->Platform->FreeMemory(Block, Block->Size);
			Block = Temp;
		}

		Arena->Platform->FreeMemory(Arena->Block.Memory, Arena->Block.Size);
	}

	ZeroMemory(Arena, sizeof(struct memory_arena));
}

void* PushBytes(struct memory_arena* Arena, mem_size Size){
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

void* PushBytesAligned(struct memory_arena* Arena, mem_size Size, u32 Alignment){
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

struct string PushString(struct memory_arena* Arena, struct string Str){
	char* Buffer = PushBytes(Arena, Str.Length);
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

#ifndef NO_CRT
struct string VARARGS_CALL PushStringf(struct memory_arena* Arena, const char* Fmt, ...){
	va_list Ap;
	struct memory_block* Block = GetArenaCurrentBlock(Arena);
	mem_size MaxLen = Block->Committed - Block->Used;
	char* Buffer = (char*)Block->Memory + Block->Used;
	int Len;

	va_start(Ap, Fmt);
	Len = vsnprintf(Buffer, MaxLen, Fmt, Ap);
	va_end(Ap);

	ASSERT(Len >= 0);

	if((mem_size)Len >= MaxLen){
		Buffer = PushBytes(Arena, (mem_size)Len);
		Block = GetArenaCurrentBlock(Arena);
		MaxLen = Block->Committed - Block->Used;

		va_start(Ap, Fmt);
		Len = vsnprintf(Buffer, MaxLen, Fmt, Ap);
		va_end(Ap);

		ASSERT(Len >= 0);
		ASSERT((mem_size)Len < MaxLen);
	}else{
		Block->Used += Len;
	}

	struct string Result;

	Result.Data = Buffer;
	Result.Length = Len;

	return Result;
}
#endif

void BeginTemporaryMemory(struct temporary_memory* TempMem, struct memory_arena* Arena){
	TempMem->Arena = Arena;
	TempMem->Block = GetArenaCurrentBlock(Arena);
	TempMem->Used = TempMem->Block->Used;
}

void EndTemporaryMemory(struct temporary_memory* TempMem){
	struct memory_block* Block = TempMem->Arena->CurrentBlock;

	while(Block){
		struct memory_block* Tmp = Block->Prev;

		TempMem->Arena->Platform->FreeMemory(Block, Block->Size);
		Block = Tmp;
	}

	TempMem->Arena->CurrentBlock = Block;

	if(!Block)
		Block = &TempMem->Arena->Block;

	ASSERT(TempMem->Used <= Block->Used);
	ZeroMemory((u8*)Block->Memory + TempMem->Used, Block->Used - TempMem->Used);
	Block->Used = TempMem->Used;
}

void KeepTemporaryMemory(struct temporary_memory* TempMem){
	UNUSED(TempMem);
}

void InitializeHeap(struct memory_heap* Heap, struct memory_arena* Arena, mem_size InitialSize, u32 Flags){
	ASSERT(InitialSize > ALLOCATION_HEADER_SIZE);

	struct allocation_header* Header = PushBytesAligned(Arena, InitialSize, MAX_ALIGN);

	Heap->Arena = Arena;
	Heap->FreeList = Header;
	Heap->FreeList->Size = InitialSize - ALLOCATION_HEADER_SIZE;
	Heap->Last = Heap->FreeList;
	Heap->Flags = Flags;
}

void InitializeStaticHeap(struct memory_heap* Heap, void* Memory, mem_size Size, u32 Flags){
	ASSERT(Size > ALLOCATION_HEADER_SIZE);

	if(Flags & Heap_ForceZeroed)
		ZeroMemory(Memory, Size);

	Heap->Arena = NULL;
	Heap->FreeList = Memory;
	Heap->FreeList->Size = Size - ALLOCATION_HEADER_SIZE;
	Heap->Last = Heap->FreeList;
	Heap->Flags = Flags;
}

void* AllocateHeapMemory(struct memory_heap* Heap, mem_size Size){
	ASSERT(Size > 0);

	struct allocation_header* Header = NULL;

	for(struct allocation_header* Tmp = Heap->FreeList; Tmp; Tmp = Tmp->NextFree){
		MergeConsecutiveFreeHeaders(Heap, Tmp);

		if(Tmp->Size >= Size){
			Header = Tmp;

			break;
		}
	}

	if(!Header){
		if(!Heap->Arena || (Heap->Flags & Heap_DynamicExpand) == 0)
			return NULL;

		Header = PushBytesAligned(Heap->Arena, ALLOCATION_HEADER_SIZE + MAX(Size, MIN_ALLOCATION_SIZE), MAX_ALIGN);

		if(!Header)
			return NULL;

		struct memory_block* Block = GetArenaCurrentBlock(Heap->Arena);

		// FIXME: Should the block really just take all of the available space in the arena?
		Block->Used = Block->Committed;
		Header->Size = Block->Committed - (mem_size)((u8*)Header - (u8*)Block->Memory) + ALLOCATION_HEADER_SIZE;
		Header->NextFree = Heap->FreeList;
		Heap->FreeList = Header;
		Heap->Last->Next = Header;
		Heap->Last = Header;
	}

	Header->IsAllocated = true;

	RemoveFromFreelist(Heap, Header);
	SplitHeader(Heap, Header, Size);

	return POINTER_FROM_HEADER(Header);
}

void* ReallocateHeapMemory(struct memory_heap* Heap, void* Ptr, mem_size NewSize){
	if(!Ptr)
		return AllocateHeapMemory(Heap, NewSize);

	if(NewSize == 0){
		FreeHeapMemory(Heap, Ptr);

		return NULL;
	}

	struct allocation_header* Header = HEADER_FROM_POINTER(Ptr);

	ASSERT(Header->IsAllocated);

	if(NewSize > Header->Size){
		if(!Header->Next->IsAllocated && Header->Size + Header->Next->Size + ALLOCATION_HEADER_SIZE >= NewSize){ // Merge Header with Next free one
			RemoveFromFreelist(Heap, Header->Next);

			Header->Size += Header->Next->Size + ALLOCATION_HEADER_SIZE;
			Header->Next = Header->Next->Next;

			SplitHeader(Heap, Header, NewSize);
		}else{ // Allocate new block and copy bytes over
			void* Tmp = AllocateHeapMemory(Heap, NewSize);

			if(Tmp){ // TODO: how should this be handled properly?
				CopyMemory(Tmp, Ptr, Header->Size);
				FreeHeapMemory(Heap, Ptr);
				Ptr = Tmp;
			}
		}
	}else if((Heap->Flags & Heap_NoShrink) == 0){ // Shrink existing allocation
		SplitHeader(Heap, Header, NewSize);
	}

	return Ptr;
}

void FreeHeapMemory(struct memory_heap* Heap, void* Ptr){
	if(!Ptr)
		return;

	struct allocation_header* Header = HEADER_FROM_POINTER(Ptr);

	ASSERT(Header->IsAllocated);

	if(Heap->Flags & Heap_ForceZeroed)
		ZeroMemory(Ptr, Header->Size);

	Header->IsAllocated = false;

	AddToFreelist(Heap, Header);
	MergeConsecutiveFreeHeaders(Heap, Header);
}

void* AllocateMaxHeapMemory(struct memory_heap* Heap, mem_size* Size){
	struct allocation_header* Max = Heap->FreeList;
	void* Result = NULL;

	for(struct allocation_header* Tmp = Heap->FreeList; Tmp; Tmp = Tmp->NextFree){
		MergeConsecutiveFreeHeaders(Heap, Tmp);

		if(Tmp->Size > Max->Size)
			Max = Tmp;
	}

	if(Max){
		if(Size)
			*Size = Max->Size;

		RemoveFromFreelist(Heap, Max);

		Max->IsAllocated = true;
		Result = POINTER_FROM_HEADER(Max);
	}

	return Result;
}
