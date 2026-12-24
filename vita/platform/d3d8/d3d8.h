/*
 * d3d8.h for the Vita build: the Direct3D 8 interfaces as render_a and
 * d3ddrawprim call them, implemented in vita/platform/render/d3d8 (F3,
 * docs/PORT_PLAN.md "Renderer"). Written for this port from the documented
 * interface.
 *
 * They are plain structs, not COM: nothing asks for them by IID, and there
 * is one device. A method render_a does not use logs once and fails
 * (D3DERR_NOTAVAILABLE); none pretends to have worked.
 */
#ifndef NOLF2_VITA_D3D8_H
#define NOLF2_VITA_D3D8_H

#include "d3d8types.h"
#include "d3d8caps.h"

#define D3D_SDK_VERSION 220
#define D3DADAPTER_DEFAULT 0

#define D3DCREATE_MULTITHREADED             0x04
#define D3DCREATE_PUREDEVICE                0x10
#define D3DCREATE_SOFTWARE_VERTEXPROCESSING 0x20
#define D3DCREATE_HARDWARE_VERTEXPROCESSING 0x40
#define D3DCREATE_MIXED_VERTEXPROCESSING    0x80

#define NOLF2_D3DERR(code)      ((HRESULT)(0x88760000u | (code)))
#define D3D_OK                  ((HRESULT)0)
#define D3DERR_OUTOFVIDEOMEMORY NOLF2_D3DERR(380)
#define D3DERR_NOTAVAILABLE     NOLF2_D3DERR(2154)
#define D3DERR_INVALIDCALL      NOLF2_D3DERR(2156)
#define D3DERR_DEVICELOST       NOLF2_D3DERR(2152)
#define D3DERR_DEVICENOTRESET   NOLF2_D3DERR(2153)

/* Reference counting shared by every object; the last Release deletes. */
struct Nolf2D3DObject {
	Nolf2D3DObject() : m_nRef(1) {}
	virtual ~Nolf2D3DObject() {}
	ULONG AddRef() { return ++m_nRef; }
	ULONG Release()
	{
		ULONG n = --m_nRef;
		if (!n)
			delete this;
		return n;
	}
	HRESULT QueryInterface(REFIID, void** pp) { if (pp) *pp = NULL; return E_NOINTERFACE; }
	ULONG m_nRef;
};

struct IDirect3DDevice8;

struct IDirect3D8 : Nolf2D3DObject {
	UINT GetAdapterCount() { return 1; }
	HRESULT GetAdapterIdentifier(UINT, DWORD, D3DADAPTER_IDENTIFIER8* pId);
	UINT GetAdapterModeCount(UINT) { return 1; }
	HRESULT EnumAdapterModes(UINT, UINT, D3DDISPLAYMODE* pMode) { return GetAdapterDisplayMode(0, pMode); }
	HRESULT GetAdapterDisplayMode(UINT, D3DDISPLAYMODE* pMode);
	HRESULT CheckDeviceType(UINT, D3DDEVTYPE Type, D3DFORMAT Display, D3DFORMAT Back, BOOL bWindowed);
	HRESULT CheckDeviceFormat(UINT, D3DDEVTYPE, D3DFORMAT, DWORD Usage, D3DRESOURCETYPE Type, D3DFORMAT Fmt);
	HRESULT CheckDeviceMultiSampleType(UINT, D3DDEVTYPE, D3DFORMAT, BOOL, D3DMULTISAMPLE_TYPE Type);
	HRESULT CheckDepthStencilMatch(UINT, D3DDEVTYPE, D3DFORMAT, D3DFORMAT, D3DFORMAT) { return D3D_OK; }
	HRESULT GetDeviceCaps(UINT, D3DDEVTYPE, D3DCAPS8* pCaps);
	HRESULT CreateDevice(UINT, D3DDEVTYPE, HWND, DWORD, D3DPRESENT_PARAMETERS* pPP, IDirect3DDevice8** ppDevice);
};

struct IDirect3DResource8 : Nolf2D3DObject {
	explicit IDirect3DResource8(D3DRESOURCETYPE t) : m_Type(t), m_nPriority(0) {}
	D3DRESOURCETYPE GetType() { return m_Type; }
	DWORD SetPriority(DWORD n) { DWORD o = m_nPriority; m_nPriority = n; return o; }
	DWORD GetPriority() { return m_nPriority; }
	void PreLoad() {}
	D3DRESOURCETYPE m_Type;
	DWORD m_nPriority;
};

struct IDirect3DBaseTexture8 : IDirect3DResource8 {
	explicit IDirect3DBaseTexture8(D3DRESOURCETYPE t);	/* on the list of them all */
	~IDirect3DBaseTexture8();
	DWORD SetLOD(DWORD n) { DWORD o = m_nLOD; m_nLOD = n; return o; }
	DWORD GetLOD() { return m_nLOD; }
	DWORD GetLevelCount() { return m_nLevels; }
	DWORD m_nLevels, m_nLOD;
	bool m_bNew = true;  /* a level may be newer than the GPU's copy: asked before each draw */
	IDirect3DBaseTexture8 *m_pPrev, *m_pNext;
};

/* A surface: a texture level (m_pOwner, whose reference count it shares), a
 * back buffer, a depth buffer or system memory. */
struct IDirect3DSurface8 : Nolf2D3DObject {
	IDirect3DSurface8(const D3DSURFACE_DESC& Desc, IDirect3DBaseTexture8* pOwner, UINT nFace, UINT nLevel);
	~IDirect3DSurface8();
	ULONG AddRef() { return m_pOwner ? m_pOwner->AddRef() : Nolf2D3DObject::AddRef(); }
	ULONG Release() { return m_pOwner ? m_pOwner->Release() : Nolf2D3DObject::Release(); }
	HRESULT GetDesc(D3DSURFACE_DESC* p) { *p = m_Desc; return D3D_OK; }
	HRESULT LockRect(D3DLOCKED_RECT* pLock, CONST RECT* pRect, DWORD Flags);
	HRESULT UnlockRect();
	D3DSURFACE_DESC m_Desc;
	IDirect3DBaseTexture8* m_pOwner;
	UINT m_nFace, m_nLevel, m_nPitch;
	BYTE* m_pBits;       /* allocated at the first lock or copy */
	DWORD m_nLockFlags;
	bool m_bDirty;       /* m_pBits is newer than the GPU's copy */
};

struct IDirect3DTexture8 : IDirect3DBaseTexture8 {
	IDirect3DTexture8(UINT w, UINT h, UINT nLevels, DWORD Usage, D3DFORMAT Fmt, D3DPOOL Pool);
	~IDirect3DTexture8();
	HRESULT GetLevelDesc(UINT n, D3DSURFACE_DESC* p);
	HRESULT GetSurfaceLevel(UINT n, IDirect3DSurface8** pp);
	HRESULT LockRect(UINT n, D3DLOCKED_RECT* pLock, CONST RECT* pRect, DWORD Flags);
	HRESULT UnlockRect(UINT n);
	HRESULT AddDirtyRect(CONST RECT*) { return D3D_OK; }
	IDirect3DSurface8* m_aLevels[12];
	DWORD m_nGLName;     /* the backend's */
};

struct IDirect3DCubeTexture8 : IDirect3DBaseTexture8 {
	IDirect3DCubeTexture8(UINT nEdge, UINT nLevels, DWORD Usage, D3DFORMAT Fmt, D3DPOOL Pool);
	~IDirect3DCubeTexture8();
	HRESULT GetLevelDesc(UINT n, D3DSURFACE_DESC* p);
	HRESULT GetCubeMapSurface(D3DCUBEMAP_FACES Face, UINT n, IDirect3DSurface8** pp);
	HRESULT LockRect(D3DCUBEMAP_FACES Face, UINT n, D3DLOCKED_RECT* pLock, CONST RECT* pRect, DWORD Flags);
	HRESULT UnlockRect(D3DCUBEMAP_FACES Face, UINT n);
	IDirect3DSurface8* m_aFaces[6][12];
	DWORD m_nGLName;
};

/* Of a buffer that the GPU has, what D3DLOCK_NOOVERWRITE has written since: it
 * goes alone, in its place. bWhole: something else has too, or it is too many */
struct Nolf2D3DPieces {
	enum { MAX = 64 };
	Nolf2D3DPieces() : n(0), bWhole(false) {}
	struct { UINT nLo, nHi; } a[MAX];
	UINT n;
	bool bWhole;
};

struct IDirect3DVertexBuffer8 : IDirect3DResource8 {
	IDirect3DVertexBuffer8(UINT nLength, DWORD Usage, DWORD FVF, D3DPOOL Pool);
	~IDirect3DVertexBuffer8();
	HRESULT Lock(UINT nOffset, UINT nSize, BYTE** ppData, DWORD Flags);
	HRESULT Unlock();
	HRESULT GetDesc(D3DVERTEXBUFFER_DESC* p) { *p = m_Desc; return D3D_OK; }
	D3DVERTEXBUFFER_DESC m_Desc;
	BYTE* m_pBits;
	DWORD m_nGLName;
	UINT m_nDirtyLo, m_nDirtyHi;
	bool m_bDiscard;
	Nolf2D3DPieces m_Pieces;
};

struct IDirect3DIndexBuffer8 : IDirect3DResource8 {
	IDirect3DIndexBuffer8(UINT nLength, DWORD Usage, D3DFORMAT Fmt, D3DPOOL Pool);
	~IDirect3DIndexBuffer8();
	HRESULT Lock(UINT nOffset, UINT nSize, BYTE** ppData, DWORD Flags);
	HRESULT Unlock();
	HRESULT GetDesc(D3DINDEXBUFFER_DESC* p) { *p = m_Desc; return D3D_OK; }
	D3DINDEXBUFFER_DESC m_Desc;
	BYTE* m_pBits;
	DWORD m_nGLName;
	UINT m_nDirtyLo, m_nDirtyHi;
	bool m_bDiscard;
	Nolf2D3DPieces m_Pieces;
};

/* Not used by render_a beyond the wrapper's forwarding declarations */
struct IDirect3DVolumeTexture8;
struct IDirect3DSwapChain8;

/* Everything a draw needs, resolved or not: the device's whole state */
enum { NOLF2_D3D_RS = 174, NOLF2_D3D_TSS = 29, NOLF2_D3D_STAGES = 8, NOLF2_D3D_WORLDS = 256,
	NOLF2_D3D_LIGHTS = 64, NOLF2_D3D_STREAMS = 4, NOLF2_D3D_PSCONST = 8 };

/* A stage's texture: none, bump map, plain, cube */
enum { NOLF2_TEX_NONE, NOLF2_TEX_BUMP, NOLF2_TEX_2D, NOLF2_TEX_CUBE };

/* What has changed since a backend last took the state, a bit each */
enum { NOLF2_DIRTY_TEX0 = 1, NOLF2_DIRTY_VIEW = 0x100, NOLF2_DIRTY_PROJ = 0x200, NOLF2_DIRTY_MATERIAL = 0x400 };
struct Nolf2D3DDirty {
	DWORD aRS[(NOLF2_D3D_RS + 31) / 32], aTSS[NOLF2_D3D_STAGES], aWorld[NOLF2_D3D_WORLDS / 32], aLights[NOLF2_D3D_LIGHTS / 32];
	DWORD nOther;
};

struct Nolf2D3DState {
	DWORD aRS[NOLF2_D3D_RS];
	DWORD aTSS[NOLF2_D3D_STAGES][NOLF2_D3D_TSS];
	D3DMATRIX mView, mProj, aTex[NOLF2_D3D_STAGES];
	D3DVIEWPORT8 Viewport;
	D3DMATERIAL8 Material;
	DWORD nVertexShader;  /* an FVF: render_a creates no vertex shader */
	DWORD nPixelShader;
	float aPSConst[NOLF2_D3D_PSCONST][4];
	IDirect3DBaseTexture8* aTextures[NOLF2_D3D_STAGES];
	BYTE aTexKind[NOLF2_D3D_STAGES];  /* what a shader needs to know of them */
	struct { IDirect3DVertexBuffer8* p; UINT nStride; } aStreams[NOLF2_D3D_STREAMS];
	IDirect3DIndexBuffer8* pIndices;
	UINT nBaseVertex;
};

struct IDirect3DDevice8 : Nolf2D3DObject {
	IDirect3DDevice8(IDirect3D8* pD3D, const D3DPRESENT_PARAMETERS& PP);
	~IDirect3DDevice8();

	HRESULT TestCooperativeLevel() { return D3D_OK; }
	UINT GetAvailableTextureMem();
	HRESULT ResourceManagerDiscardBytes(DWORD) { return D3D_OK; }
	HRESULT GetDirect3D(IDirect3D8** pp);
	HRESULT GetDeviceCaps(D3DCAPS8* p);
	HRESULT GetDisplayMode(D3DDISPLAYMODE* p);
	HRESULT GetCreationParameters(D3DDEVICE_CREATION_PARAMETERS* p);
	HRESULT SetCursorProperties(UINT, UINT, IDirect3DSurface8*) { return Unused("SetCursorProperties"); }
	void SetCursorPosition(UINT, UINT, DWORD) {}
	BOOL ShowCursor(BOOL) { return FALSE; }
	HRESULT CreateAdditionalSwapChain(D3DPRESENT_PARAMETERS*, IDirect3DSwapChain8**) { return Unused("CreateAdditionalSwapChain"); }
	HRESULT Reset(D3DPRESENT_PARAMETERS* pPP);
	HRESULT Present(CONST RECT* pSrc, CONST RECT* pDst, HWND, CONST RGNDATA*);
	HRESULT GetBackBuffer(UINT n, D3DBACKBUFFER_TYPE, IDirect3DSurface8** pp);
	HRESULT GetRasterStatus(D3DRASTER_STATUS*) { return Unused("GetRasterStatus"); }
	void SetGammaRamp(DWORD Flags, CONST D3DGAMMARAMP* p);
	void GetGammaRamp(D3DGAMMARAMP* p);
	HRESULT CreateTexture(UINT w, UINT h, UINT nLevels, DWORD Usage, D3DFORMAT Fmt, D3DPOOL Pool, IDirect3DTexture8** pp);
	HRESULT CreateVolumeTexture(UINT, UINT, UINT, UINT, DWORD, D3DFORMAT, D3DPOOL, IDirect3DVolumeTexture8**) { return Unused("CreateVolumeTexture"); }
	HRESULT CreateCubeTexture(UINT nEdge, UINT nLevels, DWORD Usage, D3DFORMAT Fmt, D3DPOOL Pool, IDirect3DCubeTexture8** pp);
	HRESULT CreateVertexBuffer(UINT nLength, DWORD Usage, DWORD FVF, D3DPOOL Pool, IDirect3DVertexBuffer8** pp);
	HRESULT CreateIndexBuffer(UINT nLength, DWORD Usage, D3DFORMAT Fmt, D3DPOOL Pool, IDirect3DIndexBuffer8** pp);
	HRESULT CreateRenderTarget(UINT w, UINT h, D3DFORMAT Fmt, D3DMULTISAMPLE_TYPE, BOOL, IDirect3DSurface8** pp);
	HRESULT CreateDepthStencilSurface(UINT w, UINT h, D3DFORMAT Fmt, D3DMULTISAMPLE_TYPE, IDirect3DSurface8** pp);
	HRESULT CreateImageSurface(UINT w, UINT h, D3DFORMAT Fmt, IDirect3DSurface8** pp);
	HRESULT CopyRects(IDirect3DSurface8* pSrc, CONST RECT* pRects, UINT nRects, IDirect3DSurface8* pDst, CONST POINT* pPoints);
	HRESULT UpdateTexture(IDirect3DBaseTexture8* pSrc, IDirect3DBaseTexture8* pDst);
	HRESULT GetFrontBuffer(IDirect3DSurface8* pDst);
	HRESULT SetRenderTarget(IDirect3DSurface8* pTarget, IDirect3DSurface8* pDepth);
	HRESULT GetRenderTarget(IDirect3DSurface8** pp);
	HRESULT GetDepthStencilSurface(IDirect3DSurface8** pp);
	HRESULT BeginScene();
	HRESULT EndScene();
	HRESULT Clear(DWORD nRects, CONST D3DRECT* pRects, DWORD Flags, D3DCOLOR Color, float Z, DWORD Stencil);
	HRESULT SetTransform(D3DTRANSFORMSTATETYPE State, CONST D3DMATRIX* p);
	HRESULT GetTransform(D3DTRANSFORMSTATETYPE State, D3DMATRIX* p);
	HRESULT MultiplyTransform(D3DTRANSFORMSTATETYPE State, CONST D3DMATRIX* p);
	HRESULT SetViewport(CONST D3DVIEWPORT8* p);
	HRESULT GetViewport(D3DVIEWPORT8* p) { *p = m_State.Viewport; return D3D_OK; }
	HRESULT SetMaterial(CONST D3DMATERIAL8* p) { m_State.Material = *p; m_Dirty.nOther |= NOLF2_DIRTY_MATERIAL; ++m_nSerial; return D3D_OK; }
	HRESULT GetMaterial(D3DMATERIAL8* p) { *p = m_State.Material; return D3D_OK; }
	HRESULT SetLight(DWORD n, CONST D3DLIGHT8* p);
	HRESULT GetLight(DWORD n, D3DLIGHT8* p);
	HRESULT LightEnable(DWORD n, BOOL bEnable);
	HRESULT GetLightEnable(DWORD n, BOOL* p);
	HRESULT SetClipPlane(DWORD, CONST float*) { return Unused("SetClipPlane"); }
	HRESULT GetClipPlane(DWORD, float*) { return Unused("GetClipPlane"); }
	HRESULT SetRenderState(D3DRENDERSTATETYPE State, DWORD n)
	{
		if ((DWORD)State >= NOLF2_D3D_RS)
			return D3DERR_INVALIDCALL;
		if (m_State.aRS[State] != n)
		{
			m_State.aRS[State] = n;
			m_Dirty.aRS[State >> 5] |= 1u << (State & 31);
		}
		return D3D_OK;
	}
	HRESULT GetRenderState(D3DRENDERSTATETYPE State, DWORD* p)
	{
		if ((DWORD)State >= NOLF2_D3D_RS)
			return D3DERR_INVALIDCALL;
		*p = m_State.aRS[State];
		return D3D_OK;
	}
	HRESULT BeginStateBlock() { return Unused("BeginStateBlock"); }
	HRESULT EndStateBlock(DWORD*) { return Unused("EndStateBlock"); }
	HRESULT ApplyStateBlock(DWORD) { return Unused("ApplyStateBlock"); }
	HRESULT CaptureStateBlock(DWORD) { return Unused("CaptureStateBlock"); }
	HRESULT DeleteStateBlock(DWORD) { return Unused("DeleteStateBlock"); }
	HRESULT CreateStateBlock(D3DSTATEBLOCKTYPE, DWORD*) { return Unused("CreateStateBlock"); }
	HRESULT SetClipStatus(CONST D3DCLIPSTATUS8*) { return Unused("SetClipStatus"); }
	HRESULT GetClipStatus(D3DCLIPSTATUS8*) { return Unused("GetClipStatus"); }
	HRESULT GetTexture(DWORD nStage, IDirect3DBaseTexture8** pp);
	HRESULT SetTexture(DWORD nStage, IDirect3DBaseTexture8* p);
	HRESULT GetTextureStageState(DWORD nStage, D3DTEXTURESTAGESTATETYPE Type, DWORD* p)
	{
		if (nStage >= NOLF2_D3D_STAGES || (DWORD)Type >= NOLF2_D3D_TSS)
			return D3DERR_INVALIDCALL;
		*p = m_State.aTSS[nStage][Type];
		return D3D_OK;
	}
	HRESULT SetTextureStageState(DWORD nStage, D3DTEXTURESTAGESTATETYPE Type, DWORD n)
	{
		if (nStage >= NOLF2_D3D_STAGES || (DWORD)Type >= NOLF2_D3D_TSS)
			return D3DERR_INVALIDCALL;
		if (m_State.aTSS[nStage][Type] != n)
		{
			m_State.aTSS[nStage][Type] = n;
			m_Dirty.aTSS[nStage] |= 1u << Type;
		}
		return D3D_OK;
	}
	HRESULT ValidateDevice(DWORD* pPasses);
	HRESULT GetInfo(DWORD, void*, DWORD) { return Unused("GetInfo"); }
	HRESULT SetPaletteEntries(UINT, CONST PALETTEENTRY*) { return Unused("SetPaletteEntries"); }
	HRESULT GetPaletteEntries(UINT, PALETTEENTRY*) { return Unused("GetPaletteEntries"); }
	HRESULT SetCurrentTexturePalette(UINT) { return Unused("SetCurrentTexturePalette"); }
	HRESULT GetCurrentTexturePalette(UINT*) { return Unused("GetCurrentTexturePalette"); }
	HRESULT DrawPrimitive(D3DPRIMITIVETYPE Type, UINT nStart, UINT nPrims);
	HRESULT DrawIndexedPrimitive(D3DPRIMITIVETYPE Type, UINT nMin, UINT nVerts, UINT nStart, UINT nPrims);
	HRESULT DrawPrimitiveUP(D3DPRIMITIVETYPE Type, UINT nPrims, CONST void* pVerts, UINT nStride);
	// The port's: triangles from stream 0 with the indices given (nolf2_gather.h)
	HRESULT DrawGathered(UINT nMin, UINT nVerts, CONST WORD* pIndices, UINT nPrims);
	HRESULT DrawIndexedPrimitiveUP(D3DPRIMITIVETYPE Type, UINT nMin, UINT nVerts, UINT nPrims, CONST void* pIndices, D3DFORMAT IndexFmt, CONST void* pVerts, UINT nStride);
	HRESULT ProcessVertices(UINT, UINT, UINT, IDirect3DVertexBuffer8*, DWORD) { return Unused("ProcessVertices"); }
	HRESULT CreateVertexShader(CONST DWORD*, CONST DWORD*, DWORD*, DWORD) { return Unused("CreateVertexShader"); }
	HRESULT SetVertexShader(DWORD n) { m_State.nVertexShader = n; return D3D_OK; }
	HRESULT GetVertexShader(DWORD* p) { *p = m_State.nVertexShader; return D3D_OK; }
	HRESULT DeleteVertexShader(DWORD) { return Unused("DeleteVertexShader"); }
	HRESULT SetVertexShaderConstant(DWORD, CONST void*, DWORD) { return Unused("SetVertexShaderConstant"); }
	HRESULT GetVertexShaderConstant(DWORD, void*, DWORD) { return Unused("GetVertexShaderConstant"); }
	HRESULT GetVertexShaderDeclaration(DWORD, void*, DWORD*) { return Unused("GetVertexShaderDeclaration"); }
	HRESULT GetVertexShaderFunction(DWORD, void*, DWORD*) { return Unused("GetVertexShaderFunction"); }
	HRESULT SetStreamSource(UINT n, IDirect3DVertexBuffer8* p, UINT nStride);
	HRESULT GetStreamSource(UINT n, IDirect3DVertexBuffer8** pp, UINT* pStride);
	HRESULT SetIndices(IDirect3DIndexBuffer8* p, UINT nBase);
	HRESULT GetIndices(IDirect3DIndexBuffer8** pp, UINT* pBase);
	HRESULT CreatePixelShader(CONST DWORD* pFunction, DWORD* pHandle);
	HRESULT SetPixelShader(DWORD n);
	HRESULT GetPixelShader(DWORD* p) { *p = m_State.nPixelShader; return D3D_OK; }
	HRESULT DeletePixelShader(DWORD n);
	HRESULT SetPixelShaderConstant(DWORD nReg, CONST void* p, DWORD n);
	HRESULT GetPixelShaderConstant(DWORD, void*, DWORD) { return Unused("GetPixelShaderConstant"); }
	HRESULT GetPixelShaderFunction(DWORD, void*, DWORD*) { return Unused("GetPixelShaderFunction"); }
	HRESULT DrawRectPatch(UINT, CONST float*, CONST D3DRECTPATCH_INFO*) { return Unused("DrawRectPatch"); }
	HRESULT DrawTriPatch(UINT, CONST float*, CONST D3DTRIPATCH_INFO*) { return Unused("DrawTriPatch"); }
	HRESULT DeletePatch(UINT) { return Unused("DeletePatch"); }

	/* Logs the name the first time, and fails */
	static HRESULT Unused(const char* pName);

	Nolf2D3DState m_State;
	Nolf2D3DDirty m_Dirty;
	D3DMATRIX m_aWorld[NOLF2_D3D_WORLDS];
	D3DLIGHT8 m_aLights[NOLF2_D3D_LIGHTS];
	bool m_aLightOn[NOLF2_D3D_LIGHTS];
	DWORD m_nSerial;     /* changes with any matrix, light or material */
	D3DPRESENT_PARAMETERS m_PP;
	IDirect3D8* m_pD3D;
	IDirect3DSurface8 *m_pBack, *m_pAutoDepth, *m_pTarget, *m_pDepth;
	D3DGAMMARAMP m_Gamma;
	bool m_bScene;
};

IDirect3D8* Direct3DCreate8(UINT nSDKVersion);

typedef struct IDirect3D8 *LPDIRECT3D8, *PDIRECT3D8;
typedef struct IDirect3DDevice8 *LPDIRECT3DDEVICE8, *PDIRECT3DDEVICE8;
typedef struct IDirect3DBaseTexture8 *LPDIRECT3DBASETEXTURE8;
typedef struct IDirect3DTexture8 *LPDIRECT3DTEXTURE8;
typedef struct IDirect3DCubeTexture8 *LPDIRECT3DCUBETEXTURE8;
typedef struct IDirect3DSurface8 *LPDIRECT3DSURFACE8;
typedef struct IDirect3DVertexBuffer8 *LPDIRECT3DVERTEXBUFFER8;
typedef struct IDirect3DIndexBuffer8 *LPDIRECT3DINDEXBUFFER8;

#endif /* NOLF2_VITA_D3D8_H */
