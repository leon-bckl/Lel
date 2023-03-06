#include "memory.h"

#include "platform.h"

#ifndef NO_CRT
#include <stdarg.h>
#include <stdio.h>
#endif

#define CACHE_LINE_SIZE 64
#define MIN_ALLOCATION_SIZE 128

STATIC_ASSERT(sizeof(struct memory_arena_block) <= CACHE_LINE_SIZE, MemoryBlockSize);

#if COMPILER_MSVC
#pragma warning(push)
#pragma warning(disable: 4214) // warning C4214: nonstandard extension used: bit field types other than int
#endif
struct allocation_header{
	usize Size        : sizeof(usize) * 8 - 1;
	usize IsAllocated : 1;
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

static void SplitHeader(struct memory_heap* Heap, struct allocation_header* Header, usize UsedSize){
	ASSERT(Header->IsAllocated);

	usize NewHeaderOffset = ALIGN_POW2(UsedSize, MAX_ALIGN);
	usize NewHeaderSize = Header->Size - NewHeaderOffset - ALLOCATION_HEADER_SIZE;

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
static struct memory_arena_block* AllocateBlock(usize Size, b32 Commit, struct memory_arena_block* Block, const struct platform_interface* Platform){
	ASSERT(IS_POW2(Platform->PageSize));

	if(!Block)
		Size += sizeof(struct memory_arena_block); // Need some extra space to store the block itself

	usize BlockSize = ALIGN_POW2(Size, Platform->PageSize);
	void* Mem = Platform->ReserveMemory(BlockSize);
	usize CommittedSize = 0;
	usize UsedSize = 0;

	if(!Mem)
		return NULL;

	if(Commit)
		CommittedSize = BlockSize;
	else if(!Block) // We still need to commit enough memory to store the block itself
		CommittedSize = ALIGN_POW2(sizeof(struct memory_arena_block), Platform->PageSize);

	Platform->CommitMemory(Mem, CommittedSize);

	if(!Block){
		Block = Mem;
		UsedSize = ALIGN_POW2(sizeof(struct memory_arena_block), CACHE_LINE_SIZE);
	}

	Block->Prev = NULL;
	Block->Memory = Mem;
	Block->Size = BlockSize;
	Block->Committed = CommittedSize;
	Block->Used = UsedSize;

	return Block;
}

static inline struct memory_arena_block* GetArenaCurrentBlock(struct memory_arena* Arena){
	return Arena->CurrentBlock ? Arena->CurrentBlock : &Arena->Block;
}

/*
 * Memory interface
 */

void CALL InitializeStaticArena(struct memory_arena* Arena, void* Mem, usize Size){
	ASSERT(Mem);
	ASSERT(Size > sizeof(struct memory_arena_block));

	Arena->Platform = NULL;
	Arena->Block.Prev = NULL;
	Arena->Block.Memory = Mem;
	Arena->Block.Size = Size;
	Arena->Block.Committed = Size;
	Arena->Block.Used = 0;
	Arena->CurrentBlock = NULL;
	Arena->Type = Arena_Static;
}

b32 CALL InitializeDynamicArena(struct memory_arena* Arena, usize InitialBlockSize, const struct platform_interface* Platform){
	Arena->Platform = Platform;
	Arena->CurrentBlock = NULL;
	Arena->Type = Arena_Dynamic;
	return AllocateBlock(InitialBlockSize, true, &Arena->Block, Platform) != NULL;
}

b32 CALL InitializeDynamicCommitArena(struct memory_arena* Arena, usize TotalSize, const struct platform_interface* Platform){
	Arena->Platform = Platform;
	Arena->CurrentBlock = NULL;
	Arena->Type = Arena_DynamicCommit;
	return AllocateBlock(TotalSize, false, &Arena->Block, Platform) != NULL;
}

b32 CALL ExpandArena(struct memory_arena* Arena, usize Size, u32 Alignment){
	ASSERT(IS_POW2(Alignment));

	struct memory_arena_block* Block = GetArenaCurrentBlock(Arena);

	if(Arena->Type == Arena_Dynamic){
		usize BlockSize = Block->Size;

		if(Size + sizeof(struct memory_arena_block) > BlockSize)
			BlockSize = ALIGN_POW2(Size, Arena->Platform->PageSize) * 2;

		Block = AllocateBlock(BlockSize, true, NULL, Arena->Platform);
		Block->Prev = Arena->CurrentBlock;
		Arena->CurrentBlock = Block;
		Block->Used += ALIGN_POW2(Block->Used, (usize)Alignment) - Block->Used;
	}else if(Arena->Type == Arena_DynamicCommit){
		usize CommitSize = ALIGN_POW2(Size, Arena->Platform->PageSize);

		if(Block->Committed + CommitSize <= Block->Size){
			Arena->Platform->CommitMemory((u8*)Block->Memory + Block->Committed, CommitSize);
			Block->Committed += CommitSize;
			Block->Used += ALIGN_POW2(Block->Used, (usize)Alignment) - Block->Used;
		}else{
			return false;
		}
	}else{
		return false;
	}

	return true;
}

void CALL FreeArena(struct memory_arena* Arena){
	if(Arena->Type != Arena_Static){
		struct memory_arena_block* Block = Arena->CurrentBlock;

		while(Block){
			struct memory_arena_block* Temp = Block->Prev;

			Arena->Platform->FreeMemory(Block, Block->Size);
			Block = Temp;
		}

		Arena->Platform->FreeMemory(Arena->Block.Memory, Arena->Block.Size);
	}
}

void* CALL PushMemory(struct memory_arena* Arena, usize Size){
	struct memory_arena_block* Block = GetArenaCurrentBlock(Arena);

	if(Block->Committed - Block->Used < Size){
		if(!ExpandArena(Arena, Size, 1))
			return NULL;

		Block = GetArenaCurrentBlock(Arena);
	}

	void* Result = (u8*)Block->Memory + Block->Used;

	Block->Used += Size;

	return Result;
}

void* CALL PushMemoryAligned(struct memory_arena* Arena, usize Size, u32 Alignment){
	ASSERT(IS_POW2(Alignment));

	struct memory_arena_block* Block = GetArenaCurrentBlock(Arena);
	u8* Ptr = (u8*)Block->Memory + Block->Used;
	usize AlignmentOffset = ALIGN_POW2((uptr)Ptr, (uptr)Alignment) - (uptr)Ptr;

	Size += AlignmentOffset;

	if(Block->Committed - Block->Used < Size){
		if(!ExpandArena(Arena, Size, Alignment))
			return NULL;

		Block = GetArenaCurrentBlock(Arena);
		Ptr = (u8*)Block->Memory + Block->Used;
		AlignmentOffset = ALIGN_POW2((uptr)Ptr, (uptr)Alignment) - (uptr)Ptr;
	}

	void* Result = (u8*)Block->Memory + Block->Used + AlignmentOffset;

	Block->Used += Size;

	ASSERT(((uptr)Result & ((uptr)Alignment - 1)) == 0);

	return Result;
}

void* CALL PushMemoryZeroed(struct memory_arena* Arena, usize Size){
	void* Result = PushMemory(Arena, Size);

	if(Result)
		ZeroMemory(Result, Size);

	return Result;
}

void* CALL PushMemoryAlignedZeroed(struct memory_arena* Arena, usize Size, u32 Alignment){
	void* Result = PushMemoryAligned(Arena, Size, Alignment);

	if(Result)
		ZeroMemory(Result, Size);

	return Result;
}

void CALL PopMemory(struct memory_arena* Arena, usize Count){
	struct memory_arena_block* Block = GetArenaCurrentBlock(Arena);

	// Popping more than the previous push is allowed but won't necessarily give back all of the memory if a new block was created
	Block->Used -= MIN(Block->Used, Count);

	// Free block if the previous one has some space left
	if(Block->Used == 0 && Block->Prev && Block->Prev->Size - Block->Prev->Used >= MIN_ALLOCATION_SIZE){
		Arena->CurrentBlock = Block->Prev;
		Arena->Platform->FreeMemory(Block, Block->Size);
	}
}

struct string CALL PushString(struct memory_arena* Arena, struct string Str){
	u8* Buffer = PushMemory(Arena, Str.Length);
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
	struct memory_arena_block* Block = GetArenaCurrentBlock(Arena);
	usize MaxLen = Block->Committed - Block->Used;
	u8* Buffer = (u8*)Block->Memory + Block->Used;
	int Len;

	va_start(Ap, Fmt);
	Len = vsnprintf((char*)Buffer, MaxLen, Fmt, Ap);
	va_end(Ap);

	ASSERT(Len >= 0);

	if((usize)Len >= MaxLen){
		Buffer = PushMemory(Arena, (usize)Len);
		Block = GetArenaCurrentBlock(Arena);
		MaxLen = Block->Committed - Block->Used;

		va_start(Ap, Fmt);
		Len = vsnprintf((char*)Buffer, MaxLen, Fmt, Ap);
		va_end(Ap);

		ASSERT(Len >= 0);
		ASSERT((usize)Len < MaxLen);
	}else{
		Block->Used += Len;
	}

	struct string Result;

	Result.Data = Buffer;
	Result.Length = Len;

	return Result;
}
#endif

void CALL BeginTemporaryMemory(struct temporary_memory* TempMem, struct memory_arena* Arena){
	TempMem->Arena = Arena;
	TempMem->Block = GetArenaCurrentBlock(Arena);
	TempMem->Used = TempMem->Block->Used;
}

void CALL EndTemporaryMemory(struct temporary_memory* TempMem){
	if(!TempMem->Arena)
		return;

	struct memory_arena_block* Block = TempMem->Arena->CurrentBlock;

	while(Block){
		struct memory_arena_block* Tmp = Block->Prev;

		TempMem->Arena->Platform->FreeMemory(Block, Block->Size);
		Block = Tmp;
	}

	TempMem->Arena->CurrentBlock = Block;

	if(!Block)
		Block = &TempMem->Arena->Block;

	ASSERT(TempMem->Used <= Block->Used);
	Block->Used = TempMem->Used;
}

void CALL KeepTemporaryMemory(struct temporary_memory* TempMem){
	TempMem->Arena = NULL;
	TempMem->Block = NULL;
	TempMem->Used = 0;
}

void CALL InitializeHeap(struct memory_heap* Heap, struct memory_arena* Arena, usize InitialSize, u32 Flags){
	ASSERT(InitialSize > ALLOCATION_HEADER_SIZE);

	struct allocation_header* Header = PushMemoryAligned(Arena, InitialSize, MAX_ALIGN);

	Heap->Arena = Arena;
	Heap->FreeList = Header;
	Heap->FreeList->Size = InitialSize - ALLOCATION_HEADER_SIZE;
	Heap->Last = Heap->FreeList;
	Heap->Flags = Flags;
}

void CALL InitializeStaticHeap(struct memory_heap* Heap, void* Memory, usize Size, u32 Flags){
	ASSERT(Size > ALLOCATION_HEADER_SIZE);

	Heap->Arena = NULL;
	Heap->FreeList = Memory;
	Heap->FreeList->Size = Size - ALLOCATION_HEADER_SIZE;
	Heap->Last = Heap->FreeList;
	Heap->Flags = Flags;
}

void* CALL AllocateHeapMemory(struct memory_heap* Heap, usize Size){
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

		Header = PushMemoryAligned(Heap->Arena, ALLOCATION_HEADER_SIZE + MAX(Size, MIN_ALLOCATION_SIZE), MAX_ALIGN);

		if(!Header)
			return NULL;

		struct memory_arena_block* Block = GetArenaCurrentBlock(Heap->Arena);

		// FIXME: Should the block really just take all of the available space in the arena?
		Block->Used = Block->Committed;
		Header->Size = Block->Committed - (usize)((u8*)Header - (u8*)Block->Memory) + ALLOCATION_HEADER_SIZE;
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

void* CALL ReallocateHeapMemory(struct memory_heap* Heap, void* Ptr, usize NewSize){
	if(!Ptr)
		return AllocateHeapMemory(Heap, NewSize);

	if(NewSize == 0){
		FreeHeapMemory(Heap, Ptr);

		return NULL;
	}

	struct allocation_header* Header = HEADER_FROM_POINTER(Ptr);

	ASSERT(Header->IsAllocated);

	if(NewSize > Header->Size){
		if(Header->Next && !Header->Next->IsAllocated && Header->Size + Header->Next->Size + ALLOCATION_HEADER_SIZE >= NewSize){ // Merge Header with Next free one
			RemoveFromFreelist(Heap, Header->Next);

			Header->Size += Header->Next->Size + ALLOCATION_HEADER_SIZE;
			Header->Next = Header->Next->Next;

			SplitHeader(Heap, Header, NewSize);
		}else{ // Allocate new block and copy bytes over
			void* Tmp = AllocateHeapMemory(Heap, NewSize);

			if(Tmp)
				CopyMemory(Tmp, Ptr, Header->Size);

			FreeHeapMemory(Heap, Ptr);
			Ptr = Tmp;
		}
	}else if((Heap->Flags & Heap_NoShrink) == 0){ // Shrink existing allocation
		SplitHeader(Heap, Header, NewSize);
	}

	return Ptr;
}


void* CALL AllocateZeroedHeapMemory(struct memory_heap* Heap, usize Size){
	void* Result = AllocateHeapMemory(Heap, Size);

	if(Result)
		ZeroMemory(Result, Size);

	return Result;
}

void* CALL ReallocateZeroedHeapMemory(struct memory_heap* Heap, void* Ptr, usize NewSize){
	if(!Ptr)
		return AllocateZeroedHeapMemory(Heap, NewSize);

	usize OldSize = HEADER_FROM_POINTER(Ptr)->Size;
	void* Result = ReallocateHeapMemory(Heap, Ptr, NewSize);

	if(Result && NewSize > OldSize)
		ZeroMemory((u8*)Result + OldSize, NewSize - OldSize);

	return Result;
}

void CALL FreeHeapMemory(struct memory_heap* Heap, void* Ptr){
	if(!Ptr)
		return;

	struct allocation_header* Header = HEADER_FROM_POINTER(Ptr);

	ASSERT(Header->IsAllocated);

	Header->IsAllocated = false;

	AddToFreelist(Heap, Header);
	MergeConsecutiveFreeHeaders(Heap, Header);
}

void* CALL AllocateMaxHeapMemory(struct memory_heap* Heap, usize* Size){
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

struct string CALL HeapAllocateString(struct memory_heap* Heap, struct string Str){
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
