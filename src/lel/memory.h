#ifndef LEL_MEMORY_INCLUDED
#define LEL_MEMORY_INCLUDED

#include "global.h"

BEGIN_API

#if COMPILER_MSVC
	/* Need to declare memset, memcpy and memmove to get rid of warning C4164: intrinsic function not declared */
	void* CDECL memset(void* Dest, int Fill, usize Size);
	void* CDECL memcpy(void* Dest, const void* Src, usize Size);
	void* CDECL memmove(void* Dest, const void* Src, usize Size);
	#pragma intrinsic(memset,memcpy,memmove)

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

/* Copy, move, zero and fill memory */

#define WORD uptr
STATIC_ASSERT(sizeof(WORD) <= 8, WordSize);
STATIC_ASSERT(IS_POW2(sizeof(WORD)), WordSizePow2);

#ifndef CopyMemory
#define CopyMemory CopyMemoryImpl
#endif
INLINE void* CopyMemoryImpl(void* restrict Dest, const void* restrict Src, usize Size)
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

#ifndef MoveMemory
#define MoveMemory MoveMemoryImpl
#endif
INLINE void* MoveMemoryImpl(void* Dest, const void* Src, usize Size)
{
	if(Dest == Src || Size == 0)
		return Dest;

	if((const u8*)Src > (u8*)Dest || (u8*)Dest >= (const u8*)Src + Size)
	{
		CopyMemory(Dest, Src, Size);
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

#ifndef FillMemory
#define FillMemory FillMemoryImpl
#endif
INLINE void* FillMemoryImpl(void* Dest, usize Size, u8 Fill)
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

#ifndef ZeroMemory
#define ZeroMemory ZeroMemoryImpl
#endif
INLINE void* ZeroMemoryImpl(void* Dest, usize Size)
{
	return FillMemory(Dest, Size, 0);
}

#undef WORD

/* Arena */

struct memory_arena{
	void* Memory;
	usize Size;
	usize Used;
};

INLINE struct memory_arena MakeArena(void* Mem, usize Size)
{
	ASSERT(Mem || Size == 0);
	struct memory_arena Arena;
	Arena.Memory = Mem;
	Arena.Size = Size;
	Arena.Used = 0;
	return Arena;
}

INLINE void* PushMemory(struct memory_arena* Arena, usize Size)
{
	if(Arena->Size - Arena->Used < Size)
		return NULL;

	void* Result = (u8*)Arena->Memory + Arena->Used;
	Arena->Used += Size;

	return Result;
}

INLINE void* PushMemoryAligned(struct memory_arena* Arena, usize Size, usize Alignment)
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

INLINE void* PushMemoryZeroed(struct memory_arena* Arena, usize Size)
{
	void* Result = PushMemory(Arena, Size);

	if(Result)
		ZeroMemory(Result, Size);

	return Result;
}

INLINE void* PushMemoryAlignedZeroed(struct memory_arena* Arena, usize Size, usize Alignment)
{
	void* Result = PushMemoryAligned(Arena, Size, Alignment);

	if(Result)
		ZeroMemory(Result, Size);

	return Result;
}

INLINE void PopMemory(struct memory_arena* Arena, usize Size)
{
	Arena->Used -= Size;
}

INLINE struct string PushString(struct memory_arena* Arena, struct string Str)
{
	u8* Buffer = (u8*)PushMemory(Arena, Str.Length);
	struct string Result;

	if(Buffer)
	{
		CopyMemory(Buffer, Str.Data, Str.Length);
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

#define PUSH_TYPE(arena, type)                (type*)PushMemoryAligned((arena), sizeof(type), ALIGNOF(type))
#define PUSH_TYPE_ZEROED(arena, type)         (type*)PushMemoryAlignedZeroed((arena), sizeof(type), ALIGNOF(type))
#define PUSH_ARRAY(arena, type, count)        (type*)PushMemoryAligned((arena), (count) * sizeof(type), ALIGNOF(type))
#define PUSH_ARRAY_ZEROED(arena, type, count) (type*)PushMemoryAligned((arena), (count) * sizeof(type), ALIGNOF(type))

/* Temporary memory */

struct temporary_memory{
	struct memory_arena* Arena;
	usize                Used;
};

INLINE void BeginTemporaryMemory(struct temporary_memory* TempMem, struct memory_arena* Arena)
{
	TempMem->Arena = Arena;
	TempMem->Used = Arena->Used;
}

INLINE void EndTemporaryMemory(struct temporary_memory* TempMem)
{
	if(!TempMem->Arena)
		return;

	TempMem->Arena->Used = TempMem->Used;
}

INLINE void KeepTemporaryMemory(struct temporary_memory* TempMem)
{
	TempMem->Arena = NULL;
	TempMem->Used = 0;
}

/* Heap Allocator */

enum
{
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
