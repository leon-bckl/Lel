#include "memory.h"

#define CACHE_LINE_SIZE 64
#define MIN_ALLOCATION_SIZE 128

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

#define ALLOCATION_HEADER_SIZE ALIGN_POW2_UP(OFFSETOF(struct allocation_header, PrevFree), (usize)MAX_ALIGN)
#define POINTER_FROM_HEADER(header) (void*)((u8*)(header) + ALLOCATION_HEADER_SIZE)
#define HEADER_FROM_POINTER(ptr) ((struct allocation_header*)((u8*)(ptr) - ALLOCATION_HEADER_SIZE))

static void RemoveFromFreelist(struct memory_heap* Heap, struct allocation_header* Header)
{
	if(Header == Heap->FreeList)
		Heap->FreeList = Header->NextFree;

	if(Header->PrevFree)
		Header->PrevFree->NextFree = Header->NextFree;

	if(Header->NextFree)
		Header->NextFree->PrevFree = Header->PrevFree;
}

static void AddToFreelist(struct memory_heap* Heap, struct allocation_header* Header)
{
	struct allocation_header** h = &Heap->FreeList;

	while(*h && (*h)->NextFree && (*h)->NextFree->Size < Header->Size)
		h = &(*h)->NextFree;

	Header->PrevFree = *h;

	if(*h)
	{
		Header->NextFree = (*h)->NextFree;
		(*h)->NextFree = Header;

		if(Header->NextFree)
			Header->NextFree->PrevFree = Header;
	}
	else
	{
		Header->NextFree = NULL;
		*h = Header;
	}
}

static inline void MergeConsecutiveFreeHeaders(struct memory_heap* Heap, struct allocation_header* Header)
{
	for(struct allocation_header* Next = Header->Next; Next && !Next->IsAllocated; Next = Next->Next)
	{
		RemoveFromFreelist(Heap, Next);
		Header->Size += ALLOCATION_HEADER_SIZE + Next->Size;
		Header->Next = Next->Next;
	}
}

static void SplitHeader(struct memory_heap* Heap, struct allocation_header* Header, usize UsedSize)
{
	ASSERT(Header->IsAllocated);

	usize NewHeaderOffset = ALIGN_POW2_UP(UsedSize, (usize)MAX_ALIGN);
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

/*
 * Memory interface
 */

#define WORD uptr
STATIC_ASSERT(sizeof(WORD) <= 8, MemoryWordSize);
STATIC_ASSERT(IS_POW2(sizeof(WORD)), MemoryWordSizePow2);

void* CALL MemoryCopyImpl(void* restrict Dest, const void* restrict Src, usize Size)
{
	const u8* restrict SrcByte         = (const u8*)Src;
	u8*       restrict DestByte        = (u8*)Dest;

	// Can only do WORD copy if both dest and src have the same alignment
	if(Size > sizeof(WORD) && ((uptr)Dest & (sizeof(WORD) - 1)) == ((uptr)Src & (sizeof(WORD) - 1)))
	{
		uptr AlignmentOffset = (sizeof(WORD) - ((usize)Dest & (sizeof(WORD) - 1))) & (sizeof(WORD) - 1);
		Size -= AlignmentOffset;
		while(AlignmentOffset)
		{
			*DestByte = *SrcByte;
			++SrcByte;
			++DestByte;
			--AlignmentOffset;
		}

		const WORD* restrict SrcWord  = (const WORD*)SrcByte;
		WORD*       restrict DestWord = (WORD*)DestByte;

		while(Size >= sizeof(WORD))
		{
			*DestWord = *SrcWord;
			++SrcWord;
			++DestWord;
			Size -= sizeof(WORD);
		}

		SrcByte  = (const u8*)SrcWord;
		DestByte = (u8*)DestWord;
	}

	while(Size)
	{
		*DestByte = *SrcByte;
		++SrcByte;
		++DestByte;
		--Size;
	}

	return Dest;
}

void* CALL MemoryMoveImpl(void* Dest, const void* Src, usize Size)
{
	if(Dest == Src || Size == 0)
		return Dest;

	if((const u8*)Src > (u8*)Dest || (u8*)Dest >= (const u8*)Src + Size)
	{
		MemoryCopy(Dest, Src, Size);
	}
	else
	{
		while(Size)
		{
			--Size;
			((u8*)Dest)[Size] = ((const u8*)Src)[Size];
		}
	}

	return Dest;
}

void* CALL MemoryFillImpl(void* Dest, usize Size, u8 Fill)
{
	u8* DestByte = (u8*)Dest;

	if(Size > sizeof(WORD))
	{
		uptr AlignmentOffset = (sizeof(WORD) - ((usize)Dest & (sizeof(WORD) - 1))) & (sizeof(WORD) - 1);
		Size -= AlignmentOffset;
		while(AlignmentOffset)
		{
			*DestByte = Fill;
			++DestByte;
			--AlignmentOffset;
		}

		BEGIN_IGNORE_WARNINGS // Cast truncates constant value
		const WORD FillWord = (WORD)Fill * (WORD)0x0101010101010101;
		END_IGNORE_WARNINGS
		WORD*      DestWord = (WORD*)DestByte;

		while(Size >= sizeof(WORD))
		{
			*DestWord = FillWord;
			++DestWord;
			Size -= sizeof(WORD);
		}

		DestByte = (u8*)DestWord;
	}

	while(Size)
	{
		*DestByte = Fill;
		++DestByte;
		--Size;
	}

	return Dest;
}

#undef WORD

struct memory_arena CALL MakeArena(void* Mem, usize Size)
{
	ASSERT(Mem || Size == 0);
	struct memory_arena Arena;
	Arena.Memory = Mem;
	Arena.Size = Size;
	Arena.Used = 0;
	return Arena;
}

void* CALL ArenaPush(struct memory_arena* Arena, usize Size)
{
	if(Arena->Size - Arena->Used < Size)
		return NULL;

	void* Result = (u8*)Arena->Memory + Arena->Used;
	Arena->Used += Size;

	return Result;
}

void* CALL ArenaPushAligned(struct memory_arena* Arena, usize Size, usize Alignment)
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

void* CALL ArenaPushZeroed(struct memory_arena* Arena, usize Size)
{
	void* Result = ArenaPush(Arena, Size);

	if(Result)
		MemoryZero(Result, Size);

	return Result;
}

void* CALL ArenaPushAlignedZeroed(struct memory_arena* Arena, usize Size, usize Alignment)
{
	void* Result = ArenaPushAligned(Arena, Size, Alignment);

	if(Result)
		MemoryZero(Result, Size);

	return Result;
}

void CALL ArenaPop(struct memory_arena* Arena, usize Size)
{
	Arena->Used -= Size;
}

struct string CALL ArenaPushString(struct memory_arena* Arena, struct string Str)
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

void CALL ArenaBeginTemp(struct arena_temp* TempMem, struct memory_arena* Arena)
{
	TempMem->Arena = Arena;
	TempMem->Used = Arena->Used;
}

void CALL ArenaEndTemp(struct arena_temp* TempMem)
{
	if(!TempMem->Arena)
		return;

	TempMem->Arena->Used = TempMem->Used;
}

void CALL ArenaKeepTemp(struct arena_temp* TempMem)
{
	TempMem->Arena = NULL;
	TempMem->Used = 0;
}

void CALL MemoryHeapInit(struct memory_heap* Heap, struct memory_arena* Arena, usize InitialSize, u32 Flags)
{
	ASSERT(InitialSize > ALLOCATION_HEADER_SIZE);

	struct allocation_header* Header = ArenaPushAligned(Arena, InitialSize, MAX_ALIGN);

	Heap->Arena = Arena;
	Heap->FreeList = Header;
	Heap->FreeList->Size = InitialSize - ALLOCATION_HEADER_SIZE;
	Heap->Last = Heap->FreeList;
	Heap->Flags = Flags;
}

void CALL MemoryHeapInitStatic(struct memory_heap* Heap, void* Memory, usize Size, u32 Flags)
{
	ASSERT(Size > ALLOCATION_HEADER_SIZE);

	Heap->Arena = NULL;
	Heap->FreeList = Memory;
	Heap->FreeList->Size = Size - ALLOCATION_HEADER_SIZE;
	Heap->Last = Heap->FreeList;
	Heap->Flags = Flags;
}

void* CALL MemoryHeapAllocate(struct memory_heap* Heap, usize Size)
{
	ASSERT(Size > 0);

	struct allocation_header* Header = NULL;

	for(struct allocation_header* Tmp = Heap->FreeList; Tmp; Tmp = Tmp->NextFree)
	{
		MergeConsecutiveFreeHeaders(Heap, Tmp);

		if(Tmp->Size >= Size)
		{
			Header = Tmp;

			break;
		}
	}

	if(!Header)
	{
		if(!Heap->Arena || (Heap->Flags & Heap_DynamicExpand) == 0)
			return NULL;

		Header = ArenaPushAligned(Heap->Arena, ALLOCATION_HEADER_SIZE + MAX(Size, MIN_ALLOCATION_SIZE), MAX_ALIGN);

		if(!Header)
			return NULL;
	}

	Header->IsAllocated = true;

	RemoveFromFreelist(Heap, Header);
	SplitHeader(Heap, Header, Size);

	return POINTER_FROM_HEADER(Header);
}

void* CALL MemoryHeapRealloc(struct memory_heap* Heap, void* Ptr, usize NewSize)
{
	if(!Ptr)
		return MemoryHeapAllocate(Heap, NewSize);

	if(NewSize == 0)
	{
		MemoryHeapFree(Heap, Ptr);

		return NULL;
	}

	struct allocation_header* Header = HEADER_FROM_POINTER(Ptr);

	ASSERT(Header->IsAllocated);

	if(NewSize > Header->Size)
	{
		if(Header->Next && !Header->Next->IsAllocated && Header->Size + Header->Next->Size + ALLOCATION_HEADER_SIZE >= NewSize){ // Merge Header with Next free one
			RemoveFromFreelist(Heap, Header->Next);

			Header->Size += Header->Next->Size + ALLOCATION_HEADER_SIZE;
			Header->Next = Header->Next->Next;

			SplitHeader(Heap, Header, NewSize);
		}
		else{ // Allocate new block and copy bytes over
			void* Tmp = MemoryHeapAllocate(Heap, NewSize);

			if(Tmp)
				MemoryCopy(Tmp, Ptr, Header->Size);

			MemoryHeapFree(Heap, Ptr);
			Ptr = Tmp;
		}
	}
	else if((Heap->Flags & Heap_NoShrink) == 0){ // Shrink existing allocation
		SplitHeader(Heap, Header, NewSize);
	}

	return Ptr;
}


void* CALL MemoryHeapAllocateZeroed(struct memory_heap* Heap, usize Size)
{
	void* Result = MemoryHeapAllocate(Heap, Size);

	if(Result)
		MemoryZero(Result, Size);

	return Result;
}

void* CALL MemoryHeapReallocZeroed(struct memory_heap* Heap, void* Ptr, usize NewSize)
{
	if(!Ptr)
		return MemoryHeapAllocateZeroed(Heap, NewSize);

	usize OldSize = HEADER_FROM_POINTER(Ptr)->Size;
	void* Result = MemoryHeapRealloc(Heap, Ptr, NewSize);

	if(Result && NewSize > OldSize)
		MemoryZero((u8*)Result + OldSize, NewSize - OldSize);

	return Result;
}

void CALL MemoryHeapFree(struct memory_heap* Heap, void* Ptr)
{
	if(!Ptr)
		return;

	struct allocation_header* Header = HEADER_FROM_POINTER(Ptr);

	ASSERT(Header->IsAllocated);

	Header->IsAllocated = false;

	AddToFreelist(Heap, Header);
	MergeConsecutiveFreeHeaders(Heap, Header);
}

void* CALL MemoryHeapAllocateMax(struct memory_heap* Heap, usize* Size)
{
	struct allocation_header* Max = Heap->FreeList;
	void* Result = NULL;

	for(struct allocation_header* Tmp = Heap->FreeList; Tmp; Tmp = Tmp->NextFree)
	{
		MergeConsecutiveFreeHeaders(Heap, Tmp);

		if(Tmp->Size > Max->Size)
			Max = Tmp;
	}

	if(Max)
	{
		if(Size)
			*Size = Max->Size;

		RemoveFromFreelist(Heap, Max);

		Max->IsAllocated = true;
		Result = POINTER_FROM_HEADER(Max);
	}

	return Result;
}

struct string CALL MemoryHeapAllocateString(struct memory_heap* Heap, struct string Str)
{
	struct string Result = {0};

	if(Str.Length > 0)
	{
		u8* Data = (u8*)MemoryHeapAllocate(Heap, Str.Length);

		if(Data)
		{
			MemoryCopy(Data, Str.Data, Str.Length);
			Result.Data = Data;
			Result.Length = Str.Length;
		}
	}

	return Result;
}
