#ifndef LEL_MATH_INCLUDED
#define LEL_MATH_INCLUDED

#include "global.h"

BEGIN_API

#define PI      3.141592653589793
#define HALF_PI 1.570796326794897
#define TWO_PI  6.283185307179586
#define INV_PI  0.318309886183791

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

API f64 CALL Sine(f64 X);
API f64 CALL Cosine(f64 X);

API f32 CALL Vec2Length(struct vec2 V);
API f32 CALL Vec3Length(struct vec3 V);

API void CALL Mat4InitIdentity(struct mat4* M);
API void CALL Mat4InitTranslation(struct mat4* M, f32 X, f32 Y, f32 Z);
API void CALL Mat4InitScale(struct mat4* M, f32 X, f32 Y, f32 Z);
API void CALL Mat4InitRotation(struct mat4* M, f32 X, f32 Y, f32 Z);
API void CALL Mat4InitPerspective(struct mat4* M, f32 Near, f32 Far, f32 AspectRatio, f32 FOV);
API void CALL Mat4InitOrtho(struct mat4* M, f32 Near, f32 Far, f32 AspectRatio);
API void CALL Mat4Mul(const struct mat4* A, const struct mat4* B, struct mat4* Out);
API void CALL Mat4TransformVec4(const struct mat4* M, struct vec4* V);

/*
 * Inlines
 */

INLINE u32 RandomU32(u32* State)
{
	ASSERT(*State > 0);
	u32 x = *State;
	x ^= x << 13;
	x ^= x >> 17;
	x ^= x << 5;
	*State = x;
	return x;
}

INLINE u64 Random64(u64* State)
{
	ASSERT(*State > 0);
	u64 x = *State;
	x ^= x << 13;
	x ^= x >> 7;
	x ^= x << 17;
	*State = x;
	return x;
}

INLINE f64 Abs(f64 X){
	return X < 0 ? -X : X;
}

INLINE f64 Floor(f64 X){
	i64 Trunc = (i64)X;
	return X < (f64)Trunc ? (f64)(Trunc - 1) : (f64)Trunc;
}

INLINE u32 NextPowerOfTwo(u32 V){
	V--;
	V |= V >> 1;
	V |= V >> 2;
	V |= V >> 4;
	V |= V >> 8;
	V |= V >> 16;
	V++;

	return V + (V == 0);
}

INLINE u32 PreviousPowerOfTwo(u32 V){
	V = NextPowerOfTwo(V);

	if(V != 1) /* We don't want this to create super high values when v == 1 */
		V >>= 1;

	return V;
}

INLINE u32 NearestPowerOfTwo(u32 V){
	u32 a = PreviousPowerOfTwo(V);
	u32 b = NextPowerOfTwo(V);

	return (V - a) < (b - V) ? a : b;
}

INLINE f32 FMod(f32 X, f32 Y){
	return X - (f32)(i64)(X / Y) * Y;
}

INLINE f32 ToRadians(f32 Degrees){
	return Degrees * (f32)PI / 180.0f;
}

INLINE f32 ToDegrees(f32 Radians){
	return Radians * 180.0f / (f32)PI;
}

/*
 * Vec2 inlines
 */

INLINE f32 Vec2LengthSquared(struct vec2 v){
	return v.X * v.X + v.Y * v.Y;
}

INLINE struct vec2 Vec2Normalize(struct vec2 v){
	f32 length = Vec2Length(v);

	v.X /= length;
	v.Y /= length;

	return v;
}

INLINE f32 Vec2Dot(struct vec2 a, struct vec2 b){
	return a.X * b.X + a.Y * b.Y;
}

INLINE struct vec2 Vec2Add(struct vec2 a, struct vec2 b){
	a.X += b.X;
	a.Y += b.Y;

	return a;
}

INLINE struct vec2 Vec2Sub(struct vec2 a, struct vec2 b){
	a.X -= b.X;
	a.Y -= b.Y;

	return a;
}

INLINE struct vec2 Vec2Mul(struct vec2 a, struct vec2 b){
	a.X *= b.X;
	a.Y *= b.Y;

	return a;
}

INLINE struct vec2 Vec2Mulf32(struct vec2 a, f32 f){
	a.X *= f;
	a.Y *= f;

	return a;
}

INLINE struct vec2 Vec2Div(struct vec2 a, struct vec2 b){
	a.X /= b.X;
	a.Y /= b.Y;

	return a;
}

INLINE struct vec2 Vec2Divf32(struct vec2 a, f32 f){
	a.X /= f;
	a.Y /= f;

	return a;
}

/*
 * Vec3 inlines
 */

INLINE f32 Vec3LengthSquared(struct vec3 v){
	return v.X * v.X + v.Y * v.Y + v.Z * v.Z;
}

INLINE struct vec3 Vec3Normalize(struct vec3 v){
	f32 length = Vec3Length(v);

	v.X /= length;
	v.Y /= length;
	v.Z /= length;

	return v;
}

INLINE f32 Vec3Dot(struct vec3 a, struct vec3 b){
	return a.X * b.X + a.Y * b.Y + a.Z * b.Z;
}

INLINE struct vec3 Vec3Cross(struct vec3 a, struct vec3 b){
	struct vec3 result;

	result.X = a.Y * b.Z - a.Z * b.Y;
	result.Y = a.Z * b.X - a.X * b.Z;
	result.Z = a.X * b.Y - a.Y * b.X;

	return result;
}

INLINE struct vec3 Vec3Add(struct vec3 a, struct vec3 b){
	a.X += b.X;
	a.Y += b.Y;
	a.Z += b.Z;

	return a;
}

INLINE struct vec3 Vec3Sub(struct vec3 a, struct vec3 b){
	a.X -= b.X;
	a.Y -= b.Y;
	a.Z -= b.Z;

	return a;
}

INLINE struct vec3 Vec3Mul(struct vec3 a, struct vec3 b){
	a.X *= b.X;
	a.Y *= b.Y;
	a.Z *= b.Z;

	return a;
}

INLINE struct vec3 Vec3MulFloat(struct vec3 a, f32 f){
	a.X *= f;
	a.Y *= f;
	a.Z *= f;

	return a;
}

INLINE struct vec3 Vec3Div(struct vec3 a, struct vec3 b){
	a.X /= b.X;
	a.Y /= b.Y;
	a.Z /= b.Z;

	return a;
}

INLINE struct vec3 Vec3DivFloat(struct vec3 a, f32 f){
	a.X /= f;
	a.Y /= f;
	a.Z /= f;

	return a;
}

/*
 * Vec4 inlines
 */

INLINE struct vec4 Vec4Add(struct vec4 a, struct vec4 b){
	a.X += b.X;
	a.Y += b.Y;
	a.Z += b.Z;
	a.W += b.W;

	return a;
}

INLINE struct vec4 Vec4Sub(struct vec4 a, struct vec4 b){
	a.X -= b.X;
	a.Y -= b.Y;
	a.Z -= b.Z;
	a.W -= b.W;

	return a;
}

INLINE struct vec4 Vec4Mul(struct vec4 a, struct vec4 b){
	a.X *= b.X;
	a.Y *= b.Y;
	a.Z *= b.Z;
	a.W *= b.W;

	return a;
}

INLINE struct vec4 Vec4MulFloat(struct vec4 a, f32 f){
	a.X *= f;
	a.Y *= f;
	a.Z *= f;
	a.W *= f;

	return a;
}

INLINE struct vec4 Vec4Div(struct vec4 a, struct vec4 b){
	a.X /= b.X;
	a.Y /= b.Y;
	a.Z /= b.Z;
	a.W /= b.W;

	return a;
}

INLINE struct vec4 Vec4DivFloat(struct vec4 a, f32 f){
	a.X /= f;
	a.Y /= f;
	a.Z /= f;
	a.W /= f;

	return a;
}

END_API

#endif /* LEL_MATH_INCLUDED */
