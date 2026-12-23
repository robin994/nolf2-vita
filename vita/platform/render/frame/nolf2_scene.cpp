// nolf2_scene.h

#include "precompile.h"

#include "3d_ops.h"
#include "common_draw.h"
#include "common_stuff.h"
#include "d3d_device.h"
#include "d3d_draw.h"
#include "d3d_renderworld.h"
#include "d3d_texture.h"
#include "d3dmeshrendobj_vertanim.h"
#include "de_objects.h"
#include "drawobjects.h"
#include "iltclient.h"
#include "pixelshadermgr.h"
#include "rendererconsolevars.h"
#include "rendermodelinfolist.h"
#include "rendershadowlist.h"
#include "renderstruct.h"
#include "setupmodel.h"
#include "setuptouchinglights.h"
#include "tagnodes.h"

#include "nolf2_job.h"
#include "nolf2_prof.h"
#include "nolf2_scene.h"

#include <atomic>

#include "iltcommon.h"
static ILTCommon* ilt_common_client;
define_holder_to_instance(ILTCommon, ilt_common_client, Client);

extern "C" void nolf2_log(const char* fmt, ...) __attribute__((format(printf, 1, 2)));
extern ModelDraw g_ModelDraw;
int d3d_RenderScene(SceneDesc* pDesc);
void d3d_CaptureVolumeEffect(LTVolumeEffect* pClone);
uint32 d3d_StartSnow();
void d3d_SetSnow(uint32 nScene, bool bWait);

bool g_bNolf2Capturing;

namespace
{
	// The sets of what is visible, all but the lights' (the renderer never
	// fills it)
	AllocSet VisibleSet::* const k_apSets[] = {
		&VisibleSet::m_SolidModels, &VisibleSet::m_TranslucentModels, &VisibleSet::m_TranslucentSprites, &VisibleSet::m_NoZSprites,
		&VisibleSet::m_SolidWorldModels, &VisibleSet::m_TranslucentWorldModels, &VisibleSet::m_SolidPolyGrids,
		&VisibleSet::m_EarlyTranslucentPolyGrids, &VisibleSet::m_TranslucentPolyGrids, &VisibleSet::m_LineSystems,
		&VisibleSet::m_ParticleSystems, &VisibleSet::m_SolidVolumeEffects, &VisibleSet::m_TranslucentVolumeEffects,
	};
	enum { k_nSets = sizeof(k_apSets) / sizeof(k_apSets[0]) };

	// What a scene has besides the packet's bytes: the lists change hands by
	// swapping, so they keep their memory
	struct Scene
	{
		std::atomic<bool> bBusy;
		SceneDesc Desc;
		ViewParams Params;
		uint16 nFrameCode;
		uint32 nObjectCode;
		LTObject** apSets[k_nSets];
		uint32 anSets[k_nSets];
		DynamicLight** apObjectLights;
		DynamicLight** apWorldLights;
		uint32 nObjectLights, nWorldLights;
		CRenderModelInfoList::TModelInfoList aModels;
		CRenderShadowList::TShadowList aShadows;
		CD3D_RenderWorld::SFrameOccluders Occluders;
		uint32 nSnow;
	};
	// One a packet, and one being filled
	Scene g_aScenes[3];

	SceneDesc g_BackendDesc;
	uint32 g_nTicks;		// where the backend's CountAdders write

	Scene* TakeScene()
	{
		for (int i = 0; i < 2; ++i)
		{
			for (Scene& s : g_aScenes)
				if (!s.bBusy.load())
				{
					s.bBusy.store(true);
					return &s;
				}
			nolf2_frame_drain("too many scenes");
		}
		return NULL;
	}

	// --- Backend -----------------------------------------------------------

	void Play(Scene* p)
	{
		g_BackendDesc = p->Desc;
		g_pSceneDesc = &g_BackendDesc;
		g_ViewParams = p->Params;
		g_CurFrameCode = p->nFrameCode;
		g_CurObjectFrameCode = p->nObjectCode;
		g_have_world = true;
		VisibleSet& VS = *d3d_GetVisibleSet();
		VS.ClearSet();
		for (int i = 0; i < k_nSets; ++i)
		{
			AllocSet& Set = VS.*k_apSets[i];
			memcpy(Set.m_pObjects, p->apSets[i], p->anSets[i] * sizeof(LTObject*));
			Set.m_nObjects = p->anSets[i];
		}
		g_nNumObjectDynamicLights = p->nObjectLights;
		memcpy(g_ObjectDynamicLights, p->apObjectLights, p->nObjectLights * sizeof(DynamicLight*));
		g_nNumWorldDynamicLights = p->nWorldLights;
		memcpy(g_WorldDynamicLights, p->apWorldLights, p->nWorldLights * sizeof(DynamicLight*));
		CRenderModelInfoList::GetSingleton().Swap(p->aModels);
		CRenderShadowList::GetSingleton().SwapShadows(p->aShadows);
		g_Device.m_pRenderWorld->GetFrameOccludersOfSide().Swap(p->Occluders);
		const uint32 nSnow = p->nSnow;
		p->bBusy.store(false);

		d3d_SetSnow(nSnow, false);
		d3d_RenderScene(&g_BackendDesc);
		d3d_SetSnow(nSnow, true);
	}

	// --- Copies ------------------------------------------------------------

	// Original to copy, for one capture
	class CloneMap
	{
	public:
		void Clear() { memset(m_aKeys, 0, sizeof(m_aKeys)); m_nUsed = 0; }
		// The slot of p's copy, NULL in it if there is none yet
		LTObject*& Find(const LTObject* p)
		{
			uint32 n = ((uint32)p >> 4) * 2654435761u >> (32 - k_nBits);
			while (m_aKeys[n] && m_aKeys[n] != p)
				n = (n + 1) & (k_nSize - 1);
			if (!m_aKeys[n])
			{
				if (++m_nUsed == k_nSize)
				{
					nolf2_log("scene: more than %d objects", k_nSize - 1);
					abort();
				}
				m_aKeys[n] = p;
				m_aCopies[n] = NULL;
			}
			return m_aCopies[n];
		}
	private:
		// The sets hold 1,300 objects at most
		enum { k_nBits = 12, k_nSize = 1 << k_nBits };
		const LTObject* m_aKeys[k_nSize];
		LTObject* m_aCopies[k_nSize];
		uint32 m_nUsed;
	};
	CloneMap g_Map;

	// The object's bytes, its virtual table's pointer too: the copy is never
	// destroyed, and its links still point where the original's do
	template <class T> T* Bytes(const LTObject* p) { return (T*)memcpy(nolf2_frame_alloc(sizeof(T)), (const void*)p, sizeof(T)); }

	ModelInstance* CopyModel(ModelInstance* p)
	{
		ModelInstance* pNew = Bytes<ModelInstance>(p);
		p->CopyPose(pNew, nolf2_frame_alloc(p->GetPoseBytes()));
		return pNew;
	}

	LTParticleSystem* CopyParticles(LTParticleSystem* p)
	{
		LTParticleSystem* pNew = Bytes<LTParticleSystem>(p);
		PSParticle* pHead = &pNew->m_ParticleHead;
		PSParticle* pOut = p->m_nParticles > 0 ? (PSParticle*)nolf2_frame_alloc(p->m_nParticles * sizeof(PSParticle)) : NULL;
		PSParticle* pLast = pHead;
		int n = 0;
		for (const PSParticle* pCur = p->m_ParticleHead.m_pNext; n < p->m_nParticles && pCur != &p->m_ParticleHead; pCur = pCur->m_pNext, ++n)
		{
			memcpy((void*)&pOut[n], (const void*)pCur, sizeof(PSParticle));
			pLast->m_pNext = &pOut[n];
			pLast = &pOut[n];
		}
		pLast->m_pNext = pHead;
		pNew->m_nParticles = n;
		return pNew;
	}

	LineSystem* CopyLines(LineSystem* p)
	{
		LineSystem* pNew = Bytes<LineSystem>(p);
		LSLine* pLast = &pNew->m_LineHead;
		for (const LSLine* pCur = p->m_LineHead.m_pNext; pCur != &p->m_LineHead; pCur = pCur->m_pNext)
		{
			pLast->m_pNext = (LSLine*)memcpy(nolf2_frame_alloc(sizeof(LSLine)), (const void*)pCur, sizeof(LSLine));
			pLast = pLast->m_pNext;
		}
		pLast->m_pNext = &pNew->m_LineHead;
		return pNew;
	}

	LTPolyGrid* CopyGrid(LTPolyGrid* p)
	{
		LTPolyGrid* pNew = Bytes<LTPolyGrid>(p);
		if (p->m_Data)
		{
			// The first and the last vertex's normals read a height too far
			// (drawpolygrid.cpp, as the original): the same ones here
			pNew->m_Data = Nolf2FrameCopy(p->m_Data - 1, p->m_Width * p->m_Height + 2) + 1;
		}
		if (p->m_Indices)
			pNew->m_Indices = Nolf2FrameCopy(p->m_Indices, p->m_nIndices);
		if (p->m_pValidMask)
			pNew->m_pValidMask = Nolf2FrameCopy(p->m_pValidMask, p->m_nValidMaskWidth * p->m_Height);
		return pNew;
	}

	LTObject* Copy(LTObject* p)
	{
		LTObject*& pNew = g_Map.Find(p);
		if (pNew)
			return pNew;
		switch (p->m_ObjectType)
		{
		case OT_MODEL: pNew = CopyModel(p->ToModel()); break;
		case OT_WORLDMODEL: pNew = Bytes<WorldModelInstance>(p); break;
		case OT_CONTAINER: pNew = Bytes<ContainerInstance>(p); break;
		case OT_SPRITE: pNew = Bytes<SpriteInstance>(p); break;
		case OT_LIGHT: pNew = Bytes<DynamicLight>(p); break;
		case OT_PARTICLESYSTEM: pNew = CopyParticles(p->ToParticleSystem()); break;
		case OT_POLYGRID: pNew = CopyGrid(p->ToPolyGrid()); break;
		case OT_LINESYSTEM: pNew = CopyLines(p->ToLineSystem()); break;
		case OT_VOLUMEEFFECT:
			pNew = Bytes<LTVolumeEffect>(p);
			d3d_CaptureVolumeEffect(pNew->ToVolumeEffect());
			break;
		default: pNew = Bytes<LTObject>(p); break;
		}
		// Only a shadow asks for them, and gets them from CopyAttachments
		pNew->m_Attachments = NULL;
		return pNew;
	}

	template <class T> T** CopyList(T* const* ap, uint32 n)
	{
		T** apNew = (T**)nolf2_frame_alloc(n * sizeof(T*));
		for (uint32 i = 0; i < n; ++i)
			apNew[i] = (T*)Copy(ap[i]);
		return apNew;
	}

	struct CopiedAttachment
	{
		Attachment* Get() { return (Attachment*)aBytes; }
		LTObject* pChild;
		uint32 aBytes[(sizeof(Attachment) + 3) / 4];
	};

	void CopyAttachments(ModelInstance* p)
	{
		LTObject* pNew = Copy(p);
		if (pNew->m_Attachments)
			return;
		Attachment** ppLast = &pNew->m_Attachments;
		for (Attachment* pCur = p->m_Attachments; pCur; pCur = pCur->m_pNext)
		{
			HOBJECT hParent = NULL, hChild = NULL;
			ilt_common_client->GetAttachmentObjects((HATTACHMENT)pCur, hParent, hChild);
			LTObject* pChild = (LTObject*)hChild;
			if (!pChild || pChild->m_ObjectType != OT_MODEL)
				continue;
			CopiedAttachment* pA = (CopiedAttachment*)nolf2_frame_alloc(sizeof(CopiedAttachment));
			memcpy(pA->aBytes, (const void*)pCur, sizeof(Attachment));
			pA->pChild = Copy(pChild);
			*ppLast = pA->Get();
			ppLast = &pA->Get()->m_pNext;
			*ppLast = NULL;
		}
	}

	// --- Textures ----------------------------------------------------------

	enum { k_nWants = 64 };
	SharedTexture* g_apWants[k_nWants];		// the backend's, read when it is idle
	std::atomic<unsigned> g_nWants(0);
	bool g_bShaders;

	// Loads what the backend missed, and the pixel shaders once: it does not
	// read files
	void Load()
	{
		if (g_nWants.load())
		{
			nolf2_frame_drain("textures the backend missed");
			const unsigned n = g_nWants.exchange(0);
			for (unsigned i = 0; i < n; ++i)
				d3d_BindTexture(g_apWants[i], false);
		}
		if (!g_bShaders)
		{
			nolf2_frame_drain("pixel shaders");
			// Held for as long as the device: the names as the renderer asks them
			static CPixelShaderHandle s_ah[3];
			static const char* const k_apNames[3] = { "ps\\envbumpmap.ps", "PS\\BlurShadow.ps", "ps\\screenglow.ps" };
			for (int i = 0; i < 3; ++i)
				s_ah[i] = CPixelShaderMgr::GetSingleton().LoadPixelShader(k_apNames[i], i != 2);
			g_bShaders = true;
		}
	}

	struct Binder
	{
		void Add(SharedTexture* p)
		{
			if (!p || p->m_pRenderData)
				return;
			if (!bDrained)
				nolf2_frame_drain("textures not loaded yet");
			bDrained = true;
			d3d_BindTexture(p, false);
		}
		void Add(const SpriteTracker& t) { if (t.m_pCurFrame) Add(t.m_pCurFrame->m_pTex); }
		void Add(LTObject* p)
		{
			switch (p->m_ObjectType)
			{
			case OT_SPRITE: Add(p->ToSprite()->m_SpriteTracker); break;
			case OT_PARTICLESYSTEM: Add(p->ToParticleSystem()->m_pCurTexture); break;
			case OT_VOLUMEEFFECT: Add(p->ToVolumeEffect()->m_DPTexture); break;
			case OT_POLYGRID:
				if (p->ToPolyGrid()->m_pSprite)
				{
					Add(p->ToPolyGrid()->m_SpriteTracker);
					Add(p->ToPolyGrid()->m_pEnvMap);
				}
				break;
			}
		}
		bool bDrained;
	};

	// Drawings and prints that ask for the game's thread
	bool Debugging()
	{
		return g_CV_ShowPolyCounts || g_CV_ShowCullCounts || g_CV_ShowTextureCounts || g_CV_ShowTextureMemory || g_CV_ShowModelRenderInfo
			|| g_CV_ShowRenderedObjectCounts || g_CV_ShowMemStats_Render || g_CV_ModelDebug_DrawBoxes || g_CV_ModelDebug_DrawTouchingLights
			|| g_CV_ModelDebug_DrawSkeleton || g_CV_DrawCastShadowLights || g_CV_ModelShadow_Proj_DrawLights
			|| g_CV_ModelShadow_Proj_DrawShadowTex || g_CV_ModelShadow_Proj_DrawProjPlane || g_CV_DrawWorldTree || g_CV_DrawRenderBlocks
			|| g_CV_LockPVS || g_CV_DebugRBTri || g_CV_DebugRBCur || g_CV_DebugRBAll || g_CV_DebugRBFrustum || g_CV_DebugRBNoOccluders
			|| g_CV_DebugRBDrawOccluders || g_CV_DebugRBTime || g_CV_RenderDebug || !g_CV_DrawWorld;
	}

	// What each half asks of the game's objects; false if one is to be drawn
	// by the game itself
	bool Find(SceneDesc* pDesc)
	{
		if (!d3d_InitFrame(&g_ViewParams, pDesc) || Debugging())
			return false;
		d3d_InitObjectQueues();
		d3d_TagVisibleLeaves(g_ViewParams);
		VisibleSet& VS = *d3d_GetVisibleSet();
		if (!VS.m_SolidCanvases.IsEmpty() || !VS.m_TranslucentCanvases.IsEmpty())
			return false;
		{
			Nolf2Prof cProf(NOLF2_PROF_MODELINFO);
			g_ModelDraw.QueueAllModelInfo();
		}
		Nolf2Prof cProf(NOLF2_PROF_POSE);
		AllocSet* const apModels[] = { &VS.m_SolidModels, &VS.m_TranslucentModels };
		for (AllocSet* pSet : apModels)
			for (uint32 i = 0; i < pSet->m_nObjects; ++i)
				g_ModelDraw.PrepareTransforms(pSet->m_pObjects[i]->ToModel());
		CRenderShadowList::GetSingleton().PrepareTransforms();
		return true;
	}

	bool IsGridDrawn(const LTPolyGrid* p) { return p->m_Data && p->m_Indices && p->m_nIndices && p->m_Width >= 2 && p->m_Height >= 2; }

	void CopyScene(SceneDesc* pDesc, Scene* pOut)
	{
		Nolf2Prof cProf(NOLF2_PROF_COPY);
		VisibleSet& VS = *d3d_GetVisibleSet();
		g_Map.Clear();

		// Textures first: loading one submits the packet
		Binder cBinder = { false };
		bool bGrids = false;
		for (int i = 0; i < k_nSets; ++i)
		{
			AllocSet& Set = VS.*k_apSets[i];
			for (uint32 n = 0; n < Set.m_nObjects; ++n)
			{
				LTObject* p = Set.m_pObjects[n];
				cBinder.Add(p);
				// "It was drawn", for the client's updates
				if (p->m_ObjectType == OT_PARTICLESYSTEM)
					p->m_Flags |= g_CV_DrawParticles ? FLAG_INTERNAL1 : 0;
				else if (p->m_ObjectType == OT_POLYGRID)
					bGrids = true;
			}
		}
		for (int i = 0; i < pDesc->m_nSkyObjects; ++i)
		{
			LTObject* p = pDesc->m_SkyObjects[i];
			cBinder.Add(p);
			bGrids |= p->m_ObjectType == OT_POLYGRID;
		}
		// The waves' step may still be writing the heights
		if (bGrids)
		{
			nolf2_job_wait();
			AllocSet* const apGrids[] = { &VS.m_SolidPolyGrids, &VS.m_EarlyTranslucentPolyGrids, &VS.m_TranslucentPolyGrids };
			for (AllocSet* pSet : apGrids)
				for (uint32 n = 0; n < pSet->m_nObjects; ++n)
					if (IsGridDrawn(pSet->m_pObjects[n]->ToPolyGrid()))
						pSet->m_pObjects[n]->m_Flags |= FLAG_INTERNAL1;
			for (int i = 0; i < pDesc->m_nSkyObjects; ++i)
			{
				LTObject* p = pDesc->m_SkyObjects[i];
				if (p->m_ObjectType == OT_POLYGRID && (p->m_Flags & FLAG_VISIBLE) && g_CV_DrawPolyGrids && IsGridDrawn(p->ToPolyGrid()))
					p->m_Flags |= FLAG_INTERNAL1;
			}
		}

		pOut->Desc = *pDesc;
		pOut->Desc.m_pTicks_Render_Objects = pOut->Desc.m_pTicks_Render_Models = pOut->Desc.m_pTicks_Render_Sprites =
			pOut->Desc.m_pTicks_Render_WorldModels = pOut->Desc.m_pTicks_Render_ParticleSystems = &g_nTicks;
		pOut->Desc.m_SkyObjects = CopyList(pDesc->m_SkyObjects, pDesc->m_nSkyObjects);
		pOut->Desc.m_pObjectList = NULL;
		pOut->Desc.m_ObjectListSize = 0;
		pOut->Desc.m_ModelHookFn = NULL;
		pOut->Params = g_ViewParams;
		pOut->nFrameCode = g_CurFrameCode;
		pOut->nObjectCode = g_CurObjectFrameCode;
		for (int i = 0; i < k_nSets; ++i)
		{
			AllocSet& Set = VS.*k_apSets[i];
			pOut->apSets[i] = CopyList(Set.m_pObjects, Set.m_nObjects);
			pOut->anSets[i] = Set.m_nObjects;
		}
		pOut->nObjectLights = g_nNumObjectDynamicLights;
		pOut->apObjectLights = CopyList(g_ObjectDynamicLights, g_nNumObjectDynamicLights);
		pOut->nWorldLights = g_nNumWorldDynamicLights;
		pOut->apWorldLights = CopyList(g_WorldDynamicLights, g_nNumWorldDynamicLights);
		// The static lights each lit system touches: finding them marks the tree
		for (uint32 i = 0; i < VS.m_ParticleSystems.m_nObjects; ++i)
		{
			const LTParticleSystem* p = VS.m_ParticleSystems.m_pObjects[i]->ToParticleSystem();
			if (p->m_psFlags & PS_LIGHT)
				d3d_CaptureTouchingLights(Copy(VS.m_ParticleSystems.m_pObjects[i])->ToParticleSystem(), p->m_SystemCenter, p->m_SystemRadius);
		}

		CRenderShadowList& Shadows = CRenderShadowList::GetSingleton();
		for (uint32 i = 0; i < Shadows.GetNumShadows(); ++i)
		{
			CopyAttachments(Shadows.GetShadow(i).m_pInstance);
			Shadows.GetShadow(i).m_pInstance = Copy(Shadows.GetShadow(i).m_pInstance)->ToModel();
		}
		pOut->aShadows.clear();
		Shadows.SwapShadows(pOut->aShadows);

		pOut->aModels.clear();
		CRenderModelInfoList::GetSingleton().Swap(pOut->aModels);
		for (uint32 i = 0; i < pOut->aModels.size(); ++i)
		{
			ModelInstance* pNew = Copy(pOut->aModels[i].m_pInstance)->ToModel();
			pOut->aModels[i].m_pInstance = pNew;
			pOut->aModels[i].m_ModelHookData.m_hObject = (HLOCALOBJ)pNew;
		}

		g_Device.m_pRenderWorld->GetFrameOccludersOfSide().Swap(pOut->Occluders);
		pOut->nSnow = d3d_StartSnow();
	}
}

bool nolf2_scene_capture(SceneDesc* pDesc)
{
	if (!pDesc || pDesc->m_DrawMode != DRAWMODE_NORMAL || !pDesc->m_hRenderContext
		|| !g_Device.m_pRenderWorld || g_Device.m_pRenderWorld->NeedsBind())
		return false;
	Load();
	Scene* pScene = TakeScene();
	if (!pScene)
		return false;
	g_bNolf2Capturing = true;
	const bool bFound = Find(pDesc);
	if (bFound)
		CopyScene(pDesc, pScene);
	g_bNolf2Capturing = false;
	if (!bFound)
	{
		pScene->bBusy.store(false);
		return false;
	}
	Nolf2Record([=] { Play(pScene); });
	return true;
}

void nolf2_scene_reset()
{
	g_bShaders = false;
	g_nWants.store(0);
}

LTObject* nolf2_scene_child(const Attachment* p)
{
	return ((const CopiedAttachment*)((const char*)p - offsetof(CopiedAttachment, aBytes)))->pChild;
}

void nolf2_scene_want(SharedTexture* p)
{
	const unsigned n = g_nWants.load();
	for (unsigned i = 0; i < n; ++i)
		if (g_apWants[i] == p)
			return;
	if (n < k_nWants)
	{
		g_apWants[n] = p;
		g_nWants.store(n + 1);
	}
}

// With the backend idle
void nolf2_scene_forget(SharedTexture* p)
{
	unsigned n = g_nWants.load();
	for (unsigned i = 0; i < n; ++i)
		if (g_apWants[i] == p)
			g_apWants[i--] = g_apWants[--n];
	g_nWants.store(n);
}

void nolf2_scene_pose(ModelInstance* pInstance, int nLODBias, float fDist, bool bHiddenToo)
{
	Model* pModel = pInstance->GetModelDB();
	const uint32 nPieces = pModel->NumPieces();
	bool bAny = false;
	for (int nPass = 0; nPass < 2; ++nPass)
	{
		for (uint32 i = 0; i < nPieces; ++i)
		{
			if (!bHiddenToo && pInstance->IsPieceHidden(i))
				continue;
			CDIModelDrawable* pLOD = pModel->GetPiece(i)->GetLODFromDist(nLODBias, fDist);
			if (!pLOD || !pLOD->GetPolyCount())
				continue;
			bAny = true;
			if (!nPass)
				pInstance->SetupLODNodePath(pLOD);
			else if (pLOD->GetType() == CRenderObject::eVAMesh)
			{
				LTMatrix m;
				pInstance->GetCachedTransform(((CD3DVAMesh*)pLOD)->GetBoneEffector(), m);
			}
		}
		if (!nPass && (bAny || bHiddenToo))
			pInstance->GetRenderingTransforms();
	}
}
