#include "math.h"

f32 SquareRoot(f32 X)
{
	u32 i = *(u32*)&X;

	i  += 127 << 23;
	i >>= 1;

	return *(f32*)&i;
}

/*
 * Math interface
 */

u32 CALL RandomU32(u32* State)
{
	ASSERT(*State > 0);
	u32 x = *State;
	x ^= x << 13;
	x ^= x >> 17;
	x ^= x << 5;
	*State = x;
	return x;
}

u64 CALL Random64(u64* State)
{
	ASSERT(*State > 0);
	u64 x = *State;
	x ^= x << 13;
	x ^= x >> 7;
	x ^= x << 17;
	*State = x;
	return x;
}

f64 CALL Sine(f64 X)
{
	return Cosine(X - HALF_PI);
}

f64 CALL Cosine(f64 X)
{
	if(X > PI)
	{
		const u32 NumPi = (u32)(X / (PI * 2));
		X -= NumPi * PI * 2;
	}

	if(X < -PI)
	{
		const u32 NumPi = (u32)(X / (-PI * 2));
		X += NumPi * -PI * 2;
	}

	const f64 tp = 1.0 / (2.0 * PI);
	X *= tp;
	X -= 0.25 + Floor(X + 0.25);
	X *= 16.0 * (Abs(X) - 0.5);
	X += 0.225 * X * (Abs(X) - 1.0);

	return X;
}

f64 CALL Tangent(f64 X)
{
	if(X > HALF_PI)
	{
		const u32 NumPi = (u32)(X / PI);
		X -= NumPi * PI;
	}

	if(X < -HALF_PI)
	{
		const u32 NumPi = (u32)(X / -PI);
		X -= NumPi * -PI;
	}

	f64 Result = X;
	f64 Term = X;
	f64 Denominator = 1.0;

	while(Abs(Term) > 1e-10)
	{
		Denominator += 2.0;
		Term = Term * (-X * X) / Denominator;
		Result += Term;
	}

	return Result;
}

f32 CALL Vec2Length(struct vec2 V)
{
	return SquareRoot(V.X * V.X + V.Y * V.Y);
}

f32 CALL Vec3Length(struct vec3 V)
{
	return SquareRoot(V.X * V.X + V.Y * V.Y + V.Z * V.Z);
}

void CALL Mat4InitIdentity(struct mat4* M)
{
	M->M[0][0] = 1.0f; M->M[1][0] = 0.0f; M->M[2][0] = 0.0f; M->M[3][0] = 0.0f;
	M->M[0][1] = 0.0f; M->M[1][1] = 1.0f; M->M[2][1] = 0.0f; M->M[3][1] = 0.0f;
	M->M[0][2] = 0.0f; M->M[1][2] = 0.0f; M->M[2][2] = 1.0f; M->M[3][2] = 0.0f;
	M->M[0][3] = 0.0f; M->M[1][3] = 0.0f; M->M[2][3] = 0.0f; M->M[3][3] = 1.0f;
}

void CALL Mat4InitTranslation(struct mat4* M, f32 X, f32 Y, f32 Z)
{
	M->M[0][0] = 1.0f; M->M[1][0] = 0.0f; M->M[2][0] = 0.0f; M->M[3][0] = X;
	M->M[0][1] = 0.0f; M->M[1][1] = 1.0f; M->M[2][1] = 0.0f; M->M[3][1] = Y;
	M->M[0][2] = 0.0f; M->M[1][2] = 0.0f; M->M[2][2] = 1.0f; M->M[3][2] = Z;
	M->M[0][3] = 0.0f; M->M[1][3] = 0.0f; M->M[2][3] = 0.0f; M->M[3][3] = 1.0f;
}

void CALL Mat4InitScale(struct mat4* M, f32 X, f32 Y, f32 Z)
{
	M->M[0][0] = X;    M->M[1][0] = 0.0f; M->M[2][0] = 0.0f; M->M[3][0] = 0.0f;
	M->M[0][1] = 0.0f; M->M[1][1] = Y;    M->M[2][1] = 0.0f; M->M[3][1] = 0.0f;
	M->M[0][2] = 0.0f; M->M[1][2] = 0.0f; M->M[2][2] = Z;    M->M[3][2] = 0.0f;
	M->M[0][3] = 0.0f; M->M[1][3] = 0.0f; M->M[2][3] = 0.0f; M->M[3][3] = 1.0f;
}

void CALL Mat4InitRotation(struct mat4* M, f32 X, f32 Y, f32 Z)
{
	struct mat4 Tmp;
	const f32 XRad = ToRadians(X);
	const f32 SinX = (f32)Sine(XRad);
	const f32 CosX = (f32)Cosine(XRad);
	const f32 YRad = ToRadians(Y);
	const f32 SinY = (f32)Sine(YRad);
	const f32 CosY = (f32)Cosine(YRad);
	const f32 ZRad = ToRadians(Z);
	const f32 SinZ = (f32)Sine(ZRad);
	const f32 CosZ = (f32)Cosine(ZRad);

	M->M[0][0] = 1.0f; M->M[1][0] = 0.0f;  M->M[2][0] = 0.0f; M->M[3][0] = 0.0f;
	M->M[0][1] = 0.0f; M->M[1][1] = CosX;  M->M[2][1] = SinX; M->M[3][1] = 0.0f;
	M->M[0][2] = 0.0f; M->M[1][2] = -SinX; M->M[2][2] = CosX; M->M[3][2] = 0.0f;
	M->M[0][3] = 0.0f; M->M[1][3] = 0.0f;  M->M[2][3] = 0.0f; M->M[3][3] = 1.0f;

	Tmp.M[0][0] = CosY;  Tmp.M[1][0] = 0.0f; Tmp.M[2][0] = SinY; Tmp.M[3][0] = 0.0f;
	Tmp.M[0][1] = 0.0f;  Tmp.M[1][1] = 1.0f; Tmp.M[2][1] = 0.0f; Tmp.M[3][1] = 0.0f;
	Tmp.M[0][2] = -SinY; Tmp.M[1][2] = 0.0f; Tmp.M[2][2] = CosY; Tmp.M[3][2] = 0.0f;
	Tmp.M[0][3] = 0.0f;  Tmp.M[1][3] = 0.0f; Tmp.M[2][3] = 0.0f; Tmp.M[3][3] = 1.0f;

	Mat4Mul(M, &Tmp, M);

	Tmp.M[0][0] = CosZ; Tmp.M[1][0] = -SinZ; Tmp.M[2][0] = 0.0f; Tmp.M[3][0] = 0.0f;
	Tmp.M[0][1] = SinZ; Tmp.M[1][1] = CosZ;  Tmp.M[2][1] = 0.0f; Tmp.M[3][1] = 0.0f;
	Tmp.M[0][2] = 0.0f; Tmp.M[1][2] = 0.0f;  Tmp.M[2][2] = 1.0f; Tmp.M[3][2] = 0.0f;
	Tmp.M[0][3] = 0.0f; Tmp.M[1][3] = 0.0f;  Tmp.M[2][3] = 0.0f; Tmp.M[3][3] = 1.0f;

	Mat4Mul(M, &Tmp, M);
}

void CALL Mat4InitPerspective(struct mat4* M, f32 Near, f32 Far, f32 AspectRatio, f32 FOV)
{
	const f32 S = 1.0f / (f32)Tangent(ToRadians(FOV / 2.0f));
	const f32 Range = Far - Near;

	M->M[0][0] = S / AspectRatio; M->M[1][0] = 0.0f; M->M[2][0] = 0.0f;        M->M[3][0] = 0.0f;
	M->M[0][1] = 0.0f;            M->M[1][1] = S;    M->M[2][1] = 0.0f;        M->M[3][1] = 0.0f;
	M->M[0][2] = 0.0f;            M->M[1][2] = 0.0f; M->M[2][2] = Far / Range; M->M[3][2] = Near * Far / Range;
	M->M[0][3] = 0.0f;            M->M[1][3] = 0.0f; M->M[2][3] = -1.0f;       M->M[3][3] = 0.0f;
}

void CALL Mat4InitOrtho(struct mat4* M, f32 Near, f32 Far, f32 AspectRatio)
{
	const f32 Range = Far - Near;

	M->M[0][0] = 2.0f / AspectRatio; M->M[1][0] = 0.0f; M->M[2][0] = 0.0f;       M->M[3][0] = 0.0f;
	M->M[0][1] = 0.0f;               M->M[1][1] = 2.0f; M->M[2][1] = 0.0f;       M->M[3][1] = 0.0f;
	M->M[0][2] = 0.0f;               M->M[1][2] = 0.0f; M->M[2][2] = -2 / Range; M->M[3][2] = -(Near + Far) / Range;
	M->M[0][3] = 0.0f;               M->M[1][3] = 0.0f; M->M[2][3] = 0.0f;       M->M[3][3] = 1.0f;
}

void CALL Mat4Mul(const struct mat4* A, const struct mat4* B, struct mat4* Out)
{
	struct mat4 Result;

	for(int j = 0; j < 4; ++j)
	{
		for(int i = 0; i < 4; ++i)
		{
			Result.M[i][j] = A->M[0][j] * B->M[i][0] +
			                 A->M[1][j] * B->M[i][1] +
			                 A->M[2][j] * B->M[i][2] +
			                 A->M[3][j] * B->M[i][3];
		}
	}

	*Out = Result;
}

void CALL Mat4TransformVec4(const struct mat4* M, struct vec4* V)
{
	struct vec4 T = *V;

	V->X = T.X * M->M[0][0] + T.Y * M->M[1][0] + T.Z * M->M[2][0] + T.W * M->M[3][0];
	V->Y = T.X * M->M[0][1] + T.Y * M->M[1][1] + T.Z * M->M[2][1] + T.W * M->M[3][1];
	V->Z = T.X * M->M[0][2] + T.Y * M->M[1][2] + T.Z * M->M[2][2] + T.W * M->M[3][2];
	V->W = T.X * M->M[0][3] + T.Y * M->M[1][3] + T.Z * M->M[2][3] + T.W * M->M[3][3];
}

u32 CALL NextPowerOfTwo(u32 V)
{
	V--;
	V |= V >> 1;
	V |= V >> 2;
	V |= V >> 4;
	V |= V >> 8;
	V |= V >> 16;
	V++;

	return V + (V == 0);
}

u32 CALL PreviousPowerOfTwo(u32 V)
{
	V = NextPowerOfTwo(V);

	if(V != 1) /* We don't want this to create super high values when v == 1 */
		V >>= 1;

	return V;
}

u32 CALL NearestPowerOfTwo(u32 V)
{
	u32 a = PreviousPowerOfTwo(V);
	u32 b = NextPowerOfTwo(V);

	return (V - a) < (b - V) ? a : b;
}
