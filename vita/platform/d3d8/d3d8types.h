/*
 * d3d8types.h for the Vita build: the Direct3D 8 types that the engine's
 * portable code names (through sys/win/d3dddstructs.h: DDVector, DDMatrix)
 * and, later, the IDirect3DDevice8 subset that render_a needs on vitaGL
 * (docs/PORT_PLAN.md, "Renderer").
 *
 * Written for this port from the documented layouts (the DirectX 8 SDK's
 * headers are not used): 32-bit floats and DWORDs, as on x86, so the
 * structs have the same size and member offsets as on Windows.
 *
 * Grow it one type at a time, as the renderer needs them.
 */
#ifndef NOLF2_VITA_D3D8TYPES_H
#define NOLF2_VITA_D3D8TYPES_H

#include <windows.h>

typedef DWORD D3DCOLOR;

typedef struct _D3DVECTOR {
	float x, y, z;
} D3DVECTOR;

typedef struct _D3DMATRIX {
	union {
		struct {
			float _11, _12, _13, _14;
			float _21, _22, _23, _24;
			float _31, _32, _33, _34;
			float _41, _42, _43, _44;
		};
		float m[4][4];
	};
} D3DMATRIX;

#ifndef MAKEFOURCC
#define MAKEFOURCC(c0, c1, c2, c3) \
	((DWORD)(BYTE)(c0) | ((DWORD)(BYTE)(c1) << 8) | \
	 ((DWORD)(BYTE)(c2) << 16) | ((DWORD)(BYTE)(c3) << 24))
#endif

/* Surface formats, with Direct3D 8's documented values: the engine stores
 * and compares them (BPPIdent <-> D3DFORMAT tables), so they must be the
 * same numbers. */
typedef enum _D3DFORMAT {
	D3DFMT_UNKNOWN      = 0,
	D3DFMT_R8G8B8       = 20,
	D3DFMT_A8R8G8B8     = 21,
	D3DFMT_X8R8G8B8     = 22,
	D3DFMT_R5G6B5       = 23,
	D3DFMT_X1R5G5B5     = 24,
	D3DFMT_A1R5G5B5     = 25,
	D3DFMT_A4R4G4B4     = 26,
	D3DFMT_R3G3B2       = 27,
	D3DFMT_A8           = 28,
	D3DFMT_A8R3G3B2     = 29,
	D3DFMT_X4R4G4B4     = 30,
	D3DFMT_A2B10G10R10  = 31,
	D3DFMT_G16R16       = 34,
	D3DFMT_A8P8         = 40,
	D3DFMT_P8           = 41,
	D3DFMT_L8           = 50,
	D3DFMT_A8L8         = 51,
	D3DFMT_A4L4         = 52,
	D3DFMT_V8U8         = 60,
	D3DFMT_L6V5U5       = 61,
	D3DFMT_X8L8V8U8     = 62,
	D3DFMT_Q8W8V8U8     = 63,
	D3DFMT_V16U16       = 64,
	D3DFMT_W11V11U10    = 65,
	D3DFMT_A2W10V10U10  = 67,
	D3DFMT_UYVY         = MAKEFOURCC('U', 'Y', 'V', 'Y'),
	D3DFMT_YUY2         = MAKEFOURCC('Y', 'U', 'Y', '2'),
	D3DFMT_DXT1         = MAKEFOURCC('D', 'X', 'T', '1'),
	D3DFMT_DXT2         = MAKEFOURCC('D', 'X', 'T', '2'),
	D3DFMT_DXT3         = MAKEFOURCC('D', 'X', 'T', '3'),
	D3DFMT_DXT4         = MAKEFOURCC('D', 'X', 'T', '4'),
	D3DFMT_DXT5         = MAKEFOURCC('D', 'X', 'T', '5'),
	D3DFMT_D16_LOCKABLE = 70,
	D3DFMT_D32          = 71,
	D3DFMT_D15S1        = 73,
	D3DFMT_D24S8        = 75,
	D3DFMT_D24X8        = 77,
	D3DFMT_D24X4S4      = 79,
	D3DFMT_D16          = 80,
	D3DFMT_VERTEXDATA   = 100,
	D3DFMT_INDEX16      = 101,
	D3DFMT_INDEX32      = 102,
	D3DFMT_FORCE_DWORD  = 0x7fffffff
} D3DFORMAT;

/* The interfaces, declared only: render_a's subset over vitaGL defines them
 * in phase F3. Portable engine code only holds pointers to them. */
#ifdef __cplusplus
struct IDirect3D8;
struct IDirect3DDevice8;
struct IDirect3DResource8;
struct IDirect3DBaseTexture8;
struct IDirect3DTexture8;
struct IDirect3DCubeTexture8;
struct IDirect3DVolumeTexture8;
struct IDirect3DSurface8;
struct IDirect3DVertexBuffer8;
struct IDirect3DIndexBuffer8;
struct IDirect3DSwapChain8;
#endif

#endif /* NOLF2_VITA_D3D8TYPES_H */
