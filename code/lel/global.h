#ifndef LEL_GLOBAL_INCLUDED
#define LEL_GLOBAL_INCLUDED

/* Platform detection */

#define PLATFORM_APPLE 0
#define PLATFORM_MACOS 0
#define PLATFORM_IOS 0
#define PLATFORM_WINDOWS 0
#define PLATFORM_LINUX 0

#ifdef __APPLE__
	#include <TargetConditionals.h>

	#undef PLATFORM_APPLE
	#define PLATFORM_APPLE 1

	#if TARGET_OS_OSX
		#undef PLATFORM_MACOS
		#define PLATFORM_MACOS 1
	/*#elif TARGET_OS_IOS
		#undef PLATFORM_IOS
		#define PLATFORM_IOS 1*/
	#else
		#error "Unsupported Apple platform"
	#endif
#elif defined(_WIN32)
	#undef PLATFORM_WINDOWS
	#define PLATFORM_WINDOWS 1
#elif defined(__linux__) && !defined(__ANDROID__)
	#undef PLATFORM_LINUX
	#define PLATFORM_LINUX 1
#else
	#error "Unsupported platform or missing defines"
#endif

/* Compiler detection */

#define COMPILER_CLANG 0
#define COMPILER_MSVC 0
#define COMPILER_GCC 0

#if defined(__clang__)
	#undef COMPILER_CLANG
	#define COMPILER_CLANG 1
#elif defined(_MSC_VER)
	#undef COMPILER_MSVC
	#define COMPILER_MSVC 1
#elif defined(__GNUC__)
	#undef COMPILER_GCC
	#define COMPILER_GCC 1
#else
	#error "Unsupported compiler"
#endif

/* Architecture detection */

#define ARCH_X86    0
#define ARCH_X86_64 0
#define ARCH_ARM64  0

#if defined(_M_IX86) || defined(__i386__)
	#undef ARCH_X86
	#define ARCH_X86     1
	#define POINTER_SIZE 4
	#define MAX_ALIGN    8
#elif defined(_M_X64) || defined(__amd64__)
	#undef ARCH_X86_64
	#define ARCH_X86_64  1
	#define POINTER_SIZE 8
	#define MAX_ALIGN    16
#elif defined(__aarch64__)
	#undef ARCH_ARM64
	#define ARCH_ARM64   1
	#define POINTER_SIZE 8
	#define MAX_ALIGN    16
#else
	#error "Unsupported target architecture or missing preprocessor define"
#endif

/* Compiler and architecture specific defines */

#if PLATFORM_WINDOWS
	#define EXPORT __declspec(dllexport)
	#define IMPORT __declspec(dllimport)

	#if !defined(CALL) && !defined(VARARGS_CALL)
		#if ARCH_X86
			#define STDCALL __stdcall
			#define CDECL __cdecl
			#define CALL __stdcall
			#define VARARGS_CALL __cdecl
		#else
			#define STDCALL
			#define CDECL
			#define CALL
			#define VARARGS_CALL
		#endif
	#endif
#else
	#define EXPORT __attribute__((visibility("default")))
	#define IMPORT
	#define CDECL
	#define CALL
	#define VARARGS_CALL
#endif

#ifdef __cplusplus
	#define EXTERN extern "C"
	#define BEGIN_API extern "C"{
	#define END_API }
	#ifndef INLINE
		#define INLINE inline
	#endif
#else
	#define EXTERN extern
	#define BEGIN_API
	#define END_API
	#ifndef INLINE
		#define INLINE static inline
	#endif
#endif

#if COMPILER_MSVC
	#ifdef __cplusplus
		#define FORCE_INLINE __forceinline
	#else
		#define FORCE_INLINE static __forceinline
	#endif
	#define NO_INLINE __declspec(noinline)
	#define NORETURN void __declspec(noreturn)
	#define ALIGN_TYPE(alignment) __declspec(align(alignment))
	#pragma warning(disable: 4116) /* unnamed type definition in parentheses */
	#pragma warning(disable: 4324) /* structure was padded due to alignment specifier */
#else
	#define FORCE_INLINE INLINE __attribute__((always_inline))
	#define NO_INLINE __attribute__((noinline))
	#define NORETURN void __attribute__((noreturn))
	#define ALIGN_TYPE(alignment) __attribute__((aligned(alignment)))

	_Pragma("GCC diagnostic ignored \"-Wgnu-folding-constant\"")
#endif

#ifdef _MSC_VER
	#define _CRT_SECURE_NO_WARNINGS
#endif

#if COMPILER_CLANG || COMPILER_GCC
	#define BEGIN_IGNORE_WARNINGS \
		_Pragma("GCC diagnostic push") \
		_Pragma("GCC diagnostic ignored \"-Wall\"") \
		_Pragma("GCC diagnostic ignored \"-Wextra\"") \
		_Pragma("GCC diagnostic ignored \"-Wpedantic\"") \
		/* Add common warnings here since ignoring -Wall doesn't seem to work? */ \
		_Pragma("GCC diagnostic ignored \"-Wunused-parameter\"") \
		_Pragma("GCC diagnostic ignored \"-Wunused-variable\"") \
		_Pragma("GCC diagnostic ignored \"-Wunused-function\"") \
		_Pragma("GCC diagnostic ignored \"-Woverflow\"")
	#define END_IGNORE_WARNINGS \
		_Pragma("GCC diagnostic pop")
#elif COMPILER_MSVC
	#define BEGIN_IGNORE_WARNINGS \
		_Pragma("warning(push, 0)")
	#define END_IGNORE_WARNINGS \
		_Pragma("warning pop")
#endif

/* Static assert */

#if defined(__cplusplus) && __cplusplus >= 201103L /* C++11 */
	#define STATIC_ASSERT(expr, msg) static_assert(expr, #msg)
#else
	#define STATIC_ASSERT(expr, msg) \
		struct StaticAssert ## msg{ \
			int static_assertion_failed_ ## msg : !!(expr); /* Zero width bit field to trigger error */ \
		}
#endif

/* Sized integer types */

typedef signed char    i8;
typedef unsigned char  u8;
typedef signed short   i16;
typedef unsigned short u16;
typedef signed int     i32;
typedef unsigned int   u32;

#if COMPILER_MSVC
typedef signed __int64   i64;
typedef unsigned __int64 u64;
#else
typedef signed long long   i64;
typedef unsigned long long u64;
#endif

#if POINTER_SIZE == 4
typedef i32 iptr;
typedef u32 uptr;
#elif POINTER_SIZE == 8
typedef i64 iptr;
typedef u64 uptr;
#else
	#error "Invalid pointer size"
#endif

typedef iptr isize;
typedef uptr usize;

typedef float  f32;
typedef double f64;

STATIC_ASSERT(sizeof(i8) == 1, Int8Size);
STATIC_ASSERT(sizeof(u8) == 1, UInt8Size);
STATIC_ASSERT(sizeof(i16) == 2, Int16Size);
STATIC_ASSERT(sizeof(u16) == 2, UInt16Size);
STATIC_ASSERT(sizeof(i32) == 4, Int32Size);
STATIC_ASSERT(sizeof(u32) == 4, UInt32Size);
STATIC_ASSERT(sizeof(i64) == 8, Int64Size);
STATIC_ASSERT(sizeof(u64) == 8, UInt64Size);
STATIC_ASSERT(sizeof(void*) == POINTER_SIZE, PointerSize);
STATIC_ASSERT(sizeof(iptr) == sizeof(void*), IntPtrSize);
STATIC_ASSERT(sizeof(uptr) == sizeof(void*), UIntPtrSize);
STATIC_ASSERT(sizeof(f32) == 4, F32Size);
STATIC_ASSERT(sizeof(f64) == 8, F64Size);

/* Limits */

#define I8_MIN  (-128)
#define I8_MAX  127
#define U8_MIN  0
#define U8_MAX  255
#define I16_MIN (-32768)
#define I16_MAX 32767
#define U16_MIN 0
#define U16_MAX 65535
#define I32_MIN (-2147483647 - 1) /* -1 because MSVC is retarded */
#define I32_MAX 2147483647
#define U32_MIN 0
#define U32_MAX 4294967295
#define I64_MIN (-9223372036854775808LL)
#define I64_MAX 9223372036854775807LL
#define U64_MIN 0ULL
#define U64_MAX 18446744073709551615ULL

#define F32_MIN     1.175494351e-38f
#define F32_MAX     3.402823466e+38f
#define F32_EPSILON 1.192092896e-07f
#define F64_MIN     2.2250738585072014e-308
#define F64_MAX     1.7976931348623158e+308
#define F64_EPSILON 2.2204460492503131e-016

#ifndef INF
	#ifdef INFINITY
		#define INF INFINITY
	#else
		#if COMPILER_MSVC
			#define INF ((float)(1e+300 * 1e+300))
		#else
			#define INF (1.0 / 0.0)
		#endif
	#endif
#endif

#ifndef NAN
	#if COMPILER_MSVC
		#define NAN (-(float)(INF * 0.0f))
	#else
		#define NAN (0.0 / 0.0)
	#endif
#endif

#define IS_NAN(x) ((x) != (x))

STATIC_ASSERT(IS_NAN(NAN), NaNisNaN);

/* Bool */

typedef u8  b8;
typedef u32 b32;

#ifndef __cplusplus
	#define true 1
	#define false 0
#endif

/* Enums with explicit type */

#if defined(__cplusplus) && __cplusplus >= 201103L /* C++11 */
	#define ENUM(name, type) \
		enum name : type; \
		using enum_ ## name = name; \
		enum name : type
#else
	#define ENUM(name, type) \
		typedef type enum_ ## name; \
		enum
#endif

/* Common Types */

struct string{
	const u8* Data;
	usize     Length;

#ifdef __cplusplus
	static string Create(const u8* Data, usize Length){
		string Result = {Data, Length};

		return Result;
	}
#endif
};

#define EXPAND_STRING(str) (int)(str).Length, (str).Data

#ifdef __cplusplus
	#define STR(str) string::Create(reinterpret_cast<const u8*>(str), sizeof(str) - 1)
#else
	#define STR(str) (struct string){(const u8*)(str), sizeof(str) - 1}
#endif

struct string_buffer{
	u8*   Data;
	usize Size;
	usize Used;

#ifdef __cplusplus
	static string_buffer Create(u8* Data, usize Size){
		string_buffer Result = {Data, Size, 0};

		return Result;
	}
#endif
};

#ifdef __cplusplus
	#define STR_BUFFER(buf) string_buffer::Create(buf, sizeof(buf))
#else
	#define STR_BUFFER(buf) (struct string_buffer){buf, sizeof(buf), 0}
#endif

struct vec2{
	f32 X;
	f32 Y;
};

struct vec3{
	f32 X;
	f32 Y;
	f32 Z;
};

struct vec4{
	f32 X;
	f32 Y;
	f32 Z;
	f32 W;
};

struct mat4{
	f32 M[4][4];
};

struct ALIGN_TYPE(4) rgba_color{
	u8 R;
	u8 G;
	u8 B;
	u8 A;
};

typedef void(CDECL*void_func)(void);

struct date_time{
	u16 DayOfWeek; /* Sunday = 0 */
	u16 Year;
	u16 Month;
	u16 Day;
	u16 Hour;
	u16 Minute;
	u16 Second;
	u16 Millisecond;
};

/* Misc */

#ifndef API
	#define API
#endif

#ifndef DEBUG
	#define DEBUG 0

	#ifndef NDEBUG
		#define NDEBUG
	#endif
#endif

#ifndef NULL
	#ifdef __cplusplus
		#if __cplusplus >= 201103L /* C++11 */
			#define NULL nullptr
		#else
			#define NULL 0
		#endif
	#else
		#define NULL (void*)0
	#endif
#endif

#define BIT(x) (1 << (x))

#define KILOBYTES(x) ((x) * 1024ULL)
#define MEGABYTES(x) (KILOBYTES(x) * 1024ULL)
#define GIGABYTES(x) (MEGABYTES(x) * 1024ULL)

#define STRINGIFY_HELPER(x) #x
#define STRINGIFY(x) STRINGIFY_HELPER(x)

#define CONCAT_HELPER(a, b) a ## b
#define CONCAT(a, b) CONCAT_HELPER(a, b)

#define UNUSED(x) (void)(x)

#define ARRAY_COUNT(a) (sizeof(a) / sizeof((a)[0]))

#define MIN(a, b) ((a) < (b) ? (a) : (b))
#define MAX(a, b) ((a) > (b) ? (a) : (b))

#define OFFSETOF(s, m) ((usize)&((s*)NULL)->m)
#define ALIGNOF(type) OFFSETOF(struct{ char c; type d; }, d)
#define MEMBER_SIZE(s, m) sizeof(((s*)NULL)->m)

#define IS_POW2(x) ((x) && !((x) & ((x) - 1)))
#define ALIGN_POW2(value, alignment) (((value) + (alignment) - 1) & ~((alignment) - 1))

#define MAX_PATH_LENGTH 512
#define INVALID_INDEX (-1)

/* Assert */

#ifndef ASSERT
	#if DEBUG
		#define ASSERT(expr) \
			if(!(expr)) \
				*(volatile int*)NULL = 0
	#else
		#define ASSERT(expr) (void)(0)
	#endif
#endif

/* Need to declare memset, memcpy and memmove to get rid of warning C4164: intrinsic function not declared */
#if COMPILER_MSVC && defined(NO_CRT)
void* CDECL memset(void* Dest, int Fill, usize Size);
#pragma intrinsic(memset)
void* CDECL memcpy(void* Dest, const void* Src, usize Size);
#pragma intrinsic(memcpy)
void* CDECL memmove(void* Dest, const void* Src, usize Size);
#pragma intrinsic(memmove)

#define CopyMemory(dest, src, size) memcpy(dest, src, size)
#define MoveMemory(dest, src, size) memmove(dest, src, size)
#define ZeroMemory(dest, size) memset(dest, 0, size)
#define FillMemory(dest, size, fill) memset(dest, fill, size)
#endif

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

#endif /* LEL_GLOBAL_INCLUDED */
