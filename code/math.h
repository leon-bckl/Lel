#ifndef LEL_MATH_INCLUDED
#define LEL_MATH_INCLUDED

#include "global.h"

BEGIN_API

#define PI      3.141592653589793
#define HALF_PI 1.570796326794897
#define TWO_PI  6.283185307179586
#define INV_PI  0.318309886183791

float Vec2Length(struct vec2 V);
float Vec3Length(struct vec3 V);

void IdentityMatrix(struct mat4* M);
void TranslationMatrix(struct mat4* M, float X, float Y, float Z);
void ScaleMatrix(struct mat4* M, float X, float Y, float Z);
void RotationMatrix(struct mat4* M, float X, float Y, float Z);
void PerspectiveMatrix(struct mat4* M, float Near, float Far, float AspectRatio, float FOV);
void MultiplyMatrices(const struct mat4* A, const struct mat4* B, struct mat4* Out);
void TransformVec4(const struct mat4* M, struct vec4* V);

/*
 * Inlines
 */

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

	if(V != 1) // We don't want this to create super high values when v == 1
		V >>= 1;

	return V;
}

INLINE u32 NearestPowerOfTwo(u32 V){
	u32 a = PreviousPowerOfTwo(V);
	u32 b = NextPowerOfTwo(V);

	return (V - a) < (b - V) ? a : b;
}

INLINE float FMod(float X, float Y){
	return X - (i64)(X / Y) * Y;
}

INLINE float ToRadians(float Degrees){
	return Degrees * (float)PI / 180.0f;
}

INLINE float ToDegrees(float Radians){
	return Radians * 180.0f / (float)PI;
}

/*
 * Vec2 inlines
 */

INLINE float Vec2LengthSquared(struct vec2 v){
	return v.X * v.X + v.Y * v.Y;
}

INLINE struct vec2 NormalizeVec2(struct vec2 v){
	float length = Vec2Length(v);

	v.X /= length;
	v.Y /= length;

	return v;
}

INLINE float Vec2Dot(struct vec2 a, struct vec2 b){
	return a.X * b.X + a.Y * b.Y;
}

INLINE struct vec2 AddVec2(struct vec2 a, struct vec2 b){
	a.X += b.X;
	a.Y += b.Y;

	return a;
}

INLINE struct vec2 SubtractVec2(struct vec2 a, struct vec2 b){
	a.X -= b.X;
	a.Y -= b.Y;

	return a;
}

INLINE struct vec2 MultiplyVec2(struct vec2 a, struct vec2 b){
	a.X *= b.X;
	a.Y *= b.Y;

	return a;
}

INLINE struct vec2 MultiplyVec2Float(struct vec2 a, float f){
	a.X *= f;
	a.Y *= f;

	return a;
}

INLINE struct vec2 DivideVec2(struct vec2 a, struct vec2 b){
	a.X /= b.X;
	a.Y /= b.Y;

	return a;
}

INLINE struct vec2 DivideVec2Float(struct vec2 a, float f){
	a.X /= f;
	a.Y /= f;

	return a;
}

/*
 * Vec3 inlines
 */

INLINE float Vec3LengthSquared(struct vec3 v){
	return v.X * v.X + v.Y * v.Y + v.Z * v.Z;
}

INLINE struct vec3 NormalizeVec3(struct vec3 v){
	float length = Vec3Length(v);

	v.X /= length;
	v.Y /= length;
	v.Z /= length;

	return v;
}

INLINE float Vec3Dot(struct vec3 a, struct vec3 b){
	return a.X * b.X + a.Y * b.Y + a.Z * b.Z;
}

INLINE struct vec3 Vec3Cross(struct vec3 a, struct vec3 b){
	struct vec3 result;

	result.X = a.Y * b.Z - a.Z * b.Y;
	result.Y = a.Z * b.X - a.X * b.Z;
	result.Z = a.X * b.Y - a.Y * b.X;

	return result;
}

INLINE struct vec3 AddVec3(struct vec3 a, struct vec3 b){
	a.X += b.X;
	a.Y += b.Y;
	a.Z += b.Z;

	return a;
}

INLINE struct vec3 SubtractVec3(struct vec3 a, struct vec3 b){
	a.X -= b.X;
	a.Y -= b.Y;
	a.Z -= b.Z;

	return a;
}

INLINE struct vec3 MultiplyVec3(struct vec3 a, struct vec3 b){
	a.X *= b.X;
	a.Y *= b.Y;
	a.Z *= b.Z;

	return a;
}

INLINE struct vec3 MultiplyVec3Float(struct vec3 a, float f){
	a.X *= f;
	a.Y *= f;
	a.Z *= f;

	return a;
}

INLINE struct vec3 DivideVec3(struct vec3 a, struct vec3 b){
	a.X /= b.X;
	a.Y /= b.Y;
	a.Z /= b.Z;

	return a;
}

INLINE struct vec3 DivideVec3Float(struct vec3 a, float f){
	a.X /= f;
	a.Y /= f;
	a.Z /= f;

	return a;
}

/*
 * Vec4 inlines
 */

INLINE struct vec4 AddVec4(struct vec4 a, struct vec4 b){
	a.X += b.X;
	a.Y += b.Y;
	a.Z += b.Z;
	a.W += b.W;

	return a;
}

INLINE struct vec4 SubtractVec4(struct vec4 a, struct vec4 b){
	a.X -= b.X;
	a.Y -= b.Y;
	a.Z -= b.Z;
	a.W -= b.W;

	return a;
}

INLINE struct vec4 MultiplyVec4(struct vec4 a, struct vec4 b){
	a.X *= b.X;
	a.Y *= b.Y;
	a.Z *= b.Z;
	a.W *= b.W;

	return a;
}

INLINE struct vec4 MultiplyVec4Float(struct vec4 a, float f){
	a.X *= f;
	a.Y *= f;
	a.Z *= f;
	a.W *= f;

	return a;
}

INLINE struct vec4 DivideVec4(struct vec4 a, struct vec4 b){
	a.X /= b.X;
	a.Y /= b.Y;
	a.Z /= b.Z;
	a.W /= b.W;

	return a;
}

INLINE struct vec4 DivideVec4Float(struct vec4 a, float f){
	a.X /= f;
	a.Y /= f;
	a.Z /= f;
	a.W /= f;

	return a;
}

END_API

#endif // LEL_MATH_INCLUDED
