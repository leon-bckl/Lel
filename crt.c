#include "global.h"

#if PLATFORM_WINDOWS
	#if COMPILER_MSVC && ARCH_X86
		#error "32 bit build needs CRT"
	#endif

#if COMPILER_MSVC
	int _fltused = 0;

	#pragma function(memset)
#endif
	void* CDECL memset(void* Dest, int Fill, mem_size Size){
		const u8 Val = (u8)Fill;

		for(u8* D = Dest; Size; --Size, ++D)
			*D = Val;

		return Dest;
	}

#if COMPILER_MSVC
	#pragma function(memcpy)
#endif
	void* CDECL memcpy(void* Dest, const void* Src, mem_size Size){
		const u8* SrcByte = Src;
		u8* DestByte = Dest;

		while(Size){
			*DestByte = *SrcByte;
			++DestByte;
			++SrcByte;
			--Size;
		}

		return Dest;
	}

#if COMPILER_MSVC
	#pragma function(memmove)
#endif
	void* CDECL memmove(void* Dest, const void* Src, mem_size Size){
		if(Dest == Src || Size == 0)
			return Dest;

		if((u8*)Dest >= (u8*)Src + Size || Dest > Src){
			memcpy(Dest, Src, Size);
		}else{
			while(Size){
				--Size;
				((u8*)Dest)[Size] = ((u8*)Src)[Size];
			}
		}

		return Dest;
	}

#if COMPILER_GCC
#define _DllMainCRTStartup DllMainCRTStartup
#endif

#ifdef USER_DLLMAIN
int STDCALL DllMain(void* hDllHandle, unsigned long dwReason, void* lpReserved);
#endif

int STDCALL _DllMainCRTStartup(void* hDllHandle, unsigned long dwReason, void* lpReserved){
	UNUSED(hDllHandle);
	UNUSED(dwReason);
	UNUSED(lpReserved);

#ifdef USER_DLLMAIN
	DllMain(hDllHandle, dwReason, lpReserved);
#endif

	return true;
}
#endif
