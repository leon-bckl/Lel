#include "math.h"

f32 SquareRoot(f32 x)
{
	u32 i = *(u32*)&x;

	i  += 127 << 23;
	i >>= 1;

	return *(f32*)&i;
}

/*
 * Math interface
 */

u32 CALL RandomU32(u32* state)
{
	ASSERT(*state > 0);
	u32 x = *state;
	x ^= x << 13;
	x ^= x >> 17;
	x ^= x << 5;
	*state = x;
	return x;
}

u64 CALL Random64(u64* state)
{
	ASSERT(*state > 0);
	u64 x = *state;
	x ^= x << 13;
	x ^= x >> 7;
	x ^= x << 17;
	*state = x;
	return x;
}

f64 CALL Sine(f64 x)
{
	return Cosine(x - HALF_PI);
}

f64 CALL Cosine(f64 x)
{
	if(x > PI)
	{
		const u32 numPi = (u32)(x / (PI * 2));
		x -= numPi * PI * 2;
	}

	if(x < -PI)
	{
		const u32 numPi = (u32)(x / (-PI * 2));
		x += numPi * -PI * 2;
	}

	const f64 tp = 1.0 / (2.0 * PI);
	x *= tp;
	x -= 0.25 + Floor(x + 0.25);
	x *= 16.0 * (Abs(x) - 0.5);
	x += 0.225 * x * (Abs(x) - 1.0);

	return x;
}

f64 CALL Tangent(f64 x)
{
	if(x > HALF_PI)
	{
		const u32 numPi = (u32)(x / PI);
		x -= numPi * PI;
	}

	if(x < -HALF_PI)
	{
		const u32 numPi = (u32)(x / -PI);
		x -= numPi * -PI;
	}

	f64 result = x;
	f64 term = x;
	f64 denominator = 1.0;

	while(Abs(term) > 1e-10)
	{
		denominator += 2.0;
		term = term * (-x * x) / denominator;
		result += term;
	}

	return result;
}

f32 CALL Vec2Length(Vec2 v)
{
	return SquareRoot(v.x * v.x + v.y * v.y);
}

f32 CALL Vec3Length(Vec3 v)
{
	return SquareRoot(v.x * v.x + v.y * v.y + v.z * v.z);
}

void CALL Mat4InitIdentity(Mat4* m)
{
	m->m[0][0] = 1.0f; m->m[1][0] = 0.0f; m->m[2][0] = 0.0f; m->m[3][0] = 0.0f;
	m->m[0][1] = 0.0f; m->m[1][1] = 1.0f; m->m[2][1] = 0.0f; m->m[3][1] = 0.0f;
	m->m[0][2] = 0.0f; m->m[1][2] = 0.0f; m->m[2][2] = 1.0f; m->m[3][2] = 0.0f;
	m->m[0][3] = 0.0f; m->m[1][3] = 0.0f; m->m[2][3] = 0.0f; m->m[3][3] = 1.0f;
}

void CALL Mat4InitTranslation(Mat4* m, f32 x, f32 y, f32 z)
{
	m->m[0][0] = 1.0f; m->m[1][0] = 0.0f; m->m[2][0] = 0.0f; m->m[3][0] = x;
	m->m[0][1] = 0.0f; m->m[1][1] = 1.0f; m->m[2][1] = 0.0f; m->m[3][1] = y;
	m->m[0][2] = 0.0f; m->m[1][2] = 0.0f; m->m[2][2] = 1.0f; m->m[3][2] = z;
	m->m[0][3] = 0.0f; m->m[1][3] = 0.0f; m->m[2][3] = 0.0f; m->m[3][3] = 1.0f;
}

void CALL Mat4InitScale(Mat4* m, f32 x, f32 y, f32 z)
{
	m->m[0][0] = x;    m->m[1][0] = 0.0f; m->m[2][0] = 0.0f; m->m[3][0] = 0.0f;
	m->m[0][1] = 0.0f; m->m[1][1] = y;    m->m[2][1] = 0.0f; m->m[3][1] = 0.0f;
	m->m[0][2] = 0.0f; m->m[1][2] = 0.0f; m->m[2][2] = z;    m->m[3][2] = 0.0f;
	m->m[0][3] = 0.0f; m->m[1][3] = 0.0f; m->m[2][3] = 0.0f; m->m[3][3] = 1.0f;
}

void CALL Mat4InitRotation(Mat4* m, f32 x, f32 y, f32 z)
{
	Mat4 tmp;
	const f32 xRad = ToRadians(x);
	const f32 sinX = (f32)Sine(xRad);
	const f32 cosX = (f32)Cosine(xRad);
	const f32 yRad = ToRadians(y);
	const f32 sinY = (f32)Sine(yRad);
	const f32 cosY = (f32)Cosine(yRad);
	const f32 zRad = ToRadians(z);
	const f32 sinZ = (f32)Sine(zRad);
	const f32 cosZ = (f32)Cosine(zRad);

	m->m[0][0] = 1.0f; m->m[1][0] = 0.0f;  m->m[2][0] = 0.0f; m->m[3][0] = 0.0f;
	m->m[0][1] = 0.0f; m->m[1][1] = cosX;  m->m[2][1] = sinX; m->m[3][1] = 0.0f;
	m->m[0][2] = 0.0f; m->m[1][2] = -sinX; m->m[2][2] = cosX; m->m[3][2] = 0.0f;
	m->m[0][3] = 0.0f; m->m[1][3] = 0.0f;  m->m[2][3] = 0.0f; m->m[3][3] = 1.0f;

	tmp.m[0][0] = cosY;  tmp.m[1][0] = 0.0f; tmp.m[2][0] = sinY; tmp.m[3][0] = 0.0f;
	tmp.m[0][1] = 0.0f;  tmp.m[1][1] = 1.0f; tmp.m[2][1] = 0.0f; tmp.m[3][1] = 0.0f;
	tmp.m[0][2] = -sinY; tmp.m[1][2] = 0.0f; tmp.m[2][2] = cosY; tmp.m[3][2] = 0.0f;
	tmp.m[0][3] = 0.0f;  tmp.m[1][3] = 0.0f; tmp.m[2][3] = 0.0f; tmp.m[3][3] = 1.0f;

	Mat4Mul(m, &tmp, m);

	tmp.m[0][0] = cosZ; tmp.m[1][0] = -sinZ; tmp.m[2][0] = 0.0f; tmp.m[3][0] = 0.0f;
	tmp.m[0][1] = sinZ; tmp.m[1][1] = cosZ;  tmp.m[2][1] = 0.0f; tmp.m[3][1] = 0.0f;
	tmp.m[0][2] = 0.0f; tmp.m[1][2] = 0.0f;  tmp.m[2][2] = 1.0f; tmp.m[3][2] = 0.0f;
	tmp.m[0][3] = 0.0f; tmp.m[1][3] = 0.0f;  tmp.m[2][3] = 0.0f; tmp.m[3][3] = 1.0f;

	Mat4Mul(m, &tmp, m);
}

void CALL Mat4InitPerspective(Mat4* m, f32 near, f32 far, f32 aspectRatio, f32 fov)
{
	const f32 s = 1.0f / (f32)Tangent(ToRadians(fov / 2.0f));
	const f32 range = far - near;

	m->m[0][0] = s / aspectRatio; m->m[1][0] = 0.0f; m->m[2][0] = 0.0f;         m->m[3][0] = 0.0f;
	m->m[0][1] = 0.0f;            m->m[1][1] = s;    m->m[2][1] = 0.0f;         m->m[3][1] = 0.0f;
	m->m[0][2] = 0.0f;            m->m[1][2] = 0.0f; m->m[2][2] = far / range;  m->m[3][2] = near * far / range;
	m->m[0][3] = 0.0f;            m->m[1][3] = 0.0f; m->m[2][3] = -1.0f;        m->m[3][3] = 0.0f;
}

void CALL Mat4InitOrtho(Mat4* m, f32 near, f32 far, f32 aspectRatio)
{
	const f32 range = far - near;

	m->m[0][0] = 2.0f / aspectRatio; m->m[1][0] = 0.0f; m->m[2][0] = 0.0f;        m->m[3][0] = 0.0f;
	m->m[0][1] = 0.0f;               m->m[1][1] = 2.0f; m->m[2][1] = 0.0f;        m->m[3][1] = 0.0f;
	m->m[0][2] = 0.0f;               m->m[1][2] = 0.0f; m->m[2][2] = -2 / range;  m->m[3][2] = -(near + far) / range;
	m->m[0][3] = 0.0f;               m->m[1][3] = 0.0f; m->m[2][3] = 0.0f;        m->m[3][3] = 1.0f;
}

void CALL Mat4Mul(const Mat4* a, const Mat4* b, Mat4* out)
{
	Mat4 result;

	for(int j = 0; j < 4; ++j)
	{
		for(int i = 0; i < 4; ++i)
		{
			result.m[i][j] = a->m[0][j] * b->m[i][0] +
			                 a->m[1][j] * b->m[i][1] +
			                 a->m[2][j] * b->m[i][2] +
			                 a->m[3][j] * b->m[i][3];
		}
	}

	*out = result;
}

void CALL Mat4TransformVec4(const Mat4* m, Vec4* v)
{
	Vec4 t = *v;

	v->x = t.x * m->m[0][0] + t.y * m->m[1][0] + t.z * m->m[2][0] + t.w * m->m[3][0];
	v->y = t.x * m->m[0][1] + t.y * m->m[1][1] + t.z * m->m[2][1] + t.w * m->m[3][1];
	v->z = t.x * m->m[0][2] + t.y * m->m[1][2] + t.z * m->m[2][2] + t.w * m->m[3][2];
	v->w = t.x * m->m[0][3] + t.y * m->m[1][3] + t.z * m->m[2][3] + t.w * m->m[3][3];
}

u32 CALL NextPowerOfTwo(u32 v)
{
	v--;
	v |= v >> 1;
	v |= v >> 2;
	v |= v >> 4;
	v |= v >> 8;
	v |= v >> 16;
	v++;

	return v + (v == 0);
}

u32 CALL PreviousPowerOfTwo(u32 v)
{
	v = NextPowerOfTwo(v);

	if(v != 1) /* We don't want this to create super high values when v == 1 */
		v >>= 1;

	return v;
}

u32 CALL NearestPowerOfTwo(u32 v)
{
	u32 a = PreviousPowerOfTwo(v);
	u32 b = NextPowerOfTwo(v);

	return (v - a) < (b - v) ? a : b;
}
