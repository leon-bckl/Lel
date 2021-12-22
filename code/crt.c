#include "global.h"

#if PLATFORM_WINDOWS
	#if COMPILER_MSVC && ARCH_x86
		#error 32 bit build needs CRT
	#endif

#if COMPILER_MSVC
	int _fltused = 0;

	#pragma function(memset)
#endif
	void* CDECL memset(void* Dest, int Fill, mem_size Size){
		const byte Val = (byte)Fill;

		for(byte* D = Dest; Size; --Size, ++D)
			*D = Val;

		return Dest;
	}

#if COMPILER_MSVC
	#pragma function(memcpy)
#endif
	void* CDECL memcpy(void* Dest, const void* Src, mem_size Size){
		const byte* SrcByte = Src;
		byte* DestByte = Dest;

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

		if((byte*)Dest >= (byte*)Src + Size || Dest > Src){
			CopyMemory(Dest, Src, Size);
		}else{
			while(Size){
				--Size;
				((byte*)Dest)[Size] = ((byte*)Src)[Size];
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
