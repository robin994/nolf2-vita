// ----------------------------------------------------------------------------
// render_null.cpp: the engine's renderer for the Vita while F3 has none, a
// null one (docs/PORT_PLAN.md, F2 part seven).
//
// On Windows the engine links the Direct3D 8 renderer (render_a and
// render_b, sys/d3d): rdll_RenderDLLSetup fills the RenderStruct with its
// functions, and the renderer registers its interfaces (D3DRenderStyles,
// CD3DDrawPrim) in the interface database. This file does the same with
// functions that draw nothing, so the engine and the game run whole without a
// picture: worlds and models load, the game's simulation runs, the HUD's
// draw calls return. It is also the headless harness that measures the
// simulation's time on the Vita; the frame times it gives are a lower bound,
// not the 60 fps gate, since nothing is drawn.
//
// What it must keep as the D3D renderer does:
// - LoadWorldData reads exactly the render world's bytes (the world's light
//   groups follow them in the same stream, world_client_bsp.cpp), in the
//   format of CD3D_RenderWorld::Load and CD3D_RenderBlock::Load;
// - CreateRenderObject gives the model loader a drawable that skips its
//   piece's bytes (CDIModelDrawable::Load, model.cpp);
// - LoadRenderStyle never returns NULL (setupobject.cpp makes that an error);
// - textures keep their file's format (no conversion), surfaces and the
//   screen give real memory to write to.
// ----------------------------------------------------------------------------

#include "bdefs.h"
#include "render.h"
#include "renderstruct.h"
#include "pixelformat.h"
#include "renderobject.h"
#include "renderinfostruct.h"
#include "iltstream.h"
#include "iltrenderstyles.h"
#include "ltrenderstyle.h"
#include "model.h"
#include "de_objects.h"
#include "objectgroupmgr.h"

#include <string.h>
#include <stdlib.h>
#include <vector>
#include <map>
#include <string>

// The render world's limits, as d3d_renderblock.cpp and d3d_renderworld.cpp
// size their reads: two textures a section (CRBSection::kNumTextures), names
// of at most MAX_PATH characters, world model names of MAX_WORLDNAME_LEN
// (de_world.h), two children a block (CD3D_RenderBlock::k_NumChildren).
namespace
{
	const uint32 kNumSectionTextures = 2;
	const uint32 kWorldNameLen = 64;
	const uint32 kNumBlockChildren = 2;
	// SRBVertex as the retail loader reads it: position, two UV sets, colour
	// and normal (d3d_renderblock.h).
	const uint32 kWorldVertexSize = 12 + 8 + 8 + 4 + 12;

	RenderStruct *g_pNullStruct = NULL;
}

// ---------------------------------------------------------------------------
// Reading the render world
// ---------------------------------------------------------------------------

namespace
{
	bool ReadBytes(ILTStream *pStream, void *pData, uint32 nSize)
	{
		return pStream->Read(pData, nSize) == LT_OK;
	}

	uint32 ReadU32(ILTStream *pStream)
	{
		uint32 nValue = 0;
		pStream->Read(&nValue, sizeof(nValue));
		return nValue;
	}

	void Skip(ILTStream *pStream, uint32 nSize)
	{
		if (!nSize)
			return;
		uint32 nPos = 0;
		pStream->GetPos(&nPos);
		pStream->SeekTo(nPos + nSize);
	}

	void SkipString(ILTStream *pStream, uint32 nBufferSize)
	{
		std::vector<char> aBuffer(nBufferSize);
		pStream->ReadString(&aBuffer[0], nBufferSize);
	}

	// SRBGeometryPoly: a vertex count, the vertices, the plane.
	void SkipGeometryPoly(ILTStream *pStream)
	{
		uint8 nVertCount = 0;
		ReadBytes(pStream, &nVertCount, sizeof(nVertCount));
		Skip(pStream, nVertCount * 12 + 12 + 4);
	}

	// SRBLightGroup: a name hashed as it is read, a colour, the vertex
	// intensities, then each section's sub-lightmaps.
	void SkipLightGroup(ILTStream *pStream)
	{
		uint16 nNameLength = 0;
		ReadBytes(pStream, &nNameLength, sizeof(nNameLength));
		Skip(pStream, nNameLength);
		Skip(pStream, 12);
		Skip(pStream, ReadU32(pStream));

		uint32 nSectionCount = ReadU32(pStream);
		for (uint32 nSection = 0; nSection < nSectionCount; ++nSection)
		{
			uint32 nSubLMCount = ReadU32(pStream);
			for (uint32 nSubLM = 0; nSubLM < nSubLMCount; ++nSubLM)
			{
				Skip(pStream, 4 * 4);
				Skip(pStream, ReadU32(pStream));
			}
		}
	}

	void SkipRenderBlock(ILTStream *pStream)
	{
		Skip(pStream, 12 + 12);

		uint32 nSectionCount = ReadU32(pStream);
		for (uint32 nSection = 0; nSection < nSectionCount; ++nSection)
		{
			for (uint32 nTex = 0; nTex < kNumSectionTextures; ++nTex)
				SkipString(pStream, MAX_PATH + 1);
			Skip(pStream, 1);
			Skip(pStream, 4);
			SkipString(pStream, MAX_PATH + 1);
			Skip(pStream, 4 + 4);
			Skip(pStream, ReadU32(pStream));
		}

		Skip(pStream, ReadU32(pStream) * kWorldVertexSize);
		// Each triangle: three indices and the poly index.
		Skip(pStream, ReadU32(pStream) * 4 * 4);

		uint32 nSkyPortalCount = ReadU32(pStream);
		for (; nSkyPortalCount; --nSkyPortalCount)
			SkipGeometryPoly(pStream);

		uint32 nOccluderCount = ReadU32(pStream);
		for (; nOccluderCount; --nOccluderCount)
		{
			SkipGeometryPoly(pStream);
			Skip(pStream, 4);
		}

		uint32 nLightGroupCount = ReadU32(pStream);
		for (; nLightGroupCount; --nLightGroupCount)
			SkipLightGroup(pStream);

		Skip(pStream, 1);
		Skip(pStream, kNumBlockChildren * 4);
	}

	void SkipRenderWorld(ILTStream *pStream)
	{
		uint32 nBlockCount = ReadU32(pStream);
		for (uint32 nBlock = 0; nBlock < nBlockCount && pStream->ErrorStatus() == LT_OK; ++nBlock)
			SkipRenderBlock(pStream);

		uint32 nWorldModelCount = ReadU32(pStream);
		for (uint32 nWM = 0; nWM < nWorldModelCount && pStream->ErrorStatus() == LT_OK; ++nWM)
		{
			SkipString(pStream, kWorldNameLen + 1);
			SkipRenderWorld(pStream);
		}
	}
}

static bool null_LoadWorldData(ILTStream *pStream)
{
	SkipRenderWorld(pStream);
	return pStream->ErrorStatus() == LT_OK;
}

// ---------------------------------------------------------------------------
// Render objects: the model loader's drawables
// ---------------------------------------------------------------------------

namespace
{
	class CNullModelDrawable : public CDIModelDrawable
	{
	public:
		CNullModelDrawable(RENDER_OBJECT_TYPES eType) { m_Type = eType; }
	};
}

static CRenderObject *null_CreateRenderObject(CRenderObject::RENDER_OBJECT_TYPES eType)
{
	switch (eType)
	{
	case CRenderObject::eRigidMesh:
	case CRenderObject::eSkelMesh:
	case CRenderObject::eVAMesh:
	case CRenderObject::eNullMesh:
		return new CNullModelDrawable(eType);
	default:
		// The debug geometry's lines, polygons and text: their callers take
		// NULL as "not drawn" (debuggeometry.cpp).
		return NULL;
	}
}

static bool null_DestroyRenderObject(CRenderObject *pObject)
{
	delete pObject;
	return true;
}

// ---------------------------------------------------------------------------
// Surfaces and the screen
// ---------------------------------------------------------------------------

namespace
{
	struct NullSurface
	{
		uint32 m_nWidth, m_nHeight;
		uint32 *m_pData;
	};

	uint32 *g_pScreen = NULL;
	uint32 g_nScreenWidth = 0, g_nScreenHeight = 0;
}

static HLTBUFFER null_CreateSurface(int width, int height)
{
	if (width <= 0 || height <= 0)
		return NULL;
	NullSurface *pSurface = new NullSurface;
	pSurface->m_nWidth = (uint32)width;
	pSurface->m_nHeight = (uint32)height;
	pSurface->m_pData = (uint32*)calloc((size_t)width * height, sizeof(uint32));
	return pSurface;
}

static void null_DeleteSurface(HLTBUFFER hSurf)
{
	NullSurface *pSurface = (NullSurface*)hSurf;
	if (!pSurface)
		return;
	free(pSurface->m_pData);
	delete pSurface;
}

static void null_GetSurfaceInfo(HLTBUFFER hSurf, uint32 *pWidth, uint32 *pHeight)
{
	NullSurface *pSurface = (NullSurface*)hSurf;
	if (pWidth) *pWidth = pSurface ? pSurface->m_nWidth : 0;
	if (pHeight) *pHeight = pSurface ? pSurface->m_nHeight : 0;
}

static void *null_LockSurface(HLTBUFFER hSurf, uint32 &Pitch)
{
	NullSurface *pSurface = (NullSurface*)hSurf;
	if (!pSurface)
		return NULL;
	Pitch = pSurface->m_nWidth * sizeof(uint32);
	return pSurface->m_pData;
}

static void null_UnlockSurface(HLTBUFFER) {}
static bool null_OptimizeSurface(HLTBUFFER, uint32) { return true; }
static void null_UnoptimizeSurface(HLTBUFFER) {}

static bool null_LockScreen(int left, int top, int right, int bottom, void **pData, long *pPitch)
{
	if (!g_pScreen || left < 0 || top < 0 || right > (int)g_nScreenWidth || bottom > (int)g_nScreenHeight
		|| left >= right || top >= bottom)
		return false;
	*pPitch = (long)(g_nScreenWidth * sizeof(uint32));
	*pData = g_pScreen + top * g_nScreenWidth + left;
	return true;
}

static void null_UnlockScreen() {}

static bool null_GetScreenFormat(PFormat *pFormat)
{
	pFormat->Init(BPP_32, 0xFF000000, 0x00FF0000, 0x0000FF00, 0x000000FF);
	return true;
}

static void null_BlitToScreen(BlitRequest *) {}
static bool null_WarpToScreen(BlitRequest *) { return true; }
static void null_BlitFromScreen(BlitRequest *) {}
static void null_MakeScreenShot(const char *) {}
static void null_MakeCubicEnvMap(const char *, uint32, const SceneDesc &) {}

// ---------------------------------------------------------------------------
// Textures: kept in their file's format, so dtx_Create converts nothing
// ---------------------------------------------------------------------------

static void null_BindTexture(SharedTexture *, bool) {}
static void null_UnbindTexture(SharedTexture *) {}

static D3DFORMAT null_GetTextureDDFormat1(BPPIdent BPP, uint32)
{
	switch (BPP)
	{
	case BPP_32:		return D3DFMT_A8R8G8B8;
	case BPP_S3TC_DXT1:	return D3DFMT_DXT1;
	case BPP_S3TC_DXT3:	return D3DFMT_DXT3;
	case BPP_S3TC_DXT5:	return D3DFMT_DXT5;
	default:			return D3DFMT_UNKNOWN;
	}
}

static bool null_QueryDDSupport(PFormat *) { return true; }

static bool null_GetTextureDDFormat2(BPPIdent BPP, uint32, PFormat *pFormat)
{
	if (BPP == BPP_32)
		pFormat->Init(BPP, 0xFF000000, 0x00FF0000, 0x0000FF00, 0x000000FF);
	else
		pFormat->Init(BPP, 0, 0, 0, 0);
	return true;
}

// Textures loaded from a file never come here (GetTextureDDFormat2 gives them
// their own format); textures made from memory do, once for each mipmap: the
// fonts, CSysTexInterface::CreateTextureFromData. Source and destination
// always have the same format there, so a level is the source resampled.
static bool null_ConvertTexDataToDD(uint8 *pSrc, PFormat *pSrcFormat, uint32 nSrcWidth, uint32 nSrcHeight,
	uint8 *pDst, PFormat *pDstFormat, BPPIdent, uint32, uint32 nDstWidth, uint32 nDstHeight)
{
	if (!pSrc || !pDst || pSrcFormat->GetType() != pDstFormat->GetType())
		return false;
	uint32 nBytes = pSrcFormat->GetType() == BPP_32 ? 4 : pSrcFormat->GetType() == BPP_16 ? 2 : 0;
	if (!nBytes)
	{
		// Compressed: only the level that is the source itself
		uint32 nSize = CalcImageSize(pDstFormat->GetType(), nDstWidth, nDstHeight);
		if (nSrcWidth == nDstWidth && nSrcHeight == nDstHeight)
			memcpy(pDst, pSrc, nSize);
		else
			memset(pDst, 0, nSize);
		return true;
	}
	for (uint32 y = 0; y < nDstHeight; ++y)
	{
		const uint8 *pRow = pSrc + (y * nSrcHeight / nDstHeight) * nSrcWidth * nBytes;
		for (uint32 x = 0; x < nDstWidth; ++x, pDst += nBytes)
			memcpy(pDst, pRow + (x * nSrcWidth / nDstWidth) * nBytes, nBytes);
	}
	return true;
}

static void null_DrawPrimSetTexture(SharedTexture *) {}
static void null_DrawPrimDisableTextures() {}

// ---------------------------------------------------------------------------
// Frame
// ---------------------------------------------------------------------------

namespace
{
	char g_RenderContext;
	bool g_bIn3D = false;
	bool g_bInOptimized2D = false;
	LTSurfaceBlend g_Optimized2DBlend = LTSURFACEBLEND_ALPHA;
	HLTCOLOR g_Optimized2DColor = 0xFFFFFFFF;
}

static int null_Init(RenderStructInit *pInit)
{
	pInit->m_RendererVersion = LTRENDER_VERSION;
	LTStrCpy(pInit->m_Mode.m_InternalName, "Vita", sizeof(pInit->m_Mode.m_InternalName));
	LTStrCpy(pInit->m_Mode.m_Description, "PS Vita (null renderer)", sizeof(pInit->m_Mode.m_Description));

	free(g_pScreen);
	g_nScreenWidth = pInit->m_Mode.m_Width;
	g_nScreenHeight = pInit->m_Mode.m_Height;
	g_pScreen = (uint32*)calloc((size_t)g_nScreenWidth * g_nScreenHeight, sizeof(uint32));
	return g_pScreen ? RENDER_OK : RENDER_ERROR;
}

static void null_Term(bool)
{
	free(g_pScreen);
	g_pScreen = NULL;
	g_nScreenWidth = g_nScreenHeight = 0;
	g_bIn3D = g_bInOptimized2D = false;
}

static IDirect3DDevice8 *null_GetD3DDevice() { return NULL; }

static HRENDERCONTEXT null_CreateContext() { return (HRENDERCONTEXT)&g_RenderContext; }
static void null_DeleteContext(HRENDERCONTEXT) {}
static void null_Clear(LTRect *, uint32, LTRGBColor &) {}

static bool null_Start3D() { if (g_bIn3D) return false; g_bIn3D = true; return true; }
static bool null_End3D() { if (!g_bIn3D) return false; g_bIn3D = false; return true; }
static bool null_IsIn3D() { return g_bIn3D; }

static bool null_StartOptimized2D() { g_bInOptimized2D = true; return true; }
static void null_EndOptimized2D() { g_bInOptimized2D = false; }
static bool null_IsInOptimized2D() { return g_bInOptimized2D; }
static bool null_SetOptimized2DBlend(LTSurfaceBlend blend) { g_Optimized2DBlend = blend; return true; }
static bool null_GetOptimized2DBlend(LTSurfaceBlend &blend) { blend = g_Optimized2DBlend; return true; }
static bool null_SetOptimized2DColor(HLTCOLOR color) { g_Optimized2DColor = color; return true; }
static bool null_GetOptimized2DColor(HLTCOLOR &color) { color = g_Optimized2DColor; return true; }

static int null_RenderScene(SceneDesc *) { return RENDER_OK; }
static void null_RenderCommand(int, char **) {}
static void null_SwapBuffers(uint) {}
static void null_ReadConsoleVariables() {}

static void null_GetRenderInfo(RenderInfoStruct *pStruct)
{
	if (pStruct)
		memset(pStruct, 0, sizeof(*pStruct));
}

static bool null_SetLightGroupColor(uint32, const LTVector &) { return true; }
static LTRESULT null_SetOccluderEnabled(uint32, bool) { return LT_OK; }
static LTRESULT null_GetOccluderEnabled(uint32, bool *pEnabled)
{
	if (pEnabled)
		*pEnabled = true;
	return LT_OK;
}

static uint32 null_GetTextureEffectVarID(const char *, uint32) { return 0; }
static bool null_SetTextureEffectVar(uint32, uint32, float) { return true; }

static bool null_AddGlowRenderStyleMapping(const char *, const char *) { return true; }
static bool null_SetGlowDefaultRenderStyle(const char *) { return true; }
static bool null_SetNoGlowRenderStyle(const char *) { return true; }

// render_a's objectgroupmgr.cpp, whose precompiled header is Direct3D's.
uint16 CObjectGroupMgr::s_nObjectGroups[MAX_OBJECT_RENDER_GROUPS];

// ---------------------------------------------------------------------------
// The renderer's entry points (render.h)
// ---------------------------------------------------------------------------

RMode *rdll_GetSupportedModes()
{
	// The Vita's native resolution, the only mode there is.
	RMode *pMode = new RMode;
	memset(pMode, 0, sizeof(*pMode));
	pMode->m_bHWTnL = true;
	LTStrCpy(pMode->m_InternalName, "Vita", sizeof(pMode->m_InternalName));
	LTStrCpy(pMode->m_Description, "PS Vita (null renderer)", sizeof(pMode->m_Description));
	pMode->m_Width = 960;
	pMode->m_Height = 544;
	pMode->m_BitDepth = 32;
	pMode->m_pNext = NULL;
	return pMode;
}

void rdll_FreeModeList(RMode *pModes)
{
	while (pModes)
	{
		RMode *pNext = pModes->m_pNext;
		delete pModes;
		pModes = pNext;
	}
}

void rdll_RenderDLLSetup(RenderStruct *pStruct)
{
	g_pNullStruct = pStruct;

	pStruct->Init						= null_Init;
	pStruct->Term						= null_Term;
	pStruct->GetD3DDevice				= null_GetD3DDevice;
	pStruct->BindTexture				= null_BindTexture;
	pStruct->UnbindTexture				= null_UnbindTexture;
	pStruct->QueryDDSupport				= null_QueryDDSupport;
	pStruct->GetTextureDDFormat1		= null_GetTextureDDFormat1;
	pStruct->GetTextureDDFormat2		= null_GetTextureDDFormat2;
	pStruct->ConvertTexDataToDD			= null_ConvertTexDataToDD;
	pStruct->DrawPrimSetTexture			= null_DrawPrimSetTexture;
	pStruct->DrawPrimDisableTextures	= null_DrawPrimDisableTextures;
	pStruct->CreateContext				= null_CreateContext;
	pStruct->DeleteContext				= null_DeleteContext;
	pStruct->Clear						= null_Clear;
	pStruct->Start3D					= null_Start3D;
	pStruct->End3D						= null_End3D;
	pStruct->IsIn3D						= null_IsIn3D;
	pStruct->StartOptimized2D			= null_StartOptimized2D;
	pStruct->EndOptimized2D				= null_EndOptimized2D;
	pStruct->SetOptimized2DBlend		= null_SetOptimized2DBlend;
	pStruct->GetOptimized2DBlend		= null_GetOptimized2DBlend;
	pStruct->SetOptimized2DColor		= null_SetOptimized2DColor;
	pStruct->GetOptimized2DColor		= null_GetOptimized2DColor;
	pStruct->IsInOptimized2D			= null_IsInOptimized2D;
	pStruct->OptimizeSurface			= null_OptimizeSurface;
	pStruct->UnoptimizeSurface			= null_UnoptimizeSurface;
	pStruct->RenderScene				= null_RenderScene;
	pStruct->RenderCommand				= null_RenderCommand;
	pStruct->SwapBuffers				= null_SwapBuffers;
	pStruct->GetScreenFormat			= null_GetScreenFormat;
	pStruct->CreateSurface				= null_CreateSurface;
	pStruct->DeleteSurface				= null_DeleteSurface;
	pStruct->GetSurfaceInfo				= null_GetSurfaceInfo;
	pStruct->LockSurface				= null_LockSurface;
	pStruct->UnlockSurface				= null_UnlockSurface;
	pStruct->LockScreen					= null_LockScreen;
	pStruct->UnlockScreen				= null_UnlockScreen;
	pStruct->MakeScreenShot				= null_MakeScreenShot;
	pStruct->MakeCubicEnvMap			= null_MakeCubicEnvMap;
	pStruct->ReadConsoleVariables		= null_ReadConsoleVariables;
	pStruct->GetRenderInfo				= null_GetRenderInfo;
	pStruct->CreateRenderObject			= null_CreateRenderObject;
	pStruct->DestroyRenderObject		= null_DestroyRenderObject;
	pStruct->BlitToScreen				= null_BlitToScreen;
	pStruct->BlitFromScreen				= null_BlitFromScreen;
	pStruct->WarpToScreen				= null_WarpToScreen;
	pStruct->LoadWorldData				= null_LoadWorldData;
	pStruct->SetLightGroupColor			= null_SetLightGroupColor;
	pStruct->SetOccluderEnabled			= null_SetOccluderEnabled;
	pStruct->GetOccluderEnabled			= null_GetOccluderEnabled;
	pStruct->GetTextureEffectVarID		= null_GetTextureEffectVarID;
	pStruct->SetTextureEffectVar		= null_SetTextureEffectVar;
	// The object groups are the renderer's own (render_a's objectgroupmgr.h).
	pStruct->IsObjectGroupEnabled		= CObjectGroupMgr::IsObjectGroupEnabled;
	pStruct->SetObjectGroupEnabled		= CObjectGroupMgr::SetObjectGroupEnabled;
	pStruct->SetAllObjectGroupEnabled	= CObjectGroupMgr::SetAllObjectGroupEnabled;
	pStruct->AddGlowRenderStyleMapping	= null_AddGlowRenderStyleMapping;
	pStruct->SetGlowDefaultRenderStyle	= null_SetGlowDefaultRenderStyle;
	pStruct->SetNoGlowRenderStyle		= null_SetNoGlowRenderStyle;

	CObjectGroupMgr::InitObjectGroups();
}

// ---------------------------------------------------------------------------
// Render styles (ILTRenderStyles, registered as the D3D renderer's)
// ---------------------------------------------------------------------------

namespace
{
	// A render style that keeps what it is given and draws nothing. The
	// file's passes are not read: the null renderer has nothing to use them
	// for.
	class CNullRenderStyle : public CRenderStyle
	{
	public:
		CNullRenderStyle() : m_bCached(false) { SetDefaults(); }

		// Loaded by name: the cache's own reference is never given up.
		bool m_bCached;

		virtual bool SetLightingMaterial(LightingMaterial &LightMaterial) { m_Material = LightMaterial; return true; }
		virtual bool GetLightingMaterial(LightingMaterial *pLightMaterial) { if (!pLightMaterial) return false; *pLightMaterial = m_Material; return true; }
		virtual bool AddRenderPass(RenderPassOp &Renderpass) { m_aPasses.push_back(Renderpass); return true; }
		virtual bool RemoveRenderPass(uint32 iPass)
		{
			if (iPass >= m_aPasses.size()) return false;
			m_aPasses.erase(m_aPasses.begin() + iPass);
			return true;
		}
		virtual bool SetRenderPass(uint32 iPass, RenderPassOp &RenderPass)
		{
			if (iPass >= m_aPasses.size()) return false;
			m_aPasses[iPass] = RenderPass;
			return true;
		}
		virtual bool GetRenderPass(uint32 iPass, RenderPassOp *pRenderPass)
		{
			if (iPass >= m_aPasses.size() || !pRenderPass) return false;
			*pRenderPass = m_aPasses[iPass];
			return true;
		}
		virtual uint32 GetRenderPassCount() { return (uint32)m_aPasses.size(); }
		virtual bool Load_LTBData(ILTStream *) { return true; }
		virtual bool Compile() { return true; }
		virtual void SetDefaults()
		{
			memset(&m_Material, 0, sizeof(m_Material));
			m_aPasses.clear();
		}
		virtual bool CopyRenderStyle(CRenderStyle *pSrcRenderStyle)
		{
			if (!pSrcRenderStyle) return false;
			pSrcRenderStyle->GetLightingMaterial(&m_Material);
			m_aPasses.clear();
			for (uint32 iPass = 0; iPass < pSrcRenderStyle->GetRenderPassCount(); ++iPass)
			{
				RenderPassOp Pass;
				if (pSrcRenderStyle->GetRenderPass(iPass, &Pass))
					m_aPasses.push_back(Pass);
			}
			return true;
		}
		virtual bool IsSupportedOnDevice() { return true; }

	private:
		LightingMaterial m_Material;
		std::vector<RenderPassOp> m_aPasses;
	};
}

class D3DRenderStyles : public ILTRenderStyles
{
public:
	declare_interface(D3DRenderStyles);

	virtual CRenderStyle *DuplicateRenderStyle(CRenderStyle *pRendStyle)
	{
		CNullRenderStyle *pNew = new CNullRenderStyle;
		pNew->CopyRenderStyle(pRendStyle);
		pNew->IncRefCount();
		return pNew;
	}

	virtual CRenderStyle *CreateRenderStyle(bool)
	{
		CNullRenderStyle *pNew = new CNullRenderStyle;
		pNew->IncRefCount();
		return pNew;
	}

	// As D3DRenderStyles::LoadRenderStyle: a file loads once, and the cache
	// holds a reference of its own (there in the file identifier's m_pData),
	// so a style loaded by name lives on after its users free it.
	virtual CRenderStyle *LoadRenderStyle(const char *szFilename)
	{
		if (!szFilename)
			return NULL;
		std::string sKey(szFilename);
		for (size_t i = 0; i < sKey.size(); ++i)
		{
			char c = sKey[i];
			if (c == '/') c = '\\';
			else if (c >= 'A' && c <= 'Z') c = (char)(c - 'A' + 'a');
			sKey[i] = c;
		}

		std::map<std::string, CNullRenderStyle*>::iterator it = m_Loaded.find(sKey);
		if (it != m_Loaded.end())
		{
			it->second->IncRefCount();
			return it->second;
		}

		CNullRenderStyle *pNew = new CNullRenderStyle;
		pNew->IncRefCount();
		pNew->IncRefCount();
		pNew->SetFilename(szFilename);
		pNew->m_bCached = true;
		m_Loaded[sKey] = pNew;
		return pNew;
	}

	virtual void FreeRenderStyle(CRenderStyle *pRendStyle)
	{
		// Every style here is a CNullRenderStyle: this interface makes them all.
		CNullRenderStyle *pStyle = static_cast<CNullRenderStyle*>(pRendStyle);
		if (!pStyle || !pStyle->GetRefCount())
			return;
		if (pStyle->m_bCached && pStyle->GetRefCount() == 1)
			return;
		if (pStyle->DecRefCount() == 0)
			delete pStyle;
	}

private:
	std::map<std::string, CNullRenderStyle*> m_Loaded;
};

define_interface(D3DRenderStyles, ILTRenderStyles);
