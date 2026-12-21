/*
 * d3dx8.h for the Vita build: the D3DX 8 helpers render_a calls, written
 * from their documented formulas (row vectors, left-handed, clip z 0..1).
 */
#ifndef NOLF2_VITA_D3DX8_H
#define NOLF2_VITA_D3DX8_H

#include <math.h>
#include <string.h>
#include "d3d8.h"

#define D3DX_FILTER_NONE   1
#define D3DX_FILTER_POINT  2
#define D3DX_FILTER_LINEAR 3

struct D3DXMATRIX : public D3DMATRIX {
	D3DXMATRIX() {}
	D3DXMATRIX(const D3DMATRIX& o) { *(D3DMATRIX*)this = o; }
	D3DXMATRIX(float a11, float a12, float a13, float a14, float a21, float a22, float a23, float a24,
		float a31, float a32, float a33, float a34, float a41, float a42, float a43, float a44)
	{
		_11 = a11; _12 = a12; _13 = a13; _14 = a14; _21 = a21; _22 = a22; _23 = a23; _24 = a24;
		_31 = a31; _32 = a32; _33 = a33; _34 = a34; _41 = a41; _42 = a42; _43 = a43; _44 = a44;
	}
	D3DXMATRIX operator*(const D3DXMATRIX& o) const;
	float& operator()(UINT r, UINT c) { return m[r][c]; }
	float operator()(UINT r, UINT c) const { return m[r][c]; }
	operator float*() { return &m[0][0]; }
	operator const float*() const { return &m[0][0]; }
};

struct D3DXVECTOR3 : public D3DVECTOR {
	D3DXVECTOR3() {}
	D3DXVECTOR3(float fx, float fy, float fz) { x = fx; y = fy; z = fz; }
	D3DXVECTOR3(const D3DVECTOR& o) { x = o.x; y = o.y; z = o.z; }
	D3DXVECTOR3 operator-(const D3DXVECTOR3& o) const { return D3DXVECTOR3(x - o.x, y - o.y, z - o.z); }
	D3DXVECTOR3 operator+(const D3DXVECTOR3& o) const { return D3DXVECTOR3(x + o.x, y + o.y, z + o.z); }
};

struct D3DXVECTOR4 {
	D3DXVECTOR4() {}
	D3DXVECTOR4(float fx, float fy, float fz, float fw) : x(fx), y(fy), z(fz), w(fw) {}
	float x, y, z, w;
};

inline D3DXMATRIX* D3DXMatrixIdentity(D3DXMATRIX* o)
{
	memset(o, 0, sizeof(*o));
	o->_11 = o->_22 = o->_33 = o->_44 = 1.0f;
	return o;
}

inline D3DXMATRIX* D3DXMatrixMultiply(D3DXMATRIX* o, const D3DXMATRIX* a, const D3DXMATRIX* b)
{
	D3DXMATRIX r;
	for (int i = 0; i < 4; i++)
		for (int j = 0; j < 4; j++)
			r.m[i][j] = a->m[i][0] * b->m[0][j] + a->m[i][1] * b->m[1][j]
				+ a->m[i][2] * b->m[2][j] + a->m[i][3] * b->m[3][j];
	*o = r;
	return o;
}

inline D3DXMATRIX D3DXMATRIX::operator*(const D3DXMATRIX& o) const
{
	D3DXMATRIX r;
	D3DXMatrixMultiply(&r, this, &o);
	return r;
}

inline D3DXMATRIX* D3DXMatrixTranspose(D3DXMATRIX* o, const D3DXMATRIX* a)
{
	D3DXMATRIX r;
	for (int i = 0; i < 4; i++)
		for (int j = 0; j < 4; j++)
			r.m[i][j] = a->m[j][i];
	*o = r;
	return o;
}

inline D3DXVECTOR4* D3DXVec3Transform(D3DXVECTOR4* o, const D3DXVECTOR3* v, const D3DXMATRIX* a)
{
	D3DXVECTOR4 r;
	r.x = v->x * a->_11 + v->y * a->_21 + v->z * a->_31 + a->_41;
	r.y = v->x * a->_12 + v->y * a->_22 + v->z * a->_32 + a->_42;
	r.z = v->x * a->_13 + v->y * a->_23 + v->z * a->_33 + a->_43;
	r.w = v->x * a->_14 + v->y * a->_24 + v->z * a->_34 + a->_44;
	*o = r;
	return o;
}

/* w, h: the view volume's size at the near plane */
inline D3DXMATRIX* D3DXMatrixPerspectiveLH(D3DXMATRIX* o, float w, float h, float zn, float zf)
{
	memset(o, 0, sizeof(*o));
	o->_11 = 2.0f * zn / w;
	o->_22 = 2.0f * zn / h;
	o->_33 = zf / (zf - zn);
	o->_34 = 1.0f;
	o->_43 = zn * zf / (zn - zf);
	return o;
}

inline D3DXMATRIX* D3DXMatrixPerspectiveFovLH(D3DXMATRIX* o, float fovy, float aspect, float zn, float zf)
{
	float h = 1.0f / tanf(fovy * 0.5f);
	memset(o, 0, sizeof(*o));
	o->_11 = h / aspect;
	o->_22 = h;
	o->_33 = zf / (zf - zn);
	o->_34 = 1.0f;
	o->_43 = zn * zf / (zn - zf);
	return o;
}

inline D3DXMATRIX* D3DXMatrixOrthoLH(D3DXMATRIX* o, float w, float h, float zn, float zf)
{
	memset(o, 0, sizeof(*o));
	o->_11 = 2.0f / w;
	o->_22 = 2.0f / h;
	o->_33 = 1.0f / (zf - zn);
	o->_43 = zn / (zn - zf);
	o->_44 = 1.0f;
	return o;
}

inline float nolf2_d3dx_dot(const D3DXVECTOR3& a, const D3DXVECTOR3& b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
inline D3DXVECTOR3 nolf2_d3dx_cross(const D3DXVECTOR3& a, const D3DXVECTOR3& b)
{
	return D3DXVECTOR3(a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x);
}
inline D3DXVECTOR3 nolf2_d3dx_norm(const D3DXVECTOR3& a)
{
	float l = sqrtf(nolf2_d3dx_dot(a, a));
	return l > 0.0f ? D3DXVECTOR3(a.x / l, a.y / l, a.z / l) : D3DXVECTOR3(0, 0, 0);
}

inline D3DXMATRIX* D3DXMatrixLookAtLH(D3DXMATRIX* o, const D3DXVECTOR3* eye, const D3DXVECTOR3* at, const D3DXVECTOR3* up)
{
	D3DXVECTOR3 z = nolf2_d3dx_norm(*at - *eye);
	D3DXVECTOR3 x = nolf2_d3dx_norm(nolf2_d3dx_cross(*up, z));
	D3DXVECTOR3 y = nolf2_d3dx_cross(z, x);
	o->_11 = x.x; o->_12 = y.x; o->_13 = z.x; o->_14 = 0.0f;
	o->_21 = x.y; o->_22 = y.y; o->_23 = z.y; o->_24 = 0.0f;
	o->_31 = x.z; o->_32 = y.z; o->_33 = z.z; o->_34 = 0.0f;
	o->_41 = -nolf2_d3dx_dot(x, *eye); o->_42 = -nolf2_d3dx_dot(y, *eye); o->_43 = -nolf2_d3dx_dot(z, *eye); o->_44 = 1.0f;
	return o;
}

struct D3DXQUATERNION {
	D3DXQUATERNION() {}
	D3DXQUATERNION(float fx, float fy, float fz, float fw) : x(fx), y(fy), z(fz), w(fw) {}
	float x, y, z, w;
};

inline D3DXMATRIX* D3DXMatrixRotationQuaternion(D3DXMATRIX* o, const D3DXQUATERNION* q)
{
	const float x = q->x, y = q->y, z = q->z, w = q->w;
	*o = D3DXMATRIX(1 - 2 * (y * y + z * z), 2 * (x * y + z * w), 2 * (x * z - y * w), 0,
		2 * (x * y - z * w), 1 - 2 * (x * x + z * z), 2 * (y * z + x * w), 0,
		2 * (x * z + y * w), 2 * (y * z - x * w), 1 - 2 * (x * x + y * y), 0,
		0, 0, 0, 1);
	return o;
}

inline D3DXMATRIX* D3DXMatrixTranslation(D3DXMATRIX* o, float x, float y, float z)
{
	*o = D3DXMATRIX(1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, x, y, z, 1);
	return o;
}

/* Copies (converting the format, and scaling with D3DX_FILTER_LINEAR) into a
 * surface: vita/platform/render/d3d8 */
HRESULT D3DXLoadSurfaceFromMemory(IDirect3DSurface8* pDst, const PALETTEENTRY* pDstPal, const RECT* pDstRect,
	const void* pSrc, D3DFORMAT SrcFmt, UINT nSrcPitch, const PALETTEENTRY* pSrcPal, const RECT* pSrcRect,
	DWORD Filter, D3DCOLOR ColorKey);

#endif /* NOLF2_VITA_D3DX8_H */
