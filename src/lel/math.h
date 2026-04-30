#ifndef LEL_MATH_H
#define LEL_MATH_H

#include "global.h"

BEGIN_API

#define PI      3.141592653589793
#define HALF_PI 1.570796326794897
#define TWO_PI  6.283185307179586
#define INV_PI  0.318309886183791

typedef struct Vec2{
	f32 x;
	f32 y;
} Vec2;

typedef struct Vec3{
	f32 x;
	f32 y;
	f32 z;
} Vec3;

typedef struct Vec4{
	f32 x;
	f32 y;
	f32 z;
	f32 w;
} Vec4;

typedef struct Mat4{
	f32 m[4][4];
} Mat4;

API u32 CALL RandomU32(u32* state);
API u64 CALL Random64(u64* state);

API f64 CALL Sine(f64 x);
API f64 CALL Cosine(f64 x);

API f32 CALL Vec2Length(Vec2 v);
API f32 CALL Vec3Length(Vec3 v);

API void CALL Mat4InitIdentity(Mat4* m);
API void CALL Mat4InitTranslation(Mat4* m, f32 x, f32 y, f32 z);
API void CALL Mat4InitScale(Mat4* m, f32 x, f32 y, f32 z);
API void CALL Mat4InitRotation(Mat4* m, f32 x, f32 y, f32 z);
API void CALL Mat4InitPerspective(Mat4* m, f32 near, f32 far, f32 aspectRatio, f32 fov);
API void CALL Mat4InitOrtho(Mat4* m, f32 near, f32 far, f32 aspectRatio);
API void CALL Mat4Mul(const Mat4* a, const Mat4* b, Mat4* out);
API void CALL Mat4TransformVec4(const Mat4* m, Vec4* v);

API u32 CALL NextPowerOfTwo(u32 v);
API u32 CALL PreviousPowerOfTwo(u32 v);
API u32 CALL NearestPowerOfTwo(u32 v);

/*
 * Inlines
 */

INLINE f64 Abs(f64 x){
	return x < 0 ? -x : x;
}

INLINE f64 Floor(f64 x){
	i64 trunc = (i64)x;
	return x < (f64)trunc ? (f64)(trunc - 1) : (f64)trunc;
}

INLINE f32 FMod(f32 x, f32 y){
	return x - (f32)(i64)(x / y) * y;
}

INLINE f32 ToRadians(f32 degrees){
	return degrees * (f32)PI / 180.0f;
}

INLINE f32 ToDegrees(f32 radians){
	return radians * 180.0f / (f32)PI;
}

/*
 * Vec2 inlines
 */

INLINE f32 Vec2LengthSquared(Vec2 v){
	return v.x * v.x + v.y * v.y;
}

INLINE Vec2 Vec2Normalize(Vec2 v){
	f32 length = Vec2Length(v);

	v.x /= length;
	v.y /= length;

	return v;
}

INLINE f32 Vec2Dot(Vec2 a, Vec2 b){
	return a.x * b.x + a.y * b.y;
}

INLINE Vec2 Vec2Add(Vec2 a, Vec2 b){
	a.x += b.x;
	a.y += b.y;

	return a;
}

INLINE Vec2 Vec2Sub(Vec2 a, Vec2 b){
	a.x -= b.x;
	a.y -= b.y;

	return a;
}

INLINE Vec2 Vec2Mul(Vec2 a, Vec2 b){
	a.x *= b.x;
	a.y *= b.y;

	return a;
}

INLINE Vec2 Vec2Mulf32(Vec2 a, f32 f){
	a.x *= f;
	a.y *= f;

	return a;
}

INLINE Vec2 Vec2Div(Vec2 a, Vec2 b){
	a.x /= b.x;
	a.y /= b.y;

	return a;
}

INLINE Vec2 Vec2Divf32(Vec2 a, f32 f){
	a.x /= f;
	a.y /= f;

	return a;
}

/*
 * Vec3 inlines
 */

INLINE f32 Vec3LengthSquared(Vec3 v){
	return v.x * v.x + v.y * v.y + v.z * v.z;
}

INLINE Vec3 Vec3Normalize(Vec3 v){
	f32 length = Vec3Length(v);

	v.x /= length;
	v.y /= length;
	v.z /= length;

	return v;
}

INLINE f32 Vec3Dot(Vec3 a, Vec3 b){
	return a.x * b.x + a.y * b.y + a.z * b.z;
}

INLINE Vec3 Vec3Cross(Vec3 a, Vec3 b){
	Vec3 result;

	result.x = a.y * b.z - a.z * b.y;
	result.y = a.z * b.x - a.x * b.z;
	result.z = a.x * b.y - a.y * b.x;

	return result;
}

INLINE Vec3 Vec3Add(Vec3 a, Vec3 b){
	a.x += b.x;
	a.y += b.y;
	a.z += b.z;

	return a;
}

INLINE Vec3 Vec3Sub(Vec3 a, Vec3 b){
	a.x -= b.x;
	a.y -= b.y;
	a.z -= b.z;

	return a;
}

INLINE Vec3 Vec3Mul(Vec3 a, Vec3 b){
	a.x *= b.x;
	a.y *= b.y;
	a.z *= b.z;

	return a;
}

INLINE Vec3 Vec3MulF32(Vec3 a, f32 f){
	a.x *= f;
	a.y *= f;
	a.z *= f;

	return a;
}

INLINE Vec3 Vec3Div(Vec3 a, Vec3 b){
	a.x /= b.x;
	a.y /= b.y;
	a.z /= b.z;

	return a;
}

INLINE Vec3 Vec3DivF32(Vec3 a, f32 f){
	a.x /= f;
	a.y /= f;
	a.z /= f;

	return a;
}

/*
 * Vec4 inlines
 */

INLINE Vec4 Vec4Add(Vec4 a, Vec4 b){
	a.x += b.x;
	a.y += b.y;
	a.z += b.z;
	a.w += b.w;

	return a;
}

INLINE Vec4 Vec4Sub(Vec4 a, Vec4 b){
	a.x -= b.x;
	a.y -= b.y;
	a.z -= b.z;
	a.w -= b.w;

	return a;
}

INLINE Vec4 Vec4Mul(Vec4 a, Vec4 b){
	a.x *= b.x;
	a.y *= b.y;
	a.z *= b.z;
	a.w *= b.w;

	return a;
}

INLINE Vec4 Vec4MulF32(Vec4 a, f32 f){
	a.x *= f;
	a.y *= f;
	a.z *= f;
	a.w *= f;

	return a;
}

INLINE Vec4 Vec4Div(Vec4 a, Vec4 b){
	a.x /= b.x;
	a.y /= b.y;
	a.z /= b.z;
	a.w /= b.w;

	return a;
}

INLINE Vec4 Vec4DivF32(Vec4 a, f32 f){
	a.x /= f;
	a.y /= f;
	a.z /= f;
	a.w /= f;

	return a;
}

END_API

#endif /* LEL_MATH_H */
