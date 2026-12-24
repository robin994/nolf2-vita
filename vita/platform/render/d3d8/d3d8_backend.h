/*
 * d3d8_backend.h: what the Direct3D 8 device (d3d8_device.cpp) asks of the
 * code that draws. The device keeps the whole state and every resource's
 * bits in main memory; a backend gets a draw with the state to read, and
 * nothing outside a backend touches the GPU.
 *
 * Backends: d3d8_gl.cpp (vitaGL; NOLF2_RENDERER=gl) and d3d8_count.cpp
 * (draws nothing, counts; NOLF2_RENDERER=count).
 */
#ifndef NOLF2_D3D8_BACKEND_H
#define NOLF2_D3D8_BACKEND_H

#include "d3d8.h"

#include <string>

/* The stages a ps.1.x shader reads */
enum { NOLF2_PS_STAGES = 4 };

struct Nolf2D3DDraw {
	D3DPRIMITIVETYPE Type;
	UINT nPrims;
	UINT nStart;        /* first vertex, or first index of an indexed draw */
	UINT nMin, nVerts;  /* the vertices an indexed draw reaches */
	bool bIndexed;
	/* Vertices and 16-bit indices given with the call; NULL: the streams
	 * and the index buffer of the state */
	const void *pVerts, *pIndices;
	UINT nStride;
};

bool nolf2_r_init(IDirect3DDevice8* pDevice);
void nolf2_r_term();
void nolf2_r_draw(IDirect3DDevice8* pDevice, const Nolf2D3DDraw& Draw);
void nolf2_r_clear(IDirect3DDevice8* pDevice, DWORD nRects, const D3DRECT* pRects, DWORD Flags, D3DCOLOR Color, float Z, DWORD Stencil);
void nolf2_r_set_target(IDirect3DDevice8* pDevice);
/* Whether the back buffer's depth must outlive drawing to a texture midway
 * through a frame; asked before the frame's first draw */
void nolf2_r_keep_depth(bool bKeep);
/* Between frames: all that a texture to draw to needs at its first draw */
void nolf2_r_warm_target(IDirect3DTexture8* p);
/* Between frames: the shaders that a level is known to ask for */
void nolf2_r_level(const char* pName);
/* Between frames, a level just loaded: sends the GPU the textures and the
 * fixed buffers it hasn't got, or the first draw of each would, many together where the view changes */
void nolf2_r_textures();
/* Each texture there is, from the last made, until pfn says false. Nobody
 * makes or frees one meanwhile */
void nolf2_each_texture(bool (*pfn)(IDirect3DBaseTexture8*, void*), void* pArg);
/* The same for the vertex and index buffers, in no order */
void nolf2_each_buffer(bool (*pfn)(IDirect3DResource8*, void*), void* pArg);
/* The next draws to the back buffer change nothing outside this rectangle of
 * its pixels, and need not reach there; NULL: no such rectangle */
void nolf2_r_region(const RECT* pRect);
/* A block of the GPU's memory for many vertices, written once and in order (it
 * is slow to read), then drawn with DrawPrimitiveUP; NULL: none free, or not
 * this large yet. From nolf2_r_verts_done, after the last draw that reads it,
 * it is the GPU's until it has drawn them. Any thread; one at a time each */
BYTE* nolf2_r_verts(UINT nBytes);
void nolf2_r_verts_done(BYTE* pBlock);
void nolf2_r_gamma(const D3DGAMMARAMP* pRamp);
void nolf2_r_present(IDirect3DDevice8* pDevice);
/* Called by Unlock with the bytes written, and by an object's destructor */
void nolf2_r_locked(D3DRESOURCETYPE Type, UINT nBytes);
void nolf2_r_free_texture(IDirect3DBaseTexture8* pTexture);
void nolf2_r_free_buffer(D3DRESOURCETYPE Type, DWORD nGLName);

/* d3d8_key.cpp */
std::string nolf2_shader_key(const IDirect3DDevice8* pDevice);
std::string nolf2_pipeline_key(const IDirect3DDevice8* pDevice);
DWORD nolf2_shader_hash(const IDirect3DDevice8* pDevice);
DWORD nolf2_pipeline_hash(const IDirect3DDevice8* pDevice);

/* Formats (d3d8_surface.cpp) */
bool nolf2_fmt_compressed(D3DFORMAT Fmt);
UINT nolf2_fmt_bytes(D3DFORMAT Fmt);   /* a pixel's, or a 4x4 block's */
UINT nolf2_fmt_pitch(D3DFORMAT Fmt, UINT nWidth);
UINT nolf2_fmt_rows(D3DFORMAT Fmt, UINT nHeight);
UINT nolf2_prim_verts(D3DPRIMITIVETYPE Type, UINT nPrims);

/* Bytes the resources hold now: textures, surfaces, vertices, indices */
struct Nolf2D3DMem { UINT nTextures, nTexBytes, nSurfBytes, nVBBytes, nIBBytes; };
extern Nolf2D3DMem g_Nolf2D3DMem;

/* vita/platform/win32 */
extern "C" void nolf2_log(const char* fmt, ...) __attribute__((format(printf, 1, 2)));

#endif /* NOLF2_D3D8_BACKEND_H */
