#include "math.h"

#include <math.h>

/*
 * Math interface
 */

float Vec2Length(struct vec2 V){
	return sqrtf(V.X * V.X + V.Y * V.Y);
}

float Vec3Length(struct vec3 V){
	return sqrtf(V.X * V.X + V.Y * V.Y + V.Z * V.Z);
}

void IdentityMatrix(struct mat4* M){
	M->M[0][0] = 1.0f; M->M[1][0] = 0.0f; M->M[2][0] = 0.0f; M->M[3][0] = 0.0f;
	M->M[0][1] = 0.0f; M->M[1][1] = 1.0f; M->M[2][1] = 0.0f; M->M[3][1] = 0.0f;
	M->M[0][2] = 0.0f; M->M[1][2] = 0.0f; M->M[2][2] = 1.0f; M->M[3][2] = 0.0f;
	M->M[0][3] = 0.0f; M->M[1][3] = 0.0f; M->M[2][3] = 0.0f; M->M[3][3] = 1.0f;
}

void TranslationMatrix(struct mat4* M, float X, float Y, float Z){
	M->M[0][0] = 1.0f; M->M[1][0] = 0.0f; M->M[2][0] = 0.0f; M->M[3][0] = X;
	M->M[0][1] = 0.0f; M->M[1][1] = 1.0f; M->M[2][1] = 0.0f; M->M[3][1] = Y;
	M->M[0][2] = 0.0f; M->M[1][2] = 0.0f; M->M[2][2] = 1.0f; M->M[3][2] = Z;
	M->M[0][3] = 0.0f; M->M[1][3] = 0.0f; M->M[2][3] = 0.0f; M->M[3][3] = 1.0f;
}

void ScaleMatrix(struct mat4* M, float X, float Y, float Z){
	M->M[0][0] = X;    M->M[1][0] = 0.0f; M->M[2][0] = 0.0f; M->M[3][0] = 0.0f;
	M->M[0][1] = 0.0f; M->M[1][1] = Y;    M->M[2][1] = 0.0f; M->M[3][1] = 0.0f;
	M->M[0][2] = 0.0f; M->M[1][2] = 0.0f; M->M[2][2] = Z;    M->M[3][2] = 0.0f;
	M->M[0][3] = 0.0f; M->M[1][3] = 0.0f; M->M[2][3] = 0.0f; M->M[3][3] = 1.0f;
}

void RotationMatrix(struct mat4* M, float X, float Y, float Z){
	struct mat4 Tmp;
	float XRad = ToRadians(X);
	float SinX = sinf(XRad);
	float CosX = cosf(XRad);
	float YRad = ToRadians(Y);
	float SinY = sinf(YRad);
	float CosY = cosf(YRad);
	float ZRad = ToRadians(Z);
	float SinZ = sinf(ZRad);
	float CosZ = cosf(ZRad);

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

void PerspectiveMatrix(struct mat4* M, float Near, float Far, float AspectRatio, float FOV){
	float S = 1.0f / tanf(ToRadians(FOV / 2.0f));
	float Range = Far - Near;

	M->M[0][0] = S / AspectRatio; M->M[1][0] = 0.0f; M->M[2][0] = 0.0f;        M->M[3][0] = 0.0f;
	M->M[0][1] = 0.0f;            M->M[1][1] = S;    M->M[2][1] = 0.0f;        M->M[3][1] = 0.0f;
	M->M[0][2] = 0.0f;            M->M[1][2] = 0.0f; M->M[2][2] = Far / Range; M->M[3][2] = Near * Far / Range;
	M->M[0][3] = 0.0f;            M->M[1][3] = 0.0f; M->M[2][3] = -1.0f;       M->M[3][3] = 0.0f;
}

void MultiplyMatrices(const struct mat4* A, const struct mat4* B, struct mat4* Out){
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

void TransformVec4(const struct mat4* M, struct vec4* V){
	struct vec4 T = *V;

	V->X = T.X * M->M[0][0] + T.Y * M->M[1][0] + T.Z * M->M[2][0] + T.W * M->M[3][0];
	V->Y = T.X * M->M[0][1] + T.Y * M->M[1][1] + T.Z * M->M[2][1] + T.W * M->M[3][1];
	V->Z = T.X * M->M[0][2] + T.Y * M->M[1][2] + T.Z * M->M[2][2] + T.W * M->M[3][2];
	V->W = T.X * M->M[0][3] + T.Y * M->M[1][3] + T.Z * M->M[2][3] + T.W * M->M[3][3];
}
