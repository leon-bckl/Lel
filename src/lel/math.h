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

API u32 CALL rand_u32(u32* state);
API u64 CALL rand_u64(u64* state);

API f64 CALL f64_sin(f64 x);
API f64 CALL f64_cos(f64 x);
API f64 CALL f64_tan(f64 x);
API f32 CALL f32_sqrt(f32 x);

API f32 CALL vec2_len(Vec2 v);
API f32 CALL vec3_len(Vec3 v);

API void CALL mat4_init_identity(Mat4* m);
API void CALL mat4_init_translation(Mat4* m, f32 x, f32 y, f32 z);
API void CALL mat4_init_scale(Mat4* m, f32 x, f32 y, f32 z);
API void CALL mat4_init_rotation(Mat4* m, f32 x, f32 y, f32 z);
API void CALL mat4_init_perspective(Mat4* m, f32 near, f32 far, f32 aspectRatio, f32 fov);
API void CALL mat4_init_ortho(Mat4* m, f32 near, f32 far, f32 aspectRatio);
API void CALL mat4_mul(const Mat4* a, const Mat4* b, Mat4* out);
API void CALL mat4_transform_vec4(const Mat4* m, Vec4* v);

API u32 CALL next_pow2(u32 v);
API u32 CALL prev_pow2(u32 v);
API u32 CALL nearest_pow2(u32 v);

/*
 * Inlines
 */

INLINE f64 f64_abs(f64 x){
	return x < 0 ? -x : x;
}

INLINE f64 f64_floor(f64 x){
	i64 trunc = (i64)x;
	return x < (f64)trunc ? (f64)(trunc - 1) : (f64)trunc;
}

INLINE f32 f32_mod(f32 x, f32 y){
	return x - (f32)(i64)(x / y) * y;
}

INLINE f32 to_radians(f32 degrees){
	return degrees * (f32)PI / 180.0f;
}

INLINE f32 to_degrees(f32 radians){
	return radians * 180.0f / (f32)PI;
}

/*
 * Vec2 inlines
 */

INLINE f32 vec2_len_sq(Vec2 v){
	return v.x * v.x + v.y * v.y;
}

INLINE Vec2 vec2_normalize(Vec2 v){
	f32 length = vec2_len(v);

	v.x /= length;
	v.y /= length;

	return v;
}

INLINE f32 vec2_dot(Vec2 a, Vec2 b){
	return a.x * b.x + a.y * b.y;
}

INLINE Vec2 vec2_add(Vec2 a, Vec2 b){
	a.x += b.x;
	a.y += b.y;

	return a;
}

INLINE Vec2 vec2_sub(Vec2 a, Vec2 b){
	a.x -= b.x;
	a.y -= b.y;

	return a;
}

INLINE Vec2 vec2_mul(Vec2 a, Vec2 b){
	a.x *= b.x;
	a.y *= b.y;

	return a;
}

INLINE Vec2 vec2_mul_f32(Vec2 a, f32 f){
	a.x *= f;
	a.y *= f;

	return a;
}

INLINE Vec2 vec2_div(Vec2 a, Vec2 b){
	a.x /= b.x;
	a.y /= b.y;

	return a;
}

INLINE Vec2 vec2_div_f32(Vec2 a, f32 f){
	a.x /= f;
	a.y /= f;

	return a;
}

/*
 * Vec3 inlines
 */

INLINE f32 vec3_len_sq(Vec3 v){
	return v.x * v.x + v.y * v.y + v.z * v.z;
}

INLINE Vec3 vec3_normalize(Vec3 v){
	f32 length = vec3_len(v);

	v.x /= length;
	v.y /= length;
	v.z /= length;

	return v;
}

INLINE f32 vec3_dot(Vec3 a, Vec3 b){
	return a.x * b.x + a.y * b.y + a.z * b.z;
}

INLINE Vec3 vec3_cross(Vec3 a, Vec3 b){
	Vec3 result;

	result.x = a.y * b.z - a.z * b.y;
	result.y = a.z * b.x - a.x * b.z;
	result.z = a.x * b.y - a.y * b.x;

	return result;
}

INLINE Vec3 vec3_add(Vec3 a, Vec3 b){
	a.x += b.x;
	a.y += b.y;
	a.z += b.z;

	return a;
}

INLINE Vec3 vec3_sub(Vec3 a, Vec3 b){
	a.x -= b.x;
	a.y -= b.y;
	a.z -= b.z;

	return a;
}

INLINE Vec3 vec3_mul(Vec3 a, Vec3 b){
	a.x *= b.x;
	a.y *= b.y;
	a.z *= b.z;

	return a;
}

INLINE Vec3 vec3_mul_f32(Vec3 a, f32 f){
	a.x *= f;
	a.y *= f;
	a.z *= f;

	return a;
}

INLINE Vec3 vec3_div(Vec3 a, Vec3 b){
	a.x /= b.x;
	a.y /= b.y;
	a.z /= b.z;

	return a;
}

INLINE Vec3 vec3_div_f32(Vec3 a, f32 f){
	a.x /= f;
	a.y /= f;
	a.z /= f;

	return a;
}

/*
 * Vec4 inlines
 */

INLINE Vec4 vec4_add(Vec4 a, Vec4 b){
	a.x += b.x;
	a.y += b.y;
	a.z += b.z;
	a.w += b.w;

	return a;
}

INLINE Vec4 vec4_sub(Vec4 a, Vec4 b){
	a.x -= b.x;
	a.y -= b.y;
	a.z -= b.z;
	a.w -= b.w;

	return a;
}

INLINE Vec4 vec4_mul(Vec4 a, Vec4 b){
	a.x *= b.x;
	a.y *= b.y;
	a.z *= b.z;
	a.w *= b.w;

	return a;
}

INLINE Vec4 vec4_mul_f32(Vec4 a, f32 f){
	a.x *= f;
	a.y *= f;
	a.z *= f;
	a.w *= f;

	return a;
}

INLINE Vec4 vec4_div(Vec4 a, Vec4 b){
	a.x /= b.x;
	a.y /= b.y;
	a.z /= b.z;
	a.w /= b.w;

	return a;
}

INLINE Vec4 vec4_div_f32(Vec4 a, f32 f){
	a.x /= f;
	a.y /= f;
	a.z /= f;
	a.w /= f;

	return a;
}

END_API

#endif /* LEL_MATH_H */
