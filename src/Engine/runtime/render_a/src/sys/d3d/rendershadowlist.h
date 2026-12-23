#ifndef __RENDERSHADOWLIST_H__
#define __RENDERSHADOWLIST_H__

class ModelInstance;
class CRelevantLightList;
class D3DShadowTexture;
class ViewParams;
#ifdef NOLF2SRC_VITA
#include "nolf2_frame.h"
#endif

class CRenderShadowList
{
public:

	//singleton access
	static CRenderShadowList& GetSingleton();

	//given a model instance and it's light list, this will add all appropriate shadows to the list
	//of shadows to be rendered
	void	QueueShadows(ModelInstance* pInstance, const CRelevantLightList& LightList);

	//this will render all shadows in the queue to the world and flush it
	void	RenderQueuedShadows(const ViewParams& Params);

#ifdef NOLF2SRC_VITA
	// Vita: draws the queued shadows' textures ahead of the frame, so that
	// RenderQueuedShadows need not leave the screen for them; false if they
	// don't all fit, and it will do as it always did
	bool	PrepareShadows(const ViewParams& Params);
	// Whether they may not fit
	static bool	MayNotFit();
	// Makes every place's texture, with a level: one made as its shadow
	// first shows costs that frame some 40 ms
	void	MakeTextures();
#endif
	//this will empty all shadows out of the list
	void	FlushShadows();

	//call this to free all memory associated with the shadow list. This will require it to grow
	//again, but is a good chance to clean up after some level that used a lot of models
	//and caused it to grow too large
	void	FreeListMemory();

	//forces all the associated shadow textures to be invalidated
	void	InvalidateShadowTextures();

private:

	//frees all shadow textures
	void	FreeShadowTextures();

	//updates the texture list to reflect any changed console variables
	void	UpdateTextureList();

	//after the textures have been rendered into the appropriate
	//slots in the texture list, this function will render those textures on the world
	//using the data
	void	RenderTexturesOnWorld(const ViewParams& Params, uint32 nStart, uint32 nEnd, bool bBlurred);

	//renders the specified shadow into the specified texture
	bool	RenderShadowTexture(uint32 nShadow, uint32 nTexture);

	//blurs the specified texture to the other texture, assumes that the blur shader is valid
	bool	BlurShadowTexture(uint32 nSrcTex, uint32 nDestTex);

	//handles inserting a shadow into the list
	void	QueueShadow(ModelInstance* pInstance, const LTVector& vModelPos, const LTVector& vPos, const LTVector& vColor, bool bOrtho);

	//we don't want any instances other than the singleton
	CRenderShadowList();
	CRenderShadowList(const CRenderShadowList&);

#ifdef NOLF2SRC_VITA
public:
#endif
	struct SQueuedShadow
	{
		ModelInstance*	m_pInstance;
		LTVector		m_vModelPos;
		LTVector		m_vColor;
		LTVector		m_vLightPos;
		bool			m_bOrtho;

		//parameters for sorting based upon the score
		bool operator<(const SQueuedShadow& rhs) const
		{
			return m_fScore > rhs.m_fScore;
		}

		float			m_fScore;
	};

	//calculates the score for a queued shadow
	float	CalcScore(const ViewParams& Params, const SQueuedShadow& rhs);

	typedef vector<SQueuedShadow>		TShadowList;
#ifdef NOLF2SRC_VITA
#define m_cShadowList					m_acShadowList[nolf2_side()]
	void		SwapShadows(TShadowList& cOther) { m_cShadowList.swap(cOther); }
	uint32		GetNumShadows() const { return m_cShadowList.size(); }
	SQueuedShadow& GetShadow(uint32 n) { return m_cShadowList[n]; }
	// The nodes that the shadows of the list will ask for
	void		PrepareTransforms();
private:
#endif
#ifdef NOLF2SRC_VITA
	// Vita: one for each half of the renderer
	TShadowList							m_acShadowList[2];
#else
	TShadowList							m_cShadowList;
#endif

	//the list of shadow textures we have
	typedef vector<D3DShadowTexture*>	TTextureList;
	TTextureList						m_cTextureList;

	//the size of the textures in our list
	uint32								m_nTextureRes;

#ifdef NOLF2SRC_VITA
	// Vita: while PrepareShadows runs; the shadows it made, and if blurred
	bool								m_bPreparing;
	uint32								m_nPrepared;
	bool								m_bPreparedBlur;
#endif
	//flag indicating if we failed to load this pixel shader prior
	static bool							s_bFailedPSHandle;

};

#endif
