// ----------------------------------------------------------------------------
// d3d8_device.cpp: the port's Direct3D 8 object and device (vita/platform/
// d3d8/d3d8.h), under the engine's own renderer (render_a, unchanged). The
// device keeps the full state, with Direct3D 8's documented defaults, and
// hands each draw to the backend (d3d8_backend.h).
//
// One adapter, one device (HAL), one mode: the Vita's 960x544 screen.
// ----------------------------------------------------------------------------

#include "d3d8_backend.h"
#include "d3dx8.h"

#include <string.h>

namespace
{
	const UINT k_nWidth = 960, k_nHeight = 544;

	const D3DMATRIX& Identity()
	{
		static D3DMATRIX s_m;
		if (s_m._11 != 1.0f)
			s_m._11 = s_m._22 = s_m._33 = s_m._44 = 1.0f;
		return s_m;
	}

	DWORD F2DW(float f) { DWORD n; memcpy(&n, &f, sizeof(n)); return n; }

	template <class T> void Assign(T*& pSlot, T* pNew)
	{
		if (pNew)
			pNew->AddRef();
		if (pSlot)
			pSlot->Release();
		pSlot = pNew;
	}

	template <class T> HRESULT Return(T* p, T** pp)
	{
		*pp = p;
		if (p)
			p->AddRef();
		return D3D_OK;
	}

	bool TextureFormat(D3DFORMAT Fmt)
	{
		switch ((DWORD)Fmt)
		{
		case D3DFMT_A8R8G8B8: case D3DFMT_X8R8G8B8: case D3DFMT_R5G6B5: case D3DFMT_X1R5G5B5:
		case D3DFMT_A1R5G5B5: case D3DFMT_A4R4G4B4: case D3DFMT_V8U8: case D3DFMT_X8L8V8U8:
		case D3DFMT_DXT1: case D3DFMT_DXT3: case D3DFMT_DXT5:
			return true;
		default:
			return false;
		}
	}

	bool TargetFormat(D3DFORMAT Fmt)
	{
		return Fmt == D3DFMT_A8R8G8B8 || Fmt == D3DFMT_X8R8G8B8 || Fmt == D3DFMT_R5G6B5;
	}

	bool DepthFormat(D3DFORMAT Fmt)
	{
		return Fmt == D3DFMT_D24S8 || Fmt == D3DFMT_D24X8 || Fmt == D3DFMT_D16;
	}

	void FillCaps(D3DCAPS8* p)
	{
		memset(p, 0, sizeof(*p));
		p->DeviceType = D3DDEVTYPE_HAL;
		p->Caps2 = D3DCAPS2_CANRENDERWINDOWED;
		p->DevCaps = D3DDEVCAPS_HWTRANSFORMANDLIGHT;
		p->RasterCaps = D3DPRASTERCAPS_DITHER | D3DPRASTERCAPS_ZTEST | D3DPRASTERCAPS_FOGVERTEX | D3DPRASTERCAPS_FOGTABLE
			| D3DPRASTERCAPS_MIPMAPLODBIAS | D3DPRASTERCAPS_ZBIAS | D3DPRASTERCAPS_WFOG;
		p->ZCmpCaps = p->AlphaCmpCaps = 0xff;
		p->SrcBlendCaps = p->DestBlendCaps = 0x1fff;
		p->TextureCaps = D3DPTEXTURECAPS_PERSPECTIVE | D3DPTEXTURECAPS_ALPHA | D3DPTEXTURECAPS_PROJECTED
			| D3DPTEXTURECAPS_CUBEMAP | D3DPTEXTURECAPS_MIPMAP | D3DPTEXTURECAPS_MIPCUBEMAP | D3DPTEXTURECAPS_POW2;
		p->MaxTextureWidth = p->MaxTextureHeight = 4096;
		p->MaxTextureRepeat = 8192;
		p->MaxTextureAspectRatio = 4096;
		p->MaxAnisotropy = 1;
		p->MaxVertexW = 1e10f;
		p->StencilCaps = 0xff;
		p->FVFCaps = 8;
		p->TextureOpCaps = 0x03ffffff & ~D3DTEXOPCAPS_PREMODULATE;
		p->MaxTextureBlendStages = 8;
		p->MaxSimultaneousTextures = 4;
		p->MaxActiveLights = 8;
		// Skinning: four matrices a vertex, or a palette a vertex shader's
		// uniforms can hold (render_a compares twice a mesh's bone range)
		p->MaxVertexBlendMatrices = 4;
		p->MaxVertexBlendMatrixIndex = 127;
		p->MaxPointSize = 64.0f;
		p->MaxPrimitiveCount = p->MaxVertexIndex = 0xffff;
		p->MaxStreams = NOLF2_D3D_STREAMS;
		p->MaxStreamStride = 255;
		p->PixelShaderVersion = D3DPS_VERSION(1, 1);
		p->MaxPixelShaderValue = 1.0f;
	}
}

UINT nolf2_prim_verts(D3DPRIMITIVETYPE Type, UINT nPrims)
{
	switch (Type)
	{
	case D3DPT_POINTLIST: return nPrims;
	case D3DPT_LINELIST: return nPrims * 2;
	case D3DPT_LINESTRIP: return nPrims + 1;
	case D3DPT_TRIANGLELIST: return nPrims * 3;
	case D3DPT_TRIANGLESTRIP: case D3DPT_TRIANGLEFAN: return nPrims + 2;
	default: return 0;
	}
}

// ---------------------------------------------------------------------------
// IDirect3D8
// ---------------------------------------------------------------------------

IDirect3D8* Direct3DCreate8(UINT) { return new IDirect3D8; }

HRESULT IDirect3D8::GetAdapterIdentifier(UINT, DWORD, D3DADAPTER_IDENTIFIER8* pId)
{
	memset(pId, 0, sizeof(*pId));
	strcpy(pId->Driver, "Vita");
	strcpy(pId->Description, "PS Vita");
	return D3D_OK;
}

HRESULT IDirect3D8::GetAdapterDisplayMode(UINT, D3DDISPLAYMODE* pMode)
{
	pMode->Width = k_nWidth;
	pMode->Height = k_nHeight;
	pMode->RefreshRate = 60;
	pMode->Format = D3DFMT_X8R8G8B8;
	return D3D_OK;
}

HRESULT IDirect3D8::CheckDeviceType(UINT, D3DDEVTYPE Type, D3DFORMAT Display, D3DFORMAT Back, BOOL)
{
	return (Type == D3DDEVTYPE_HAL && Display == D3DFMT_X8R8G8B8 && TargetFormat(Back)) ? D3D_OK : D3DERR_NOTAVAILABLE;
}

HRESULT IDirect3D8::CheckDeviceFormat(UINT, D3DDEVTYPE, D3DFORMAT, DWORD Usage, D3DRESOURCETYPE, D3DFORMAT Fmt)
{
	bool bOK = (Usage & D3DUSAGE_DEPTHSTENCIL) ? DepthFormat(Fmt)
		: (Usage & D3DUSAGE_RENDERTARGET) ? TargetFormat(Fmt) : TextureFormat(Fmt);
	return bOK ? D3D_OK : D3DERR_NOTAVAILABLE;
}

HRESULT IDirect3D8::CheckDeviceMultiSampleType(UINT, D3DDEVTYPE, D3DFORMAT, BOOL, D3DMULTISAMPLE_TYPE Type)
{
	// The GPU's own: none, 2 and 4
	return Type == D3DMULTISAMPLE_NONE || Type == D3DMULTISAMPLE_2_SAMPLES || Type == D3DMULTISAMPLE_4_SAMPLES ? D3D_OK : D3DERR_NOTAVAILABLE;
}

HRESULT IDirect3D8::GetDeviceCaps(UINT, D3DDEVTYPE Type, D3DCAPS8* pCaps)
{
	FillCaps(pCaps);
	return Type == D3DDEVTYPE_HAL ? D3D_OK : D3DERR_NOTAVAILABLE;
}

HRESULT IDirect3D8::CreateDevice(UINT, D3DDEVTYPE Type, HWND, DWORD, D3DPRESENT_PARAMETERS* pPP, IDirect3DDevice8** ppDevice)
{
	*ppDevice = NULL;
	if (Type != D3DDEVTYPE_HAL)
		return D3DERR_NOTAVAILABLE;
	IDirect3DDevice8* pDevice = new IDirect3DDevice8(this, *pPP);
	if (!nolf2_r_init(pDevice))
	{
		pDevice->Release();
		return D3DERR_NOTAVAILABLE;
	}
	nolf2_log("d3d8: device %ux%u, back buffer %x, depth %x", pPP->BackBufferWidth, pPP->BackBufferHeight,
		(unsigned)pPP->BackBufferFormat, (unsigned)pPP->AutoDepthStencilFormat);
	*ppDevice = pDevice;
	return D3D_OK;
}

// ---------------------------------------------------------------------------
// IDirect3DDevice8: creation and the frame
// ---------------------------------------------------------------------------

HRESULT IDirect3DDevice8::Unused(const char* pName)
{
	static const char* s_aSeen[64];
	static int s_nSeen;
	for (int i = 0; i < s_nSeen; ++i)
		if (s_aSeen[i] == pName)
			return D3DERR_NOTAVAILABLE;
	if (s_nSeen < 64)
		s_aSeen[s_nSeen++] = pName;
	nolf2_log("d3d8: %s is not implemented", pName);
	return D3DERR_NOTAVAILABLE;
}

namespace
{
	IDirect3DSurface8* NewSurface(UINT w, UINT h, D3DFORMAT Fmt, DWORD Usage, D3DPOOL Pool)
	{
		D3DSURFACE_DESC Desc;
		memset(&Desc, 0, sizeof(Desc));
		Desc.Format = Fmt;
		Desc.Type = D3DRTYPE_SURFACE;
		Desc.Usage = Usage;
		Desc.Pool = Pool;
		Desc.Width = w;
		Desc.Height = h;
		return new IDirect3DSurface8(Desc, NULL, 0, 0);
	}

	void SetDefaults(IDirect3DDevice8* p)
	{
		Nolf2D3DState& s = p->m_State;
		DWORD* rs = s.aRS;
		memset(rs, 0, sizeof(s.aRS));
		rs[D3DRS_ZENABLE] = p->m_PP.EnableAutoDepthStencil ? D3DZB_TRUE : D3DZB_FALSE;
		rs[D3DRS_FILLMODE] = D3DFILL_SOLID;
		rs[D3DRS_SHADEMODE] = D3DSHADE_GOURAUD;
		rs[D3DRS_ZWRITEENABLE] = TRUE;
		rs[D3DRS_LASTPIXEL] = TRUE;
		rs[D3DRS_SRCBLEND] = D3DBLEND_ONE;
		rs[D3DRS_DESTBLEND] = D3DBLEND_ZERO;
		rs[D3DRS_CULLMODE] = D3DCULL_CCW;
		rs[D3DRS_ZFUNC] = D3DCMP_LESSEQUAL;
		rs[D3DRS_ALPHAFUNC] = D3DCMP_ALWAYS;
		rs[D3DRS_FOGEND] = rs[D3DRS_FOGDENSITY] = F2DW(1.0f);
		rs[D3DRS_STENCILFAIL] = rs[D3DRS_STENCILZFAIL] = rs[D3DRS_STENCILPASS] = D3DSTENCILOP_KEEP;
		rs[D3DRS_STENCILFUNC] = D3DCMP_ALWAYS;
		rs[D3DRS_STENCILMASK] = rs[D3DRS_STENCILWRITEMASK] = 0xffffffff;
		rs[D3DRS_TEXTUREFACTOR] = 0xffffffff;
		rs[D3DRS_CLIPPING] = rs[D3DRS_LIGHTING] = rs[D3DRS_COLORVERTEX] = rs[D3DRS_LOCALVIEWER] = TRUE;
		rs[D3DRS_DIFFUSEMATERIALSOURCE] = D3DMCS_COLOR1;
		rs[D3DRS_SPECULARMATERIALSOURCE] = D3DMCS_COLOR2;
		rs[D3DRS_POINTSIZE] = rs[D3DRS_POINTSIZE_MIN] = rs[D3DRS_POINTSCALE_A] = F2DW(1.0f);
		rs[D3DRS_POINTSIZE_MAX] = F2DW(64.0f);
		rs[D3DRS_MULTISAMPLEANTIALIAS] = TRUE;
		rs[D3DRS_MULTISAMPLEMASK] = 0xffffffff;
		rs[D3DRS_PATCHSEGMENTS] = F2DW(1.0f);
		rs[D3DRS_COLORWRITEENABLE] = 0xf;
		rs[D3DRS_BLENDOP] = D3DBLENDOP_ADD;
		rs[D3DRS_POSITIONORDER] = 3;	// D3DORDER_CUBIC
		rs[D3DRS_NORMALORDER] = 1;		// D3DORDER_LINEAR
		for (UINT i = 0; i < NOLF2_D3D_STAGES; ++i)
		{
			DWORD* t = s.aTSS[i];
			memset(t, 0, sizeof(s.aTSS[i]));
			t[D3DTSS_COLOROP] = i ? D3DTOP_DISABLE : D3DTOP_MODULATE;
			t[D3DTSS_ALPHAOP] = i ? D3DTOP_DISABLE : D3DTOP_SELECTARG1;
			t[D3DTSS_COLORARG1] = t[D3DTSS_ALPHAARG1] = D3DTA_TEXTURE;
			t[D3DTSS_COLORARG2] = t[D3DTSS_ALPHAARG2] = D3DTA_CURRENT;
			t[D3DTSS_COLORARG0] = t[D3DTSS_ALPHAARG0] = t[D3DTSS_RESULTARG] = D3DTA_CURRENT;
			t[D3DTSS_TEXCOORDINDEX] = i;
			t[D3DTSS_ADDRESSU] = t[D3DTSS_ADDRESSV] = t[D3DTSS_ADDRESSW] = D3DTADDRESS_WRAP;
			t[D3DTSS_MAGFILTER] = t[D3DTSS_MINFILTER] = D3DTEXF_POINT;
			t[D3DTSS_MAXANISOTROPY] = 1;
			s.aTex[i] = Identity();
		}
		s.mView = s.mProj = Identity();
		for (UINT i = 0; i < NOLF2_D3D_WORLDS; ++i)
			p->m_aWorld[i] = Identity();
		s.Viewport.X = s.Viewport.Y = 0;
		s.Viewport.Width = p->m_PP.BackBufferWidth;
		s.Viewport.Height = p->m_PP.BackBufferHeight;
		s.Viewport.MinZ = 0.0f;
		s.Viewport.MaxZ = 1.0f;
		memset(&s.Material, 0, sizeof(s.Material));
		s.nVertexShader = s.nPixelShader = 0;
		memset(s.aPSConst, 0, sizeof(s.aPSConst));
		s.nBaseVertex = 0;
		memset(p->m_aLights, 0, sizeof(p->m_aLights));
		memset(p->m_aLightOn, 0, sizeof(p->m_aLightOn));
		++p->m_nSerial;
		memset(&p->m_Dirty, 0xff, sizeof(p->m_Dirty));
	}

	void ReleaseBindings(IDirect3DDevice8* p)
	{
		for (UINT i = 0; i < NOLF2_D3D_STAGES; ++i)
		{
			Assign<IDirect3DBaseTexture8>(p->m_State.aTextures[i], NULL);
			p->m_State.aTexKind[i] = NOLF2_TEX_NONE;
		}
		for (UINT i = 0; i < NOLF2_D3D_STREAMS; ++i)
		{
			Assign<IDirect3DVertexBuffer8>(p->m_State.aStreams[i].p, NULL);
			p->m_State.aStreams[i].nStride = 0;
		}
		Assign<IDirect3DIndexBuffer8>(p->m_State.pIndices, NULL);
	}

	void MakeBuffers(IDirect3DDevice8* p)
	{
		const D3DPRESENT_PARAMETERS& PP = p->m_PP;
		p->m_pBack = NewSurface(PP.BackBufferWidth, PP.BackBufferHeight, PP.BackBufferFormat, D3DUSAGE_RENDERTARGET, D3DPOOL_DEFAULT);
		p->m_pAutoDepth = PP.EnableAutoDepthStencil
			? NewSurface(PP.BackBufferWidth, PP.BackBufferHeight, PP.AutoDepthStencilFormat, D3DUSAGE_DEPTHSTENCIL, D3DPOOL_DEFAULT) : NULL;
		Assign(p->m_pTarget, p->m_pBack);
		Assign(p->m_pDepth, p->m_pAutoDepth);
	}

	void FreeBuffers(IDirect3DDevice8* p)
	{
		Assign<IDirect3DSurface8>(p->m_pTarget, NULL);
		Assign<IDirect3DSurface8>(p->m_pDepth, NULL);
		if (p->m_pBack) p->m_pBack->Release();
		if (p->m_pAutoDepth) p->m_pAutoDepth->Release();
		p->m_pBack = p->m_pAutoDepth = NULL;
	}
}

IDirect3DDevice8::IDirect3DDevice8(IDirect3D8* pD3D, const D3DPRESENT_PARAMETERS& PP)
	: m_nSerial(0), m_PP(PP), m_pD3D(pD3D), m_pBack(NULL), m_pAutoDepth(NULL), m_pTarget(NULL), m_pDepth(NULL), m_bScene(false)
{
	memset(&m_State, 0, sizeof(m_State));
	m_pD3D->AddRef();
	for (int i = 0; i < 256; ++i)
		m_Gamma.red[i] = m_Gamma.green[i] = m_Gamma.blue[i] = (WORD)(i * 257);
	MakeBuffers(this);
	SetDefaults(this);
}

IDirect3DDevice8::~IDirect3DDevice8()
{
	ReleaseBindings(this);
	nolf2_r_term();
	FreeBuffers(this);
	m_pD3D->Release();
}

UINT IDirect3DDevice8::GetAvailableTextureMem() { return 96u * 1024 * 1024; }
HRESULT IDirect3DDevice8::GetDirect3D(IDirect3D8** pp) { return Return(m_pD3D, pp); }
HRESULT IDirect3DDevice8::GetDeviceCaps(D3DCAPS8* p) { FillCaps(p); return D3D_OK; }
HRESULT IDirect3DDevice8::GetDisplayMode(D3DDISPLAYMODE* p) { return m_pD3D->GetAdapterDisplayMode(0, p); }

HRESULT IDirect3DDevice8::GetCreationParameters(D3DDEVICE_CREATION_PARAMETERS* p)
{
	p->AdapterOrdinal = 0;
	p->DeviceType = D3DDEVTYPE_HAL;
	p->hFocusWindow = m_PP.hDeviceWindow;
	p->BehaviorFlags = D3DCREATE_MIXED_VERTEXPROCESSING;
	return D3D_OK;
}

HRESULT IDirect3DDevice8::Reset(D3DPRESENT_PARAMETERS* pPP)
{
	ReleaseBindings(this);
	FreeBuffers(this);
	m_PP = *pPP;
	MakeBuffers(this);
	SetDefaults(this);
	nolf2_r_set_target(this);
	return D3D_OK;
}

HRESULT IDirect3DDevice8::Present(CONST RECT*, CONST RECT*, HWND, CONST RGNDATA*)
{
	nolf2_r_present(this);
	return D3D_OK;
}

HRESULT IDirect3DDevice8::GetBackBuffer(UINT, D3DBACKBUFFER_TYPE, IDirect3DSurface8** pp) { return Return(m_pBack, pp); }
void IDirect3DDevice8::SetGammaRamp(DWORD, CONST D3DGAMMARAMP* p) { m_Gamma = *p; nolf2_r_gamma(p); }
void IDirect3DDevice8::GetGammaRamp(D3DGAMMARAMP* p) { *p = m_Gamma; }

HRESULT IDirect3DDevice8::BeginScene()
{
	if (m_bScene)
		return D3DERR_INVALIDCALL;
	m_bScene = true;
	return D3D_OK;
}

HRESULT IDirect3DDevice8::EndScene()
{
	if (!m_bScene)
		return D3DERR_INVALIDCALL;
	m_bScene = false;
	return D3D_OK;
}

HRESULT IDirect3DDevice8::Clear(DWORD nRects, CONST D3DRECT* pRects, DWORD Flags, D3DCOLOR Color, float Z, DWORD Stencil)
{
	nolf2_r_clear(this, nRects, pRects, Flags, Color, Z, Stencil);
	return D3D_OK;
}

// ---------------------------------------------------------------------------
// Resources
// ---------------------------------------------------------------------------

HRESULT IDirect3DDevice8::CreateTexture(UINT w, UINT h, UINT nLevels, DWORD Usage, D3DFORMAT Fmt, D3DPOOL Pool, IDirect3DTexture8** pp)
{
	*pp = NULL;
	if (!w || !h || !((Usage & D3DUSAGE_RENDERTARGET) ? TargetFormat(Fmt) : TextureFormat(Fmt)))
	{
		nolf2_log("d3d8: CreateTexture %ux%u format %x usage %x refused", w, h, (unsigned)Fmt, (unsigned)Usage);
		return D3DERR_NOTAVAILABLE;
	}
	*pp = new IDirect3DTexture8(w, h, nLevels, Usage, Fmt, Pool);
	return D3D_OK;
}

HRESULT IDirect3DDevice8::CreateCubeTexture(UINT nEdge, UINT nLevels, DWORD Usage, D3DFORMAT Fmt, D3DPOOL Pool, IDirect3DCubeTexture8** pp)
{
	*pp = NULL;
	if (!nEdge || !TextureFormat(Fmt))
		return D3DERR_NOTAVAILABLE;
	*pp = new IDirect3DCubeTexture8(nEdge, nLevels, Usage, Fmt, Pool);
	return D3D_OK;
}

HRESULT IDirect3DDevice8::CreateVertexBuffer(UINT nLength, DWORD Usage, DWORD FVF, D3DPOOL Pool, IDirect3DVertexBuffer8** pp)
{
	*pp = NULL;
	if (!nLength)
		return D3DERR_INVALIDCALL;
	IDirect3DVertexBuffer8* p = new IDirect3DVertexBuffer8(nLength, Usage, FVF, Pool);
	if (!p->m_pBits)
	{
		p->Release();
		return E_OUTOFMEMORY;
	}
	*pp = p;
	return D3D_OK;
}

HRESULT IDirect3DDevice8::CreateIndexBuffer(UINT nLength, DWORD Usage, D3DFORMAT Fmt, D3DPOOL Pool, IDirect3DIndexBuffer8** pp)
{
	*pp = NULL;
	if (!nLength || Fmt != D3DFMT_INDEX16)
		return D3DERR_INVALIDCALL;
	IDirect3DIndexBuffer8* p = new IDirect3DIndexBuffer8(nLength, Usage, Fmt, Pool);
	if (!p->m_pBits)
	{
		p->Release();
		return E_OUTOFMEMORY;
	}
	*pp = p;
	return D3D_OK;
}

HRESULT IDirect3DDevice8::CreateRenderTarget(UINT w, UINT h, D3DFORMAT Fmt, D3DMULTISAMPLE_TYPE, BOOL, IDirect3DSurface8** pp)
{
	*pp = TargetFormat(Fmt) ? NewSurface(w, h, Fmt, D3DUSAGE_RENDERTARGET, D3DPOOL_DEFAULT) : NULL;
	return *pp ? D3D_OK : D3DERR_NOTAVAILABLE;
}

HRESULT IDirect3DDevice8::CreateDepthStencilSurface(UINT w, UINT h, D3DFORMAT Fmt, D3DMULTISAMPLE_TYPE, IDirect3DSurface8** pp)
{
	*pp = DepthFormat(Fmt) ? NewSurface(w, h, Fmt, D3DUSAGE_DEPTHSTENCIL, D3DPOOL_DEFAULT) : NULL;
	return *pp ? D3D_OK : D3DERR_NOTAVAILABLE;
}

HRESULT IDirect3DDevice8::CreateImageSurface(UINT w, UINT h, D3DFORMAT Fmt, IDirect3DSurface8** pp)
{
	*pp = nolf2_fmt_bytes(Fmt) ? NewSurface(w, h, Fmt, 0, D3DPOOL_SYSTEMMEM) : NULL;
	return *pp ? D3D_OK : D3DERR_NOTAVAILABLE;
}

HRESULT IDirect3DDevice8::CopyRects(IDirect3DSurface8* pSrc, CONST RECT* pRects, UINT nRects, IDirect3DSurface8* pDst, CONST POINT* pPoints)
{
	if (!pSrc || !pDst || pSrc->m_Desc.Format != pDst->m_Desc.Format || nolf2_fmt_compressed(pSrc->m_Desc.Format))
		return D3DERR_INVALIDCALL;
	D3DLOCKED_RECT S, D;
	HRESULT hr = pSrc->LockRect(&S, NULL, D3DLOCK_READONLY);
	if (hr != D3D_OK || (hr = pDst->LockRect(&D, NULL, 0)) != D3D_OK)
		return hr;
	const UINT nBytes = nolf2_fmt_bytes(pSrc->m_Desc.Format);
	RECT Whole = { 0, 0, (LONG)pSrc->m_Desc.Width, (LONG)pSrc->m_Desc.Height };
	for (UINT i = 0; i < (pRects ? nRects : 1); ++i)
	{
		const RECT& r = pRects ? pRects[i] : Whole;
		LONG x = pPoints ? pPoints[i].x : r.left, y = pPoints ? pPoints[i].y : r.top;
		LONG w = r.right - r.left, h = r.bottom - r.top;
		if (r.left < 0 || r.top < 0 || w <= 0 || h <= 0 || r.right > Whole.right || r.bottom > Whole.bottom
			|| x < 0 || y < 0 || x + w > (LONG)pDst->m_Desc.Width || y + h > (LONG)pDst->m_Desc.Height)
		{
			hr = D3DERR_INVALIDCALL;
			break;
		}
		for (LONG n = 0; n < h; ++n)
			memmove((BYTE*)D.pBits + (y + n) * D.Pitch + x * nBytes,
				(const BYTE*)S.pBits + (r.top + n) * S.Pitch + r.left * nBytes, w * nBytes);
	}
	pSrc->UnlockRect();
	pDst->UnlockRect();
	return hr;
}

HRESULT IDirect3DDevice8::UpdateTexture(IDirect3DBaseTexture8*, IDirect3DBaseTexture8*) { return Unused("UpdateTexture"); }
HRESULT IDirect3DDevice8::GetFrontBuffer(IDirect3DSurface8*) { return Unused("GetFrontBuffer"); }

// ---------------------------------------------------------------------------
// Targets and state
// ---------------------------------------------------------------------------

HRESULT IDirect3DDevice8::SetRenderTarget(IDirect3DSurface8* pTarget, IDirect3DSurface8* pDepth)
{
	if (pTarget)
	{
		if (!(pTarget->m_Desc.Usage & D3DUSAGE_RENDERTARGET))
			return D3DERR_INVALIDCALL;
		Assign(m_pTarget, pTarget);
	}
	Assign(m_pDepth, pDepth);
	// As Direct3D does, the viewport becomes the whole new target
	m_State.Viewport.X = m_State.Viewport.Y = 0;
	m_State.Viewport.Width = m_pTarget->m_Desc.Width;
	m_State.Viewport.Height = m_pTarget->m_Desc.Height;
	m_State.Viewport.MinZ = 0.0f;
	m_State.Viewport.MaxZ = 1.0f;
	nolf2_r_set_target(this);
	return D3D_OK;
}

HRESULT IDirect3DDevice8::GetRenderTarget(IDirect3DSurface8** pp) { return Return(m_pTarget, pp); }

HRESULT IDirect3DDevice8::GetDepthStencilSurface(IDirect3DSurface8** pp)
{
	Return(m_pDepth, pp);
	return m_pDepth ? D3D_OK : NOLF2_D3DERR(2150);	// D3DERR_NOTFOUND
}

namespace
{
	void MarkMatrix(IDirect3DDevice8* p, DWORD n)
	{
		if (n >= 256)
			p->m_Dirty.aWorld[(n - 256) >> 5] |= 1u << (n & 31);
		else
			p->m_Dirty.nOther |= n == D3DTS_VIEW ? NOLF2_DIRTY_VIEW : n == D3DTS_PROJECTION ? NOLF2_DIRTY_PROJ
				: NOLF2_DIRTY_TEX0 << (n - D3DTS_TEXTURE0);
		++p->m_nSerial;
	}

	D3DMATRIX* FindMatrix(IDirect3DDevice8* p, DWORD n)
	{
		if (n == D3DTS_VIEW) return &p->m_State.mView;
		if (n == D3DTS_PROJECTION) return &p->m_State.mProj;
		if (n >= D3DTS_TEXTURE0 && n <= D3DTS_TEXTURE7) return &p->m_State.aTex[n - D3DTS_TEXTURE0];
		if (n >= 256 && n < 256 + NOLF2_D3D_WORLDS) return &p->m_aWorld[n - 256];
		return NULL;
	}
}

HRESULT IDirect3DDevice8::SetTransform(D3DTRANSFORMSTATETYPE State, CONST D3DMATRIX* p)
{
	D3DMATRIX* pTo = FindMatrix(this, State);
	if (!pTo || !p)
		return D3DERR_INVALIDCALL;
	*pTo = *p;
	MarkMatrix(this, State);
	return D3D_OK;
}

HRESULT IDirect3DDevice8::GetTransform(D3DTRANSFORMSTATETYPE State, D3DMATRIX* p)
{
	D3DMATRIX* pFrom = FindMatrix(this, State);
	if (!pFrom || !p)
		return D3DERR_INVALIDCALL;
	*p = *pFrom;
	return D3D_OK;
}

HRESULT IDirect3DDevice8::MultiplyTransform(D3DTRANSFORMSTATETYPE State, CONST D3DMATRIX* p)
{
	D3DMATRIX* pTo = FindMatrix(this, State);
	if (!pTo || !p)
		return D3DERR_INVALIDCALL;
	*pTo = D3DXMATRIX(*p) * D3DXMATRIX(*pTo);
	MarkMatrix(this, State);
	return D3D_OK;
}

HRESULT IDirect3DDevice8::SetViewport(CONST D3DVIEWPORT8* p)
{
	if (p->X + p->Width > m_pTarget->m_Desc.Width || p->Y + p->Height > m_pTarget->m_Desc.Height)
		return D3DERR_INVALIDCALL;
	m_State.Viewport = *p;
	return D3D_OK;
}

HRESULT IDirect3DDevice8::SetLight(DWORD n, CONST D3DLIGHT8* p)
{
	if (n >= NOLF2_D3D_LIGHTS)
		return D3DERR_INVALIDCALL;
	m_aLights[n] = *p;
	m_Dirty.aLights[n >> 5] |= 1u << (n & 31);
	++m_nSerial;
	return D3D_OK;
}

HRESULT IDirect3DDevice8::GetLight(DWORD n, D3DLIGHT8* p)
{
	if (n >= NOLF2_D3D_LIGHTS)
		return D3DERR_INVALIDCALL;
	*p = m_aLights[n];
	return D3D_OK;
}

HRESULT IDirect3DDevice8::LightEnable(DWORD n, BOOL bEnable)
{
	if (n >= NOLF2_D3D_LIGHTS)
		return D3DERR_INVALIDCALL;
	m_aLightOn[n] = bEnable != 0;
	++m_nSerial;
	return D3D_OK;
}

HRESULT IDirect3DDevice8::GetLightEnable(DWORD n, BOOL* p)
{
	if (n >= NOLF2_D3D_LIGHTS)
		return D3DERR_INVALIDCALL;
	*p = m_aLightOn[n];
	return D3D_OK;
}

HRESULT IDirect3DDevice8::GetTexture(DWORD nStage, IDirect3DBaseTexture8** pp)
{
	*pp = NULL;
	return nStage < NOLF2_D3D_STAGES ? Return(m_State.aTextures[nStage], pp) : D3DERR_INVALIDCALL;
}

HRESULT IDirect3DDevice8::SetTexture(DWORD nStage, IDirect3DBaseTexture8* p)
{
	if (nStage >= NOLF2_D3D_STAGES)
		return D3DERR_INVALIDCALL;
	Assign(m_State.aTextures[nStage], p);
	BYTE nKind = NOLF2_TEX_NONE;
	if (p)
	{
		nKind = p->m_Type == D3DRTYPE_CUBETEXTURE ? NOLF2_TEX_CUBE : NOLF2_TEX_2D;
		if (nKind == NOLF2_TEX_2D)
		{
			const D3DFORMAT f = ((IDirect3DTexture8*)p)->m_aLevels[0]->m_Desc.Format;
			if (f == D3DFMT_V8U8 || f == D3DFMT_X8L8V8U8)
				nKind = NOLF2_TEX_BUMP;
		}
	}
	m_State.aTexKind[nStage] = nKind;
	return D3D_OK;
}

HRESULT IDirect3DDevice8::SetStreamSource(UINT n, IDirect3DVertexBuffer8* p, UINT nStride)
{
	if (n >= NOLF2_D3D_STREAMS)
		return D3DERR_INVALIDCALL;
	Assign(m_State.aStreams[n].p, p);
	m_State.aStreams[n].nStride = nStride;
	return D3D_OK;
}

HRESULT IDirect3DDevice8::GetStreamSource(UINT n, IDirect3DVertexBuffer8** pp, UINT* pStride)
{
	*pp = NULL;
	if (n >= NOLF2_D3D_STREAMS)
		return D3DERR_INVALIDCALL;
	*pStride = m_State.aStreams[n].nStride;
	return Return(m_State.aStreams[n].p, pp);
}

HRESULT IDirect3DDevice8::SetIndices(IDirect3DIndexBuffer8* p, UINT nBase)
{
	Assign(m_State.pIndices, p);
	m_State.nBaseVertex = nBase;
	return D3D_OK;
}

HRESULT IDirect3DDevice8::GetIndices(IDirect3DIndexBuffer8** pp, UINT* pBase)
{
	*pBase = m_State.nBaseVertex;
	return Return(m_State.pIndices, pp);
}

// One pass always: the backend builds a shader for any state it is given
HRESULT IDirect3DDevice8::ValidateDevice(DWORD* pPasses)
{
	*pPasses = 1;
	return D3D_OK;
}

// ---------------------------------------------------------------------------
// Pixel shaders: the game has three (PS\*.ps), so a handle is enough here;
// the backend knows them by their tokens' checksum.
// ---------------------------------------------------------------------------

HRESULT IDirect3DDevice8::CreatePixelShader(CONST DWORD* pFunction, DWORD* pHandle)
{
	// FNV-1a of the tokens up to the end token
	DWORD nHash = 2166136261u;
	for (UINT i = 0; i < 1024; ++i)
	{
		DWORD n;
		memcpy(&n, pFunction + i, sizeof(n));
		if (n == 0x0000ffff)
		{
			*pHandle = nHash ? nHash : 1;
			nolf2_log("d3d8: pixel shader %08x, %u tokens", (unsigned)*pHandle, i + 1);
			return D3D_OK;
		}
		nHash = (nHash ^ n) * 16777619u;
	}
	*pHandle = 0;
	return D3DERR_INVALIDCALL;
}

HRESULT IDirect3DDevice8::SetPixelShader(DWORD n) { m_State.nPixelShader = n; return D3D_OK; }

HRESULT IDirect3DDevice8::DeletePixelShader(DWORD n)
{
	if (m_State.nPixelShader == n)
		m_State.nPixelShader = 0;
	return D3D_OK;
}

HRESULT IDirect3DDevice8::SetPixelShaderConstant(DWORD nReg, CONST void* p, DWORD n)
{
	if (nReg >= NOLF2_D3D_PSCONST || n > NOLF2_D3D_PSCONST - nReg)
		return D3DERR_INVALIDCALL;
	memcpy(m_State.aPSConst[nReg], p, n * 16);
	return D3D_OK;
}

// ---------------------------------------------------------------------------
// Drawing
// ---------------------------------------------------------------------------

#ifdef NOLF2_SCENE_CHECK
// For the frontend's check (nolf2_front.cpp): each draw's checksums, by what
// they cover, of up to three drawings of the same scene
namespace
{
	enum { k_nCheckParts = 9, k_nCheckDraws = 4096 };
	const char* const k_apCheckNames[k_nCheckParts] = { "call", "vertices", "render states", "stages", "textures", "camera", "world", "lights", "constants" };
	struct CheckDraw { DWORD a[k_nCheckParts]; DWORD nFVF, nVerts, nBlend; D3DMATRIX mWorld; float aVert[12]; void* pTexture; };
	CheckDraw g_aaChecks[3][k_nCheckDraws];
	UINT g_anChecks[3];
	int g_nCheck = -1;

	DWORD Sum(const void* p, UINT n, DWORD h = 2166136261u)
	{
		const DWORD* pn = (const DWORD*)p;
		for (n /= 4; n; --n)
		{
			DWORD v;
			memcpy(&v, pn++, 4);
			h = (h ^ v) * 16777619u;
		}
		return h;
	}

	void Check(IDirect3DDevice8* p, const Nolf2D3DDraw& d)
	{
		if (g_nCheck < 0 || g_anChecks[g_nCheck] >= k_nCheckDraws)
			return;
		const Nolf2D3DState& s = p->m_State;
		CheckDraw& c = g_aaChecks[g_nCheck][g_anChecks[g_nCheck]++];
		// Where a dynamic buffer is at depends on what was drawn before: what
		// the draw reads of it counts instead
		IDirect3DVertexBuffer8* pVB = d.pVerts ? NULL : s.aStreams[0].p;
		IDirect3DIndexBuffer8* pIB = d.pIndices || !d.bIndexed ? NULL : s.pIndices;
		const bool bDynVB = pVB && (pVB->m_Desc.Usage & D3DUSAGE_DYNAMIC), bDynIB = pIB && (pIB->m_Desc.Usage & D3DUSAGE_DYNAMIC);
		const DWORD aCall[] = { (DWORD)d.Type, d.nPrims, d.nVerts, d.bIndexed, d.nStride, s.nVertexShader, (DWORD)pVB, (DWORD)pIB,
			bDynVB || (!pVB && d.pIndices) ? 0 : d.nMin, bDynIB || (bDynVB && !d.bIndexed) ? 0 : d.nStart, bDynVB || !d.bIndexed ? 0 : s.nBaseVertex };
		c.a[0] = Sum(aCall, sizeof(aCall));
		c.a[1] = d.pVerts ? Sum((const BYTE*)d.pVerts + d.nMin * d.nStride, d.nVerts * d.nStride) : 0;
		if (bDynVB)
			c.a[1] = Sum(pVB->m_pBits + (d.bIndexed ? s.nBaseVertex + d.nMin : d.nStart) * d.nStride, d.nVerts * d.nStride);
		if (d.pIndices || bDynIB)
		{
			const WORD* pn = d.pIndices ? (const WORD*)d.pIndices : (const WORD*)pIB->m_pBits + d.nStart;
			for (UINT n = nolf2_prim_verts(d.Type, d.nPrims); n; --n)
				c.a[1] = (c.a[1] ^ (WORD)(*pn++ - (bDynVB ? d.nMin : 0))) * 16777619u;
		}
		c.a[2] = Sum(s.aRS, sizeof(s.aRS));
		c.a[3] = Sum(s.aTSS, sizeof(s.aTSS));
		c.a[4] = Sum(s.aTextures, sizeof(s.aTextures));
		c.a[5] = Sum(&s.Viewport, sizeof(s.Viewport), Sum(&s.mProj, sizeof(s.mProj), Sum(&s.mView, sizeof(s.mView))));
		for (UINT i = 0; i < NOLF2_D3D_STAGES; ++i)
			if (s.aTSS[i][D3DTSS_TEXTURETRANSFORMFLAGS])
				c.a[5] = Sum(&s.aTex[i], sizeof(s.aTex[i]), c.a[5]);
		c.nFVF = s.nVertexShader;
		c.nVerts = d.nVerts;
		c.nBlend = s.aRS[D3DRS_VERTEXBLEND];
		c.mWorld = p->m_aWorld[0];
		c.pTexture = s.aTextures[0];
		memset(c.aVert, 0, sizeof(c.aVert));
		if (d.pVerts)
			memcpy(c.aVert, (const BYTE*)d.pVerts + d.nMin * d.nStride, d.nVerts * d.nStride < sizeof(c.aVert) ? d.nVerts * d.nStride : sizeof(c.aVert));
		// A palette's matrices past the draw's are leftovers: the first few
		c.a[6] = Sum(p->m_aWorld, sizeof(D3DMATRIX) * (s.aRS[D3DRS_VERTEXBLEND] ? 4 : 1));
		c.a[7] = Sum(&s.Material, sizeof(s.Material));
		if (s.aRS[D3DRS_LIGHTING])
			for (UINT i = 0; i < NOLF2_D3D_LIGHTS; ++i)
				if (p->m_aLightOn[i])
					c.a[7] = Sum(&p->m_aLights[i], sizeof(D3DLIGHT8), c.a[7] ^ i);
		c.a[8] = s.nPixelShader ? Sum(s.aPSConst, sizeof(s.aPSConst)) : 0;
	}

	void Compare(const char* pName, int a, int b)
	{
		const UINT n = g_anChecks[a] < g_anChecks[b] ? g_anChecks[a] : g_anChecks[b];
		UINT anDiffer[k_nCheckParts] = {}, anFirst[k_nCheckParts] = {}, nDraws = 0;
		for (UINT i = 0; i < n; ++i)
		{
			bool bAny = false;
			for (UINT k = 0; k < k_nCheckParts; ++k)
				if (g_aaChecks[a][i].a[k] != g_aaChecks[b][i].a[k])
				{
					if (!anDiffer[k]++)
						anFirst[k] = i;
					bAny = true;
				}
			nDraws += bAny;
		}
		char s[400];
		UINT m = snprintf(s, sizeof(s), "check: %s: %u and %u draws, %u differ", pName, g_anChecks[a], g_anChecks[b], nDraws);
		for (UINT k = 0; k < k_nCheckParts; ++k)
			if (anDiffer[k] && m < sizeof(s) - 60)
				m += snprintf(s + m, sizeof(s) - m, "; %s %u (first %u)", k_apCheckNames[k], anDiffer[k], anFirst[k]);
		nolf2_log("%s", s);
		for (UINT k = 0; k < k_nCheckParts; ++k)
			if (anDiffer[k])
				for (int j = 0; j < 2; ++j)
				{
					const CheckDraw& c = g_aaChecks[j ? b : a][anFirst[k]];
					nolf2_log("check:  %s %u: fvf %x verts %u blend %u tex %p world %g %g %g | %g %g %g; vert %g %g %g %g %g %g %g %g", k_apCheckNames[k], anFirst[k],
						(unsigned)c.nFVF, (unsigned)c.nVerts, (unsigned)c.nBlend, c.pTexture, c.mWorld._11, c.mWorld._22, c.mWorld._33, c.mWorld._41, c.mWorld._42, c.mWorld._43,
						c.aVert[0], c.aVert[1], c.aVert[2], c.aVert[3], c.aVert[4], c.aVert[5], c.aVert[6], c.aVert[7]);
				}
	}
}

void nolf2_check_begin(int n)
{
	g_nCheck = n;
	if (n >= 0)
		g_anChecks[n] = 0;
}

void nolf2_check_report()
{
	Compare("packet and direct", 0, 1);
	Compare("direct twice", 1, 2);
}
#endif

namespace
{
	inline void Draw(IDirect3DDevice8* p, const Nolf2D3DDraw& d)
	{
#ifdef NOLF2_SCENE_CHECK
		Check(p, d);
#endif
		nolf2_r_draw(p, d);
	}
}

HRESULT IDirect3DDevice8::DrawPrimitive(D3DPRIMITIVETYPE Type, UINT nStart, UINT nPrims)
{
	if (!nPrims || !m_State.aStreams[0].p)
		return D3DERR_INVALIDCALL;
	Nolf2D3DDraw d = { Type, nPrims, nStart, 0, nolf2_prim_verts(Type, nPrims), false, NULL, NULL, m_State.aStreams[0].nStride };
	Draw(this, d);
	return D3D_OK;
}

HRESULT IDirect3DDevice8::DrawIndexedPrimitive(D3DPRIMITIVETYPE Type, UINT nMin, UINT nVerts, UINT nStart, UINT nPrims)
{
	if (!nPrims || !m_State.aStreams[0].p || !m_State.pIndices)
		return D3DERR_INVALIDCALL;
	Nolf2D3DDraw d = { Type, nPrims, nStart, nMin, nVerts, true, NULL, NULL, m_State.aStreams[0].nStride };
	Draw(this, d);
	return D3D_OK;
}

HRESULT IDirect3DDevice8::DrawGathered(UINT nMin, UINT nVerts, CONST WORD* pIndices, UINT nPrims)
{
	if (!nPrims || !pIndices || !m_State.aStreams[0].p)
		return D3DERR_INVALIDCALL;
	Nolf2D3DDraw d = { D3DPT_TRIANGLELIST, nPrims, 0, nMin, nVerts, true, NULL, pIndices, m_State.aStreams[0].nStride };
	Draw(this, d);
	return D3D_OK;
}

// The UP calls leave stream 0 unset, and the indexed one the indices too
HRESULT IDirect3DDevice8::DrawPrimitiveUP(D3DPRIMITIVETYPE Type, UINT nPrims, CONST void* pVerts, UINT nStride)
{
	if (!nPrims || !pVerts)
		return D3DERR_INVALIDCALL;
	Nolf2D3DDraw d = { Type, nPrims, 0, 0, nolf2_prim_verts(Type, nPrims), false, pVerts, NULL, nStride };
	Draw(this, d);
	SetStreamSource(0, NULL, 0);
	return D3D_OK;
}

HRESULT IDirect3DDevice8::DrawIndexedPrimitiveUP(D3DPRIMITIVETYPE Type, UINT nMin, UINT nVerts, UINT nPrims,
	CONST void* pIndices, D3DFORMAT IndexFmt, CONST void* pVerts, UINT nStride)
{
	if (!nPrims || !pVerts || !pIndices || IndexFmt != D3DFMT_INDEX16)
		return D3DERR_INVALIDCALL;
	Nolf2D3DDraw d = { Type, nPrims, 0, nMin, nVerts, true, pVerts, pIndices, nStride };
	Draw(this, d);
	SetStreamSource(0, NULL, 0);
	SetIndices(NULL, 0);
	return D3D_OK;
}
