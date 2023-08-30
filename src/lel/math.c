#include "math.h"

#include <math.h>

/*
 * Math interface
 */

f32 CALL Vec2Length(struct vec2 V){
	return sqrtf(V.X * V.X + V.Y * V.Y);
}

f32 CALL Vec3Length(struct vec3 V){
	return sqrtf(V.X * V.X + V.Y * V.Y + V.Z * V.Z);
}

void CALL IdentityMatrix(struct mat4* M){
	M->M[0][0] = 1.0f; M->M[1][0] = 0.0f; M->M[2][0] = 0.0f; M->M[3][0] = 0.0f;
	M->M[0][1] = 0.0f; M->M[1][1] = 1.0f; M->M[2][1] = 0.0f; M->M[3][1] = 0.0f;
	M->M[0][2] = 0.0f; M->M[1][2] = 0.0f; M->M[2][2] = 1.0f; M->M[3][2] = 0.0f;
	M->M[0][3] = 0.0f; M->M[1][3] = 0.0f; M->M[2][3] = 0.0f; M->M[3][3] = 1.0f;
}

void CALL TranslationMatrix(struct mat4* M, f32 X, f32 Y, f32 Z){
	M->M[0][0] = 1.0f; M->M[1][0] = 0.0f; M->M[2][0] = 0.0f; M->M[3][0] = X;
	M->M[0][1] = 0.0f; M->M[1][1] = 1.0f; M->M[2][1] = 0.0f; M->M[3][1] = Y;
	M->M[0][2] = 0.0f; M->M[1][2] = 0.0f; M->M[2][2] = 1.0f; M->M[3][2] = Z;
	M->M[0][3] = 0.0f; M->M[1][3] = 0.0f; M->M[2][3] = 0.0f; M->M[3][3] = 1.0f;
}

void CALL ScaleMatrix(struct mat4* M, f32 X, f32 Y, f32 Z){
	M->M[0][0] = X;    M->M[1][0] = 0.0f; M->M[2][0] = 0.0f; M->M[3][0] = 0.0f;
	M->M[0][1] = 0.0f; M->M[1][1] = Y;    M->M[2][1] = 0.0f; M->M[3][1] = 0.0f;
	M->M[0][2] = 0.0f; M->M[1][2] = 0.0f; M->M[2][2] = Z;    M->M[3][2] = 0.0f;
	M->M[0][3] = 0.0f; M->M[1][3] = 0.0f; M->M[2][3] = 0.0f; M->M[3][3] = 1.0f;
}

void CALL RotationMatrix(struct mat4* M, f32 X, f32 Y, f32 Z){
	struct mat4 Tmp;
	f32 XRad = ToRadians(X);
	f32 SinX = sinf(XRad);
	f32 CosX = cosf(XRad);
	f32 YRad = ToRadians(Y);
	f32 SinY = sinf(YRad);
	f32 CosY = cosf(YRad);
	f32 ZRad = ToRadians(Z);
	f32 SinZ = sinf(ZRad);
	f32 CosZ = cosf(ZRad);

	M->M[0][0] = 1.0f; M->M[1][0] = 0.0f;  M->M[2][0] = 0.0f; M->M[3][0] = 0.0f;
	M->M[0][1] = 0.0f; M->M[1][1] = CosX;  M->M[2][1] = SinX; M->M[3][1] = 0.0f;
	M->M[0][2] = 0.0f; M->M[1][2] = -SinX; M->M[2][2] = CosX; M->M[3][2] = 0.0f;
	M->M[0][3] = 0.0f; M->M[1][3] = 0.0f;  M->M[2][3] = 0.0f; M->M[3][3] = 1.0f;

	Tmp.M[0][0] = CosY;  Tmp.M[1][0] = 0.0f; Tmp.M[2][0] = SinY; Tmp.M[3][0] = 0.0f;
	Tmp.M[0][1] = 0.0f;  Tmp.M[1][1] = 1.0f; Tmp.M[2][1] = 0.0f; Tmp.M[3][1] = 0.0f;
	Tmp.M[0][2] = -SinY; Tmp.M[1][2] = 0.0f; Tmp.M[2][2] = CosY; Tmp.M[3][2] = 0.0f;
	Tmp.M[0][3] = 0.0f;  Tmp.M[1][3] = 0.0f; Tmp.M[2][3] = 0.0f; Tmp.M[3][3] = 1.0f;

	MultiplyMatrices(M, &Tmp, M);

	Tmp.M[0][0] = CosZ; Tmp.M[1][0] = -SinZ; Tmp.M[2][0] = 0.0f; Tmp.M[3][0] = 0.0f;
	Tmp.M[0][1] = SinZ; Tmp.M[1][1] = CosZ;  Tmp.M[2][1] = 0.0f; Tmp.M[3][1] = 0.0f;
	Tmp.M[0][2] = 0.0f; Tmp.M[1][2] = 0.0f;  Tmp.M[2][2] = 1.0f; Tmp.M[3][2] = 0.0f;
	Tmp.M[0][3] = 0.0f; Tmp.M[1][3] = 0.0f;  Tmp.M[2][3] = 0.0f; Tmp.M[3][3] = 1.0f;

	MultiplyMatrices(M, &Tmp, M);
}

void CALL PerspectiveMatrix(struct mat4* M, f32 Near, f32 Far, f32 AspectRatio, f32 FOV){
	f32 S = 1.0f / tanf(ToRadians(FOV / 2.0f));
	f32 Range = Far - Near;

	M->M[0][0] = S / AspectRatio; M->M[1][0] = 0.0f; M->M[2][0] = 0.0f;        M->M[3][0] = 0.0f;
	M->M[0][1] = 0.0f;            M->M[1][1] = S;    M->M[2][1] = 0.0f;        M->M[3][1] = 0.0f;
	M->M[0][2] = 0.0f;            M->M[1][2] = 0.0f; M->M[2][2] = Far / Range; M->M[3][2] = Near * Far / Range;
	M->M[0][3] = 0.0f;            M->M[1][3] = 0.0f; M->M[2][3] = -1.0f;       M->M[3][3] = 0.0f;
}

void CALL MultiplyMatrices(const struct mat4* A, const struct mat4* B, struct mat4* Out){
	struct mat4 Result;

	for(int j = 0; j < 4; ++j){
		for(int i = 0; i < 4; ++i){
			Result.M[i][j] = A->M[0][j] * B->M[i][0] +
			                 A->M[1][j] * B->M[i][1] +
			                 A->M[2][j] * B->M[i][2] +
			                 A->M[3][j] * B->M[i][3];
		}
	}

	*Out = Result;
}

void CALL TransformVec4(const struct mat4* M, struct vec4* V){
	struct vec4 T = *V;

	V->X = T.X * M->M[0][0] + T.Y * M->M[1][0] + T.Z * M->M[2][0] + T.W * M->M[3][0];
	V->Y = T.X * M->M[0][1] + T.Y * M->M[1][1] + T.Z * M->M[2][1] + T.W * M->M[3][1];
	V->Z = T.X * M->M[0][2] + T.Y * M->M[1][2] + T.Z * M->M[2][2] + T.W * M->M[3][2];
	V->W = T.X * M->M[0][3] + T.Y * M->M[1][3] + T.Z * M->M[2][3] + T.W * M->M[3][3];
}
