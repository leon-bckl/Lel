#include "math.h"

f32 CALL f32_sqrt(f32 x)
{
	u32 i = *(u32*)&x;

	i  += 127 << 23;
	i >>= 1;

	return *(f32*)&i;
}

/*
 * Math interface
 */

u32 CALL rand_u32(u32* state)
{
	ASSERT(*state > 0);
	u32 x = *state;
	x ^= x << 13;
	x ^= x >> 17;
	x ^= x << 5;
	*state = x;
	return x;
}

u64 CALL rand_u64(u64* state)
{
	ASSERT(*state > 0);
	u64 x = *state;
	x ^= x << 13;
	x ^= x >> 7;
	x ^= x << 17;
	*state = x;
	return x;
}

f64 CALL f64_sin(f64 x)
{
	return f64_cos(x - HALF_PI);
}

f64 CALL f64_cos(f64 x)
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
	x -= 0.25 + f64_floor(x + 0.25);
	x *= 16.0 * (f64_abs(x) - 0.5);
	x += 0.225 * x * (f64_abs(x) - 1.0);

	return x;
}

f64 CALL f64_tan(f64 x)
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

	while(f64_abs(term) > 1e-10)
	{
		denominator += 2.0;
		term = term * (-x * x) / denominator;
		result += term;
	}

	return result;
}

f32 CALL vec2_len(Vec2 v)
{
	return f32_sqrt(v.x * v.x + v.y * v.y);
}

f32 CALL vec3_len(Vec3 v)
{
	return f32_sqrt(v.x * v.x + v.y * v.y + v.z * v.z);
}

void CALL mat4_init_identity(Mat4* m)
{
	m->m[0][0] = 1.0f; m->m[1][0] = 0.0f; m->m[2][0] = 0.0f; m->m[3][0] = 0.0f;
	m->m[0][1] = 0.0f; m->m[1][1] = 1.0f; m->m[2][1] = 0.0f; m->m[3][1] = 0.0f;
	m->m[0][2] = 0.0f; m->m[1][2] = 0.0f; m->m[2][2] = 1.0f; m->m[3][2] = 0.0f;
	m->m[0][3] = 0.0f; m->m[1][3] = 0.0f; m->m[2][3] = 0.0f; m->m[3][3] = 1.0f;
}

void CALL mat4_init_translation(Mat4* m, f32 x, f32 y, f32 z)
{
	m->m[0][0] = 1.0f; m->m[1][0] = 0.0f; m->m[2][0] = 0.0f; m->m[3][0] = x;
	m->m[0][1] = 0.0f; m->m[1][1] = 1.0f; m->m[2][1] = 0.0f; m->m[3][1] = y;
	m->m[0][2] = 0.0f; m->m[1][2] = 0.0f; m->m[2][2] = 1.0f; m->m[3][2] = z;
	m->m[0][3] = 0.0f; m->m[1][3] = 0.0f; m->m[2][3] = 0.0f; m->m[3][3] = 1.0f;
}

void CALL mat4_init_scale(Mat4* m, f32 x, f32 y, f32 z)
{
	m->m[0][0] = x;    m->m[1][0] = 0.0f; m->m[2][0] = 0.0f; m->m[3][0] = 0.0f;
	m->m[0][1] = 0.0f; m->m[1][1] = y;    m->m[2][1] = 0.0f; m->m[3][1] = 0.0f;
	m->m[0][2] = 0.0f; m->m[1][2] = 0.0f; m->m[2][2] = z;    m->m[3][2] = 0.0f;
	m->m[0][3] = 0.0f; m->m[1][3] = 0.0f; m->m[2][3] = 0.0f; m->m[3][3] = 1.0f;
}

void CALL mat4_init_rotation(Mat4* m, f32 x, f32 y, f32 z)
{
	Mat4 tmp;
	const f32 xRad = to_radians(x);
	const f32 sinX = (f32)f64_sin(xRad);
	const f32 cosX = (f32)f64_cos(xRad);
	const f32 yRad = to_radians(y);
	const f32 sinY = (f32)f64_sin(yRad);
	const f32 cosY = (f32)f64_cos(yRad);
	const f32 zRad = to_radians(z);
	const f32 sinZ = (f32)f64_sin(zRad);
	const f32 cosZ = (f32)f64_cos(zRad);

	m->m[0][0] = 1.0f; m->m[1][0] = 0.0f;  m->m[2][0] = 0.0f; m->m[3][0] = 0.0f;
	m->m[0][1] = 0.0f; m->m[1][1] = cosX;  m->m[2][1] = sinX; m->m[3][1] = 0.0f;
	m->m[0][2] = 0.0f; m->m[1][2] = -sinX; m->m[2][2] = cosX; m->m[3][2] = 0.0f;
	m->m[0][3] = 0.0f; m->m[1][3] = 0.0f;  m->m[2][3] = 0.0f; m->m[3][3] = 1.0f;

	tmp.m[0][0] = cosY;  tmp.m[1][0] = 0.0f; tmp.m[2][0] = sinY; tmp.m[3][0] = 0.0f;
	tmp.m[0][1] = 0.0f;  tmp.m[1][1] = 1.0f; tmp.m[2][1] = 0.0f; tmp.m[3][1] = 0.0f;
	tmp.m[0][2] = -sinY; tmp.m[1][2] = 0.0f; tmp.m[2][2] = cosY; tmp.m[3][2] = 0.0f;
	tmp.m[0][3] = 0.0f;  tmp.m[1][3] = 0.0f; tmp.m[2][3] = 0.0f; tmp.m[3][3] = 1.0f;

	mat4_mul(m, &tmp, m);

	tmp.m[0][0] = cosZ; tmp.m[1][0] = -sinZ; tmp.m[2][0] = 0.0f; tmp.m[3][0] = 0.0f;
	tmp.m[0][1] = sinZ; tmp.m[1][1] = cosZ;  tmp.m[2][1] = 0.0f; tmp.m[3][1] = 0.0f;
	tmp.m[0][2] = 0.0f; tmp.m[1][2] = 0.0f;  tmp.m[2][2] = 1.0f; tmp.m[3][2] = 0.0f;
	tmp.m[0][3] = 0.0f; tmp.m[1][3] = 0.0f;  tmp.m[2][3] = 0.0f; tmp.m[3][3] = 1.0f;

	mat4_mul(m, &tmp, m);
}

void CALL mat4_init_perspective(Mat4* m, f32 near, f32 far, f32 aspectRatio, f32 fov)
{
	const f32 s = 1.0f / (f32)f64_tan(to_radians(fov / 2.0f));
	const f32 range = far - near;

	m->m[0][0] = s / aspectRatio; m->m[1][0] = 0.0f; m->m[2][0] = 0.0f;         m->m[3][0] = 0.0f;
	m->m[0][1] = 0.0f;            m->m[1][1] = s;    m->m[2][1] = 0.0f;         m->m[3][1] = 0.0f;
	m->m[0][2] = 0.0f;            m->m[1][2] = 0.0f; m->m[2][2] = far / range;  m->m[3][2] = near * far / range;
	m->m[0][3] = 0.0f;            m->m[1][3] = 0.0f; m->m[2][3] = -1.0f;        m->m[3][3] = 0.0f;
}

void CALL mat4_init_ortho(Mat4* m, f32 near, f32 far, f32 aspectRatio)
{
	const f32 range = far - near;

	m->m[0][0] = 2.0f / aspectRatio; m->m[1][0] = 0.0f; m->m[2][0] = 0.0f;        m->m[3][0] = 0.0f;
	m->m[0][1] = 0.0f;               m->m[1][1] = 2.0f; m->m[2][1] = 0.0f;        m->m[3][1] = 0.0f;
	m->m[0][2] = 0.0f;               m->m[1][2] = 0.0f; m->m[2][2] = -2 / range;  m->m[3][2] = -(near + far) / range;
	m->m[0][3] = 0.0f;               m->m[1][3] = 0.0f; m->m[2][3] = 0.0f;        m->m[3][3] = 1.0f;
}

void CALL mat4_mul(const Mat4* a, const Mat4* b, Mat4* out)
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

void CALL mat4_transform_vec4(const Mat4* m, Vec4* v)
{
	Vec4 t = *v;

	v->x = t.x * m->m[0][0] + t.y * m->m[1][0] + t.z * m->m[2][0] + t.w * m->m[3][0];
	v->y = t.x * m->m[0][1] + t.y * m->m[1][1] + t.z * m->m[2][1] + t.w * m->m[3][1];
	v->z = t.x * m->m[0][2] + t.y * m->m[1][2] + t.z * m->m[2][2] + t.w * m->m[3][2];
	v->w = t.x * m->m[0][3] + t.y * m->m[1][3] + t.z * m->m[2][3] + t.w * m->m[3][3];
}

u32 CALL next_pow2(u32 v)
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

u32 CALL prev_pow2(u32 v)
{
	v = next_pow2(v);

	if(v != 1) /* We don't want this to create super high values when v == 1 */
		v >>= 1;

	return v;
}

u32 CALL nearest_pow2(u32 v)
{
	u32 a = prev_pow2(v);
	u32 b = next_pow2(v);

	return (v - a) < (b - v) ? a : b;
}
