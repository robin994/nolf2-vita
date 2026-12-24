// ----------------------------------------------------------------------------
// d3d8_surface.cpp: the resources of the port's Direct3D 8 (vita/platform/
// d3d8): surfaces, textures, vertex and index buffers, all with their bits in
// main memory, and D3DXLoadSurfaceFromMemory.
// ----------------------------------------------------------------------------

#include "d3d8_backend.h"
#include "d3dx8.h"

#include <mutex>
#include <set>
#include <malloc.h>
#include <stdlib.h>
#include <string.h>

Nolf2D3DMem g_Nolf2D3DMem;

// ---------------------------------------------------------------------------
// Formats
// ---------------------------------------------------------------------------

bool nolf2_fmt_compressed(D3DFORMAT Fmt)
{
	return Fmt == D3DFMT_DXT1 || Fmt == D3DFMT_DXT3 || Fmt == D3DFMT_DXT5;
}

UINT nolf2_fmt_bytes(D3DFORMAT Fmt)
{
	switch ((DWORD)Fmt)
	{
	case D3DFMT_DXT1: return 8;
	case D3DFMT_DXT3: case D3DFMT_DXT5: return 16;
	case D3DFMT_A8R8G8B8: case D3DFMT_X8R8G8B8: case D3DFMT_X8L8V8U8: case D3DFMT_Q8W8V8U8:
	case D3DFMT_D24S8: case D3DFMT_D24X8: case D3DFMT_D32: return 4;
	case D3DFMT_R8G8B8: return 3;
	case D3DFMT_R5G6B5: case D3DFMT_X1R5G5B5: case D3DFMT_A1R5G5B5: case D3DFMT_A4R4G4B4:
	case D3DFMT_X4R4G4B4: case D3DFMT_V8U8: case D3DFMT_L6V5U5: case D3DFMT_A8L8:
	case D3DFMT_D16: case D3DFMT_D16_LOCKABLE: case D3DFMT_D15S1: return 2;
	case D3DFMT_A8: case D3DFMT_L8: case D3DFMT_P8: return 1;
	default: return 0;
	}
}

UINT nolf2_fmt_pitch(D3DFORMAT Fmt, UINT nWidth)
{
	if (nolf2_fmt_compressed(Fmt))
		return (nWidth + 3) / 4 * nolf2_fmt_bytes(Fmt);
	return nWidth * nolf2_fmt_bytes(Fmt);
}

UINT nolf2_fmt_rows(D3DFORMAT Fmt, UINT nHeight)
{
	return nolf2_fmt_compressed(Fmt) ? (nHeight + 3) / 4 : nHeight;
}

namespace
{
	// The colour formats D3DXLoadSurfaceFromMemory converts between: where
	// each channel is. A channel with no bits reads as 0, alpha as 255.
	struct ColorLayout { D3DFORMAT Fmt; BYTE aShift[4], aBits[4]; };	// a, r, g, b
	const ColorLayout k_aLayouts[] = {
		{ D3DFMT_A8R8G8B8, { 24, 16, 8, 0 }, { 8, 8, 8, 8 } },
		{ D3DFMT_X8R8G8B8, { 0, 16, 8, 0 }, { 0, 8, 8, 8 } },
		{ D3DFMT_R8G8B8, { 0, 16, 8, 0 }, { 0, 8, 8, 8 } },
		{ D3DFMT_R5G6B5, { 0, 11, 5, 0 }, { 0, 5, 6, 5 } },
		{ D3DFMT_X1R5G5B5, { 0, 10, 5, 0 }, { 0, 5, 5, 5 } },
		{ D3DFMT_A1R5G5B5, { 15, 10, 5, 0 }, { 1, 5, 5, 5 } },
		{ D3DFMT_A4R4G4B4, { 12, 8, 4, 0 }, { 4, 4, 4, 4 } },
		{ D3DFMT_X4R4G4B4, { 0, 8, 4, 0 }, { 0, 4, 4, 4 } },
		// Only written: u from red and v from green, as signed bytes. It is what
		// the D3DX inside the original executable does (0x56d83f), although the
		// game's bump maps have u in blue and nothing in red: their u is always
		// -1 there too. The ones with luminance are not converted.
		{ D3DFMT_V8U8, { 0, 0, 8, 0 }, { 0, 8, 8, 0 } },
	};

	const ColorLayout* FindLayout(D3DFORMAT Fmt)
	{
		for (size_t i = 0; i < sizeof(k_aLayouts) / sizeof(k_aLayouts[0]); ++i)
			if (k_aLayouts[i].Fmt == Fmt)
				return &k_aLayouts[i];
		return NULL;
	}

	void ReadColor(const ColorLayout* pL, const BYTE* p, UINT nBytes, UINT* pOut)
	{
		DWORD n = 0;
		memcpy(&n, p, nBytes);
		for (int c = 0; c < 4; ++c)
		{
			UINT nMax = (1u << pL->aBits[c]) - 1;
			pOut[c] = nMax ? (((n >> pL->aShift[c]) & nMax) * 255 + nMax / 2) / nMax : (c ? 0 : 255);
		}
	}

	void WriteColor(const ColorLayout* pL, BYTE* p, UINT nBytes, const UINT* pIn)
	{
		DWORD n = 0;
		for (int c = 0; c < 4; ++c)
		{
			UINT nMax = (1u << pL->aBits[c]) - 1;
			if (nMax && pL->Fmt == D3DFMT_V8U8)	// 1 becomes 128, that is -128, there too
				n |= ((DWORD)(int)((pIn[c] / 127.5f - 1.0f) * 128.0f + 0.5f) & 255) << pL->aShift[c];
			else if (nMax)
				n |= ((pIn[c] * nMax + 127) / 255) << pL->aShift[c];
		}
		memcpy(p, &n, nBytes);
	}
}

// ---------------------------------------------------------------------------
// Surfaces
// ---------------------------------------------------------------------------

IDirect3DSurface8::IDirect3DSurface8(const D3DSURFACE_DESC& Desc, IDirect3DBaseTexture8* pOwner, UINT nFace, UINT nLevel)
	: m_Desc(Desc), m_pOwner(pOwner), m_nFace(nFace), m_nLevel(nLevel),
	  m_nPitch(nolf2_fmt_pitch(Desc.Format, Desc.Width)), m_pBits(NULL), m_nLockFlags(0), m_bDirty(false)
{
	m_Desc.Size = m_nPitch * nolf2_fmt_rows(Desc.Format, Desc.Height);
}

IDirect3DSurface8::~IDirect3DSurface8()
{
	if (m_pBits)
		(m_pOwner ? g_Nolf2D3DMem.nTexBytes : g_Nolf2D3DMem.nSurfBytes) -= m_Desc.Size;
	free(m_pBits);
}

HRESULT IDirect3DSurface8::LockRect(D3DLOCKED_RECT* pLock, CONST RECT* pRect, DWORD Flags)
{
	pLock->pBits = NULL;
	pLock->Pitch = 0;
	if (!m_Desc.Size || (m_Desc.Usage & D3DUSAGE_DEPTHSTENCIL))
		return D3DERR_INVALIDCALL;
	if (!m_pBits)
	{
		m_pBits = (BYTE*)calloc(1, m_Desc.Size);
		if (!m_pBits)
		{
			nolf2_log("d3d8: no memory for a %ux%u surface", m_Desc.Width, m_Desc.Height);
			return E_OUTOFMEMORY;
		}
		(m_pOwner ? g_Nolf2D3DMem.nTexBytes : g_Nolf2D3DMem.nSurfBytes) += m_Desc.Size;
	}
	UINT nOffset = 0;
	if (pRect)
	{
		if (pRect->left < 0 || pRect->top < 0 || pRect->left >= pRect->right || pRect->top >= pRect->bottom
			|| (UINT)pRect->right > m_Desc.Width || (UINT)pRect->bottom > m_Desc.Height)
			return D3DERR_INVALIDCALL;
		UINT nBlock = nolf2_fmt_compressed(m_Desc.Format) ? 4 : 1;
		nOffset = pRect->top / nBlock * m_nPitch + pRect->left / nBlock * nolf2_fmt_bytes(m_Desc.Format);
	}
	pLock->pBits = m_pBits + nOffset;
	pLock->Pitch = (INT)m_nPitch;
	m_nLockFlags = Flags;
	return D3D_OK;
}

HRESULT IDirect3DSurface8::UnlockRect()
{
	if (!(m_nLockFlags & D3DLOCK_READONLY))
	{
		m_bDirty = true;
		if (m_pOwner)
			m_pOwner->m_bNew = true;
		nolf2_r_locked(D3DRTYPE_TEXTURE, m_Desc.Size);
	}
	return D3D_OK;
}

// ---------------------------------------------------------------------------
// Textures
// ---------------------------------------------------------------------------

namespace
{
	const UINT k_nMaxLevels = 12;

	UINT CountLevels(UINT w, UINT h, UINT nAsked)
	{
		UINT n = 1;
		while ((w > 1 || h > 1) && n < k_nMaxLevels)
		{
			w >>= 1;
			h >>= 1;
			++n;
		}
		return (nAsked && nAsked < n) ? nAsked : n;
	}

	D3DSURFACE_DESC MakeDesc(UINT w, UINT h, UINT nLevel, DWORD Usage, D3DFORMAT Fmt, D3DPOOL Pool)
	{
		D3DSURFACE_DESC Desc;
		memset(&Desc, 0, sizeof(Desc));
		Desc.Format = Fmt;
		Desc.Type = D3DRTYPE_SURFACE;
		Desc.Usage = Usage;
		Desc.Pool = Pool;
		Desc.Width = (w >> nLevel) ? (w >> nLevel) : 1;
		Desc.Height = (h >> nLevel) ? (h >> nLevel) : 1;
		return Desc;
	}
}

static std::mutex g_ListMutex;
static IDirect3DBaseTexture8 *g_pFirst, *g_pLast;

IDirect3DBaseTexture8::IDirect3DBaseTexture8(D3DRESOURCETYPE t) : IDirect3DResource8(t), m_nLevels(0), m_nLOD(0), m_pNext(NULL)
{
	std::lock_guard<std::mutex> l(g_ListMutex);
	m_pPrev = g_pLast;
	(g_pLast ? g_pLast->m_pNext : g_pFirst) = this;
	g_pLast = this;
}

IDirect3DBaseTexture8::~IDirect3DBaseTexture8()
{
	std::lock_guard<std::mutex> l(g_ListMutex);
	(m_pPrev ? m_pPrev->m_pNext : g_pFirst) = m_pNext;
	(m_pNext ? m_pNext->m_pPrev : g_pLast) = m_pPrev;
}

void nolf2_each_texture(bool (*pfn)(IDirect3DBaseTexture8*, void*), void* pArg)
{
	std::lock_guard<std::mutex> l(g_ListMutex);
	for (IDirect3DBaseTexture8* p = g_pLast; p && pfn(p, pArg); p = p->m_pPrev)
		;
}

IDirect3DTexture8::IDirect3DTexture8(UINT w, UINT h, UINT nLevels, DWORD Usage, D3DFORMAT Fmt, D3DPOOL Pool)
	: IDirect3DBaseTexture8(D3DRTYPE_TEXTURE), m_nGLName(0)
{
	memset(m_aLevels, 0, sizeof(m_aLevels));
	m_nLevels = CountLevels(w, h, nLevels);
	for (UINT i = 0; i < m_nLevels; ++i)
		m_aLevels[i] = new IDirect3DSurface8(MakeDesc(w, h, i, Usage, Fmt, Pool), this, 0, i);
	++g_Nolf2D3DMem.nTextures;
}

IDirect3DTexture8::~IDirect3DTexture8()
{
	nolf2_r_free_texture(this);
	for (UINT i = 0; i < m_nLevels; ++i)
		delete m_aLevels[i];
	--g_Nolf2D3DMem.nTextures;
}

HRESULT IDirect3DTexture8::GetLevelDesc(UINT n, D3DSURFACE_DESC* p)
{
	return n < m_nLevels ? m_aLevels[n]->GetDesc(p) : D3DERR_INVALIDCALL;
}

HRESULT IDirect3DTexture8::GetSurfaceLevel(UINT n, IDirect3DSurface8** pp)
{
	*pp = NULL;
	if (n >= m_nLevels)
		return D3DERR_INVALIDCALL;
	*pp = m_aLevels[n];
	AddRef();
	return D3D_OK;
}

HRESULT IDirect3DTexture8::LockRect(UINT n, D3DLOCKED_RECT* pLock, CONST RECT* pRect, DWORD Flags)
{
	return n < m_nLevels ? m_aLevels[n]->LockRect(pLock, pRect, Flags) : D3DERR_INVALIDCALL;
}

HRESULT IDirect3DTexture8::UnlockRect(UINT n)
{
	return n < m_nLevels ? m_aLevels[n]->UnlockRect() : D3DERR_INVALIDCALL;
}

IDirect3DCubeTexture8::IDirect3DCubeTexture8(UINT nEdge, UINT nLevels, DWORD Usage, D3DFORMAT Fmt, D3DPOOL Pool)
	: IDirect3DBaseTexture8(D3DRTYPE_CUBETEXTURE), m_nGLName(0)
{
	memset(m_aFaces, 0, sizeof(m_aFaces));
	m_nLevels = CountLevels(nEdge, nEdge, nLevels);
	for (UINT f = 0; f < 6; ++f)
		for (UINT i = 0; i < m_nLevels; ++i)
			m_aFaces[f][i] = new IDirect3DSurface8(MakeDesc(nEdge, nEdge, i, Usage, Fmt, Pool), this, f, i);
	++g_Nolf2D3DMem.nTextures;
}

IDirect3DCubeTexture8::~IDirect3DCubeTexture8()
{
	nolf2_r_free_texture(this);
	for (UINT f = 0; f < 6; ++f)
		for (UINT i = 0; i < m_nLevels; ++i)
			delete m_aFaces[f][i];
	--g_Nolf2D3DMem.nTextures;
}

HRESULT IDirect3DCubeTexture8::GetLevelDesc(UINT n, D3DSURFACE_DESC* p)
{
	return n < m_nLevels ? m_aFaces[0][n]->GetDesc(p) : D3DERR_INVALIDCALL;
}

HRESULT IDirect3DCubeTexture8::GetCubeMapSurface(D3DCUBEMAP_FACES Face, UINT n, IDirect3DSurface8** pp)
{
	*pp = NULL;
	if ((UINT)Face >= 6 || n >= m_nLevels)
		return D3DERR_INVALIDCALL;
	*pp = m_aFaces[Face][n];
	AddRef();
	return D3D_OK;
}

HRESULT IDirect3DCubeTexture8::LockRect(D3DCUBEMAP_FACES Face, UINT n, D3DLOCKED_RECT* pLock, CONST RECT* pRect, DWORD Flags)
{
	return ((UINT)Face < 6 && n < m_nLevels) ? m_aFaces[Face][n]->LockRect(pLock, pRect, Flags) : D3DERR_INVALIDCALL;
}

HRESULT IDirect3DCubeTexture8::UnlockRect(D3DCUBEMAP_FACES Face, UINT n)
{
	return ((UINT)Face < 6 && n < m_nLevels) ? m_aFaces[Face][n]->UnlockRect() : D3DERR_INVALIDCALL;
}

// ---------------------------------------------------------------------------
// Vertex and index buffers
// ---------------------------------------------------------------------------

namespace
{
	template <class T> HRESULT LockBuffer(T* p, UINT nOffset, UINT nSize, BYTE** ppData, DWORD Flags)
	{
		*ppData = NULL;
		if (!p->m_pBits || nOffset > p->m_Desc.Size || nSize > p->m_Desc.Size - nOffset)
			return D3DERR_INVALIDCALL;
		// A size of 0 is the whole buffer
		UINT nEnd = nSize ? nOffset + nSize : p->m_Desc.Size;
		if (!(Flags & D3DLOCK_READONLY))
		{
			if (Flags & D3DLOCK_DISCARD)
				p->m_bDiscard = true;
			if (nOffset < p->m_nDirtyLo) p->m_nDirtyLo = nOffset;
			if (nEnd > p->m_nDirtyHi) p->m_nDirtyHi = nEnd;
			Nolf2D3DPieces& P = p->m_Pieces;
			if (!(Flags & D3DLOCK_NOOVERWRITE))
				P.bWhole = true;
			else if (P.n && P.a[P.n - 1].nHi == nOffset)
				P.a[P.n - 1].nHi = nEnd;
			else if (P.n < Nolf2D3DPieces::MAX)
			{
				P.a[P.n].nLo = nOffset;
				P.a[P.n++].nHi = nEnd;
			}
			else
				P.bWhole = true;
			nolf2_r_locked(p->m_Type, nEnd - nOffset);
		}
		*ppData = p->m_pBits + nOffset;
		return D3D_OK;
	}
}

// The buffers there are: made and freed by several threads
static std::mutex g_BuffersMutex;
static std::set<IDirect3DResource8*> g_Buffers;

static void AddBuffer(IDirect3DResource8* p)
{
	std::lock_guard<std::mutex> l(g_BuffersMutex);
	g_Buffers.insert(p);
}

static void RemoveBuffer(IDirect3DResource8* p)
{
	std::lock_guard<std::mutex> l(g_BuffersMutex);
	g_Buffers.erase(p);
}

void nolf2_each_buffer(bool (*pfn)(IDirect3DResource8*, void*), void* pArg)
{
	std::lock_guard<std::mutex> l(g_BuffersMutex);
	for (IDirect3DResource8* p : g_Buffers)
		if (!pfn(p, pArg))
			break;
}

IDirect3DVertexBuffer8::IDirect3DVertexBuffer8(UINT nLength, DWORD Usage, DWORD FVF, D3DPOOL Pool)
	: IDirect3DResource8(D3DRTYPE_VERTEXBUFFER), m_pBits((BYTE*)memalign(16, nLength)), m_nGLName(0),
	  m_nDirtyLo(nLength), m_nDirtyHi(0), m_bDiscard(false)
{
	m_Desc.Format = D3DFMT_VERTEXDATA;
	m_Desc.Type = m_Type;
	m_Desc.Usage = Usage;
	m_Desc.Pool = Pool;
	m_Desc.Size = nLength;
	m_Desc.FVF = FVF;
	g_Nolf2D3DMem.nVBBytes += nLength;
	AddBuffer(this);
}

IDirect3DVertexBuffer8::~IDirect3DVertexBuffer8()
{
	RemoveBuffer(this);
	nolf2_r_free_buffer(m_Type, m_nGLName);
	g_Nolf2D3DMem.nVBBytes -= m_Desc.Size;
	free(m_pBits);
}

HRESULT IDirect3DVertexBuffer8::Lock(UINT nOffset, UINT nSize, BYTE** ppData, DWORD Flags)
{
	return LockBuffer(this, nOffset, nSize, ppData, Flags);
}

HRESULT IDirect3DVertexBuffer8::Unlock() { return D3D_OK; }

IDirect3DIndexBuffer8::IDirect3DIndexBuffer8(UINT nLength, DWORD Usage, D3DFORMAT Fmt, D3DPOOL Pool)
	: IDirect3DResource8(D3DRTYPE_INDEXBUFFER), m_pBits((BYTE*)memalign(16, nLength)), m_nGLName(0),
	  m_nDirtyLo(nLength), m_nDirtyHi(0), m_bDiscard(false)
{
	m_Desc.Format = Fmt;
	m_Desc.Type = m_Type;
	m_Desc.Usage = Usage;
	m_Desc.Pool = Pool;
	m_Desc.Size = nLength;
	g_Nolf2D3DMem.nIBBytes += nLength;
	AddBuffer(this);
}

IDirect3DIndexBuffer8::~IDirect3DIndexBuffer8()
{
	RemoveBuffer(this);
	nolf2_r_free_buffer(m_Type, m_nGLName);
	g_Nolf2D3DMem.nIBBytes -= m_Desc.Size;
	free(m_pBits);
}

HRESULT IDirect3DIndexBuffer8::Lock(UINT nOffset, UINT nSize, BYTE** ppData, DWORD Flags)
{
	return LockBuffer(this, nOffset, nSize, ppData, Flags);
}

HRESULT IDirect3DIndexBuffer8::Unlock() { return D3D_OK; }

// ---------------------------------------------------------------------------
// D3DX
// ---------------------------------------------------------------------------

HRESULT D3DXLoadSurfaceFromMemory(IDirect3DSurface8* pDst, const PALETTEENTRY*, const RECT* pDstRect,
	const void* pSrc, D3DFORMAT SrcFmt, UINT nSrcPitch, const PALETTEENTRY*, const RECT* pSrcRect,
	DWORD Filter, D3DCOLOR ColorKey)
{
	if (!pDst || !pSrc || !pSrcRect || pDstRect || ColorKey)
		return D3DERR_INVALIDCALL;
	const D3DSURFACE_DESC& Desc = pDst->m_Desc;
	UINT nSrcW = pSrcRect->right - pSrcRect->left, nSrcH = pSrcRect->bottom - pSrcRect->top;
	const UINT nSrcBytes = nolf2_fmt_bytes(SrcFmt), nDstBytes = nolf2_fmt_bytes(Desc.Format);
	const BYTE* pFrom = (const BYTE*)pSrc;

	if (nolf2_fmt_compressed(SrcFmt))
	{
		// Whole images only, and the engine's pitch is width * 2 or * 4,
		// short for the mipmaps narrower than a block: the blocks' own.
		if (pSrcRect->left || pSrcRect->top)
			return D3DERR_INVALIDCALL;
		nSrcPitch = nolf2_fmt_pitch(SrcFmt, nSrcW);
	}
	else
		pFrom += pSrcRect->top * nSrcPitch + pSrcRect->left * nSrcBytes;

	const ColorLayout *pSrcLayout = FindLayout(SrcFmt), *pDstLayout = FindLayout(Desc.Format);
	const bool bSameSize = nSrcW == Desc.Width && nSrcH == Desc.Height;
	const bool bCopy = SrcFmt == Desc.Format && (bSameSize || (Filter & 0xff) == D3DX_FILTER_NONE);
	if (!nSrcBytes || !nDstBytes || (!bCopy && (!pSrcLayout || !pDstLayout || SrcFmt == D3DFMT_V8U8)))
	{
		static int s_nLogged;
		if (s_nLogged++ < 20)
			nolf2_log("D3DXLoadSurfaceFromMemory: format %x %ux%u to %x %ux%u not converted",
				(unsigned)SrcFmt, nSrcW, nSrcH, (unsigned)Desc.Format, Desc.Width, Desc.Height);
		return D3DERR_NOTAVAILABLE;
	}

	D3DLOCKED_RECT Lock;
	HRESULT hr = pDst->LockRect(&Lock, NULL, 0);
	if (hr != D3D_OK)
		return hr;
	BYTE* pTo = (BYTE*)Lock.pBits;
	UINT w = Desc.Width, h = Desc.Height;

	if (bCopy)
	{
		if (nSrcW < w) w = nSrcW;
		if (nSrcH < h) h = nSrcH;
		UINT nRow = nolf2_fmt_pitch(SrcFmt, w), nRows = nolf2_fmt_rows(SrcFmt, h);
		for (UINT y = 0; y < nRows; ++y)
			memcpy(pTo + y * Lock.Pitch, pFrom + y * nSrcPitch, nRow);
	}
	else if (bSameSize || (Filter & 0xff) != D3DX_FILTER_LINEAR)
	{
		if (nSrcW < w) w = nSrcW;
		if (nSrcH < h) h = nSrcH;
		for (UINT y = 0; y < h; ++y)
			for (UINT x = 0; x < w; ++x)
			{
				UINT c[4];
				ReadColor(pSrcLayout, pFrom + y * nSrcPitch + x * nSrcBytes, nSrcBytes, c);
				WriteColor(pDstLayout, pTo + y * Lock.Pitch + x * nDstBytes, nDstBytes, c);
			}
	}
	else
	{
		// Bilinear between texel centres: at half size, the mean of 2x2
		for (UINT y = 0; y < h; ++y)
		{
			float fy = (y + 0.5f) * nSrcH / h - 0.5f;
			if (fy < 0.0f) fy = 0.0f;
			UINT y0 = (UINT)fy, y1 = y0 + 1 < nSrcH ? y0 + 1 : nSrcH - 1;
			float ty = fy - y0;
			for (UINT x = 0; x < w; ++x)
			{
				float fx = (x + 0.5f) * nSrcW / w - 0.5f;
				if (fx < 0.0f) fx = 0.0f;
				UINT x0 = (UINT)fx, x1 = x0 + 1 < nSrcW ? x0 + 1 : nSrcW - 1;
				float tx = fx - x0;
				UINT a[4], b[4], c[4], d[4], o[4];
				ReadColor(pSrcLayout, pFrom + y0 * nSrcPitch + x0 * nSrcBytes, nSrcBytes, a);
				ReadColor(pSrcLayout, pFrom + y0 * nSrcPitch + x1 * nSrcBytes, nSrcBytes, b);
				ReadColor(pSrcLayout, pFrom + y1 * nSrcPitch + x0 * nSrcBytes, nSrcBytes, c);
				ReadColor(pSrcLayout, pFrom + y1 * nSrcPitch + x1 * nSrcBytes, nSrcBytes, d);
				for (int i = 0; i < 4; ++i)
					o[i] = (UINT)((a[i] * (1 - tx) + b[i] * tx) * (1 - ty) + (c[i] * (1 - tx) + d[i] * tx) * ty + 0.5f);
				WriteColor(pDstLayout, pTo + y * Lock.Pitch + x * nDstBytes, nDstBytes, o);
			}
		}
	}
	return pDst->UnlockRect();
}
