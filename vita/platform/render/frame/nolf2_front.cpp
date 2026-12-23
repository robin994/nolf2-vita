// nolf2_front.h. The rule for each function of the table is one of three:
//  - recorded: the calls of every frame;
//  - direct: it only reads, or writes, what the backend does not use;
//  - synchronous: all the others.

#include "precompile.h"

#include "d3d_device.h"
#include "d3d_renderworld.h"
#include "de_world.h"
#include "renderstruct.h"
#include "nolf2_frame.h"
#include "nolf2_front.h"
#include "nolf2_scene.h"

extern "C" void nolf2_log(const char* fmt, ...) __attribute__((format(printf, 1, 2)));

#ifdef NOLF2_SCENE_CHECK
void nolf2_check_begin(int n);
void nolf2_check_report();
#endif

namespace
{
	RenderStruct g_Real;	// the renderer's own functions

	// What the renderer will answer once it gets to this point of the packet
	struct State
	{
		bool bIn3D, bIn2D;
		LTSurfaceBlend Blend;
		HLTCOLOR Color;
	} g_Front;

	// After a synchronous call the two agree
	void ReadBack()
	{
		if (nolf2_side())
			return;
		g_Front.bIn3D = g_Real.IsIn3D();
		g_Front.bIn2D = g_Real.IsInOptimized2D();
		g_Real.GetOptimized2DBlend(g_Front.Blend);
		g_Real.GetOptimized2DColor(g_Front.Color);
	}

	struct Sync : Nolf2FrameSync
	{
		explicit Sync(const char* p) : Nolf2FrameSync(p) {}
		~Sync() { if (m_bGame) ReadBack(); }
	};

	// --- Synchronous -------------------------------------------------------

#define SYNC(R, Name, Params, Args) R Name Params { Sync cSync(#Name); return g_Real.Name Args; }

	SYNC(bool, ConvertTexDataToDD, (uint8* a, PFormat* b, uint32 c, uint32 d, uint8* e, PFormat* f, BPPIdent g, uint32 h, uint32 i, uint32 j), (a, b, c, d, e, f, g, h, i, j))
	SYNC(HRENDERCONTEXT, CreateContext, (), ())
	SYNC(void, DeleteContext, (HRENDERCONTEXT h), (h))
	SYNC(void, RenderCommand, (int argc, char** argv), (argc, argv))
	SYNC(bool, GetScreenFormat, (PFormat* p), (p))
	SYNC(HLTBUFFER, CreateSurface, (int w, int h), (w, h))
	SYNC(void, DeleteSurface, (HLTBUFFER h), (h))
	SYNC(void*, LockSurface, (HLTBUFFER h, uint32& Pitch), (h, Pitch))
	SYNC(void, UnlockSurface, (HLTBUFFER h), (h))
	SYNC(bool, OptimizeSurface, (HLTBUFFER h, uint32 c), (h, c))
	SYNC(void, UnoptimizeSurface, (HLTBUFFER h), (h))
	SYNC(bool, LockScreen, (int l, int t, int r, int b, void** p, long* pp), (l, t, r, b, p, pp))
	SYNC(void, UnlockScreen, (), ())
	SYNC(bool, WarpToScreen, (BlitRequest* p), (p))
	SYNC(void, MakeScreenShot, (const char* p), (p))
	SYNC(void, MakeCubicEnvMap, (const char* p, uint32 n, const SceneDesc& d), (p, n, d))
	SYNC(void, ReadConsoleVariables, (), ())
	SYNC(void, GetRenderInfo, (RenderInfoStruct* p), (p))
	SYNC(void, BlitFromScreen, (BlitRequest* p), (p))
	SYNC(CRenderObject*, CreateRenderObject, (CRenderObject::RENDER_OBJECT_TYPES t), (t))
	SYNC(bool, DestroyRenderObject, (CRenderObject* p), (p))
	SYNC(bool, LoadWorldData, (ILTStream* p), (p))
	SYNC(uint32, GetTextureEffectVarID, (const char* p, uint32 n), (p, n))
	SYNC(bool, AddGlowRenderStyleMapping, (const char* a, const char* b), (a, b))
	SYNC(bool, SetGlowDefaultRenderStyle, (const char* p), (p))
	SYNC(bool, SetNoGlowRenderStyle, (const char* p), (p))

	int Init(RenderStructInit* p)
	{
		int n;
		{
			Nolf2FrameSync cSync("Init");
			n = g_Real.Init(p);
		}
		if (n == RENDER_OK && nolf2_frame_init())
		{
			ReadBack();
			nolf2_scene_reset();
			nolf2_frame_ready(true);
		}
		return n;
	}

	void Term(bool bFull)
	{
		Nolf2FrameSync cSync("Term");
		nolf2_frame_ready(false);
		g_Real.Term(bFull);
	}

	void UnbindTexture(SharedTexture* p)
	{
		Sync cSync("UnbindTexture");
		nolf2_scene_forget(p);
		g_Real.UnbindTexture(p);
	}

	void BindTexture(SharedTexture* p, bool bChanged)
	{
		if (p && p->m_pRenderData && !bChanged)
			return;
		Sync cSync("BindTexture");
		g_Real.BindTexture(p, bChanged);
	}

	// Whoever asks for it draws with it (the movies)
	IDirect3DDevice8* GetD3DDevice()
	{
		if (nolf2_frame_recording())
		{
			nolf2_frame_drain("GetD3DDevice");
			nolf2_frame_off();
			ReadBack();
		}
		return g_Real.GetD3DDevice();
	}

	// --- Recorded ----------------------------------------------------------

	void Clear(LTRect* pRect, uint32 nFlags, LTRGBColor& Color)
	{
		if (!nolf2_frame_recording())
		{
			Sync cSync("Clear");
			return g_Real.Clear(pRect, nFlags, Color);
		}
		const bool bRect = pRect != NULL;
		const LTRect Rect = bRect ? *pRect : LTRect(0, 0, 0, 0);
		const LTRGBColor c = Color;
		int aRect[4] = { Rect.left, Rect.top, Rect.right, Rect.bottom };
		const uint32 nColor = c.dwordVal;
		Nolf2Record([=]
		{
			LTRect r(aRect[0], aRect[1], aRect[2], aRect[3]);
			LTRGBColor Copy;
			Copy.dwordVal = nColor;
			g_Real.Clear(bRect ? &r : NULL, nFlags, Copy);
		});
	}

	bool Start3D()
	{
		if (!nolf2_frame_recording())
		{
			Sync cSync("Start3D");
			return g_Real.Start3D();
		}
		if (g_Front.bIn3D)
			return false;
		Nolf2Record([] { g_Real.Start3D(); });
		return g_Front.bIn3D = true;
	}

	bool End3D()
	{
		if (!nolf2_frame_recording())
		{
			Sync cSync("End3D");
			return g_Real.End3D();
		}
		if (!g_Front.bIn3D)
			return false;
		Nolf2Record([] { g_Real.End3D(); });
		g_Front.bIn3D = false;
		return true;
	}

	bool IsIn3D() { return nolf2_frame_recording() ? g_Front.bIn3D : g_Real.IsIn3D(); }

	bool StartOptimized2D()
	{
		if (!nolf2_frame_recording())
		{
			Sync cSync("StartOptimized2D");
			return g_Real.StartOptimized2D();
		}
		if (!g_Front.bIn3D)
			return false;
		if (!g_Front.bIn2D)
			Nolf2Record([] { g_Real.StartOptimized2D(); });
		return g_Front.bIn2D = true;
	}

	void EndOptimized2D()
	{
		if (!nolf2_frame_recording())
		{
			Sync cSync("EndOptimized2D");
			return g_Real.EndOptimized2D();
		}
		if (!g_Front.bIn3D || !g_Front.bIn2D)
			return;
		Nolf2Record([] { g_Real.EndOptimized2D(); });
		g_Front.bIn2D = false;
	}

	bool IsInOptimized2D() { return nolf2_frame_recording() ? g_Front.bIn2D : g_Real.IsInOptimized2D(); }

	bool SetOptimized2DBlend(LTSurfaceBlend Blend)
	{
		if (!nolf2_frame_recording())
		{
			Sync cSync("SetOptimized2DBlend");
			return g_Real.SetOptimized2DBlend(Blend);
		}
		g_Front.Blend = Blend;
		Nolf2Record([=] { g_Real.SetOptimized2DBlend(Blend); });
		return Blend >= LTSURFACEBLEND_ALPHA && Blend <= LTSURFACEBLEND_MASKADD;
	}

	bool GetOptimized2DBlend(LTSurfaceBlend& Blend)
	{
		if (!nolf2_frame_recording())
			return g_Real.GetOptimized2DBlend(Blend);
		Blend = g_Front.Blend;
		return true;
	}

	bool SetOptimized2DColor(HLTCOLOR Color)
	{
		if (!nolf2_frame_recording())
		{
			Sync cSync("SetOptimized2DColor");
			return g_Real.SetOptimized2DColor(Color);
		}
		g_Front.Color = Color;
		Nolf2Record([=] { g_Real.SetOptimized2DColor(Color); });
		return true;
	}

	bool GetOptimized2DColor(HLTCOLOR& Color)
	{
		if (!nolf2_frame_recording())
			return g_Real.GetOptimized2DColor(Color);
		Color = g_Front.Color;
		return true;
	}

	void DrawPrimSetTexture(SharedTexture* p)
	{
		if (!nolf2_frame_recording())
			return g_Real.DrawPrimSetTexture(p);
		Nolf2Record([=] { g_Real.DrawPrimSetTexture(p); });
	}

	void DrawPrimDisableTextures()
	{
		if (!nolf2_frame_recording())
			return g_Real.DrawPrimDisableTextures();
		Nolf2Record([] { g_Real.DrawPrimDisableTextures(); });
	}

	// The surface itself only changes in synchronous calls
	void BlitToScreen(BlitRequest* p)
	{
		if (!nolf2_frame_recording())
		{
			Sync cSync("BlitToScreen");
			return g_Real.BlitToScreen(p);
		}
		BlitRequest* pCopy = new (nolf2_frame_alloc(sizeof(BlitRequest))) BlitRequest(*p);
		if (p->m_pSrcRect)
			pCopy->m_pSrcRect = new (nolf2_frame_alloc(sizeof(LTRect))) LTRect(*p->m_pSrcRect);
		if (p->m_pDestRect)
			pCopy->m_pDestRect = new (nolf2_frame_alloc(sizeof(LTRect))) LTRect(*p->m_pDestRect);
		Nolf2Record([=] { g_Real.BlitToScreen(pCopy); });
	}

#ifdef NOLF2_SCENE_CHECK
	// Now and then the same scene three times: from a packet, then twice drawn
	// directly with no time passing, to compare the calls to Direct3D
	void CheckScene(SceneDesc* p)
	{
		static unsigned s_n;
		if (++s_n % 40 || !nolf2_frame_recording())
			return;
		nolf2_frame_drain("check");
		SceneDesc Desc = *p;
		Desc.m_FrameTime = 0.0f;
		{
			// The state the others start from
			Sync cSync("check");
			g_Real.RenderScene(&Desc);
		}
		nolf2_check_begin(0);
		if (nolf2_scene_capture(&Desc))
		{
			nolf2_frame_drain("check");
			Sync cSync("check");
			for (int i = 1; i < 3; ++i)
			{
				nolf2_check_begin(i);
				g_Real.RenderScene(&Desc);
			}
			nolf2_check_report();
		}
		nolf2_check_begin(-1);
	}
#endif

	int RenderScene(SceneDesc* p)
	{
#ifdef NOLF2_SCENE_CHECK
		if (g_Front.bIn3D && !g_Front.bIn2D)
			CheckScene(p);
#endif
		if (nolf2_frame_recording() && g_Front.bIn3D && !g_Front.bIn2D && nolf2_scene_capture(p))
			return 0;
		Sync cSync("RenderScene");
		return g_Real.RenderScene(p);
	}

	void SwapBuffers(uint nFlags)
	{
		if (nolf2_frame_recording())
			Nolf2Record([=] { g_Real.SwapBuffers(nFlags); });
		else
		{
			Sync cSync("SwapBuffers");
			g_Real.SwapBuffers(nFlags);
		}
		nolf2_frame_end();
	}

	bool SetLightGroupColor(uint32 nID, const LTVector& vColor)
	{
		if (!nolf2_frame_recording())
		{
			Sync cSync("SetLightGroupColor");
			return g_Real.SetLightGroupColor(nID, vColor);
		}
		if (!g_Device.m_pRenderWorld)
			return false;
		const float x = vColor.x, y = vColor.y, z = vColor.z;
		Nolf2Record([=] { g_Real.SetLightGroupColor(nID, LTVector(x, y, z)); });
		return true;
	}

	bool SetTextureEffectVar(uint32 nVarID, uint32 nVar, float fValue)
	{
		// One word that the scripts read: a frame early at most
		return g_Real.SetTextureEffectVar(nVarID, nVar, fValue);
	}
}

void nolf2_front_setup(RenderStruct* p)
{
	g_Real = *p;
#define WRAP(Name) p->Name = Name
	WRAP(Init); WRAP(Term); WRAP(GetD3DDevice); WRAP(BindTexture); WRAP(UnbindTexture); WRAP(ConvertTexDataToDD);
	WRAP(DrawPrimSetTexture); WRAP(DrawPrimDisableTextures); WRAP(CreateContext); WRAP(DeleteContext); WRAP(Clear);
	WRAP(Start3D); WRAP(End3D); WRAP(IsIn3D); WRAP(StartOptimized2D); WRAP(EndOptimized2D); WRAP(IsInOptimized2D);
	WRAP(SetOptimized2DBlend); WRAP(GetOptimized2DBlend); WRAP(SetOptimized2DColor); WRAP(GetOptimized2DColor);
	WRAP(RenderScene); WRAP(RenderCommand); WRAP(SwapBuffers); WRAP(GetScreenFormat); WRAP(CreateSurface); WRAP(DeleteSurface);
	WRAP(LockSurface); WRAP(UnlockSurface); WRAP(OptimizeSurface); WRAP(UnoptimizeSurface); WRAP(LockScreen); WRAP(UnlockScreen);
	WRAP(BlitToScreen); WRAP(WarpToScreen); WRAP(MakeScreenShot); WRAP(MakeCubicEnvMap); WRAP(ReadConsoleVariables); WRAP(GetRenderInfo);
	WRAP(BlitFromScreen); WRAP(CreateRenderObject); WRAP(DestroyRenderObject); WRAP(LoadWorldData); WRAP(SetLightGroupColor);
	WRAP(GetTextureEffectVarID); WRAP(SetTextureEffectVar); WRAP(AddGlowRenderStyleMapping); WRAP(SetGlowDefaultRenderStyle); WRAP(SetNoGlowRenderStyle);
#undef WRAP
	// Direct, left as they are: the formats' questions, GetSurfaceInfo, the
	// occluders and the object groups, which only the game's half reads
}
