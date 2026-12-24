
//disable STL warnings...
#pragma warning(disable : 4786)

#include "precompile.h"
#include "d3d_device.h"
#include "modelshadowshader.h"
#include "common_draw.h"
#include "setupmodel.h"
#include "d3d_texture.h"
#include "rendererframestats.h"
#include "../shadows/d3dshadowtexture.h"			//for the optional ALPHAREF_SHADOWS compile define
#ifdef NOLF2SRC_VITA
// The port's backend (vita/platform/render/d3d8/d3d8_backend.h)
void nolf2_r_region(const RECT* pRect);
#endif

//----------------------------------------------------------
// Singleton implementation
//----------------------------------------------------------

static CModelShadowShader g_ModelShadowSingleton;

//access for the singleton object
CModelShadowShader* CModelShadowShader::GetSingleton()
{
	return &g_ModelShadowSingleton;
}

//----------------------------------------------------------
// CModelShadowShader
//----------------------------------------------------------


CModelShadowShader::CModelShadowShader() :
	m_bRendering(false),
	m_bErrorOccurred(false),
	m_pShadowTexture(NULL),
	m_bBound(false),
	m_pTempIB(NULL),
	m_nTempIBIndex(0),
	m_bPerspective(false),
	m_fProjDist(0.0f),
	m_pFadeTexture(NULL),
	m_nFadeTextureX(0),
	m_bValidatedPerspective(false),
	m_bFailedValidation(false)
{
}

CModelShadowShader::~CModelShadowShader()
{
}

//Initialization call. This is called before any calls are made to this shader, this
//allows it to perform operations such as initialization of vertex shaders, and other
//states that are constant. If it returns false, nothing should call render...
bool CModelShadowShader::BeginRendering()
{
	//setup our render states
	if(!SetRenderStates())
		return false;
	
	//used for sanity checks
	m_bRendering		= true;
	//clear our error state
	m_bErrorOccurred	= false;

	return true;
}

//called when rendering is completed. This should return false if any errors occurred
//while rendering
bool CModelShadowShader::EndRendering()
{
	RestoreRenderStates();

	return m_bErrorOccurred;
}


//Called when the world transform changes. This will be called whenever the
//rendering switches spaces and gives the shader a chance to transform any
//data it is using
bool CModelShadowShader::SetWorldTransform(const LTMatrix& mInvWorldTrans)
{
#ifdef NOLF2SRC_VITA
	// Vita: a world model's own space from here on
	m_bCanCull = false;
#endif
	//transform all of positions that we use for testing into the new world space
	m_vTransBSphereCenter = mInvWorldTrans * m_vBSphereCenter;

	//now we need to apply this to our internal texture transforms

	//first make the transpose version so D3D can use it
	D3DXMATRIX mD3DInvTrans ( mInvWorldTrans.m[0][0], mInvWorldTrans.m[1][0], mInvWorldTrans.m[2][0], mInvWorldTrans.m[3][0],
							  mInvWorldTrans.m[0][1], mInvWorldTrans.m[1][1], mInvWorldTrans.m[2][1], mInvWorldTrans.m[3][1],
							  mInvWorldTrans.m[0][2], mInvWorldTrans.m[1][2], mInvWorldTrans.m[2][2], mInvWorldTrans.m[3][2],
							  mInvWorldTrans.m[0][3], mInvWorldTrans.m[1][3], mInvWorldTrans.m[2][3], mInvWorldTrans.m[3][3]);

	//now apply it to the two channels
	D3DXMATRIX mResult = mD3DInvTrans * m_mWorldToProjector;
	PD3DDEVICE->SetTransform(D3DTS_TEXTURE0, &mResult);

	mResult = mD3DInvTrans * m_mFadeTex;
	PD3DDEVICE->SetTransform(D3DTS_TEXTURE1, &mResult);

	//success
	return true;
}

//called when beginning a shader. This can be used to do shader specific tasks such
//as setting up the vertex shader, the vertex buffers, etc.
bool CModelShadowShader::BeginShader(	uint32 nVertSize,				//the size of the vertices
										uint32 nVertType,				//the type of vertex as passed to D3D
										IDirect3DVertexBuffer8 *pVB,	//pointer to the vertex buffer
										IDirect3DIndexBuffer8 *pIB,		//the index buffer
										ERenderShader eShaderID			//the ID of the shader for custom setup
									 )
{	
	//don't even bother rendering if this is excluded
	if(IsExcluded(eShaderID))
		return false;

	//setup our Z bias to match the underlying shader
	// For DX9 there are two biases, which one is correct?
	// setup our Z bias to match the underlying shader
/*	if (GetZBias(eShaderID) != 0)
	{
		PD3DDEVICE->SetRenderState(D3DRS_SLOPESCALEDEPTHBIAS, F2DW(1.0f));
	}
	else
	{
		PD3DDEVICE->SetRenderState(D3DRS_SLOPESCALEDEPTHBIAS, F2DW(0.0f));
	}

	PD3DDEVICE->SetRenderState(D3DRS_DEPTHBIAS, F2DW(-(float)GetZBias(eShaderID)));*/
	// RETAIL: Direct3D 8's single Z bias (Lithtech.exe 0x527722; as Contract
	// J.A.C.K.'s)
	PD3DDEVICE->SetRenderState(D3DRS_ZBIAS, GetZBias(eShaderID));

	//setup our input streams for D3D
	PD3DDEVICE->SetVertexShader(nVertType);

	PD3DDEVICE->SetStreamSource(0, pVB, nVertSize);

	if(!g_CV_ModelShadow_Proj_BackFaceCull.m_Val)
	{
		PD3DDEVICE->SetIndices(pIB, 0);
	}

	return true;
}




//called to render a shader block. It takes in all data needed to render the underlying
//geometry as well as the ID of the shader type so that it can perform custom rendering
//operations upon it
bool CModelShadowShader::RenderSection(	D3DPRIMITIVETYPE nPrimType,		//primitive type being rendered, D3DPT_, must be indexed
										const uint16 *pIndices,			//the original index lists
										const SRBVertex *pVertices,		//the original vertex lists
										uint32 nTotalIndexCount,		//number of primitives being rendered
										uint32 nStartVert,				//index into the vertex buffer to begin on
										uint32 nTotalVertCount,			//number of vertices
										int32 nVertOffset,				//offset of the vertex in the original vertices list
										uint32 nStartIndex				//index into the index buffer to begin on
									)
{
	//make sure that we are rendering and that there are valid inputs
	if(!m_bRendering || !pIndices || !pVertices)
	{
		m_bErrorOccurred = true;
		return false;
	}

	assert((nTotalIndexCount % 3) == 0);

	//see if we can take the quicker route and not do any backface culling
	if(!g_CV_ModelShadow_Proj_BackFaceCull.m_Val)
	{
		//we don't have to cull, just blit our block and bail
		PD3DDEVICE->DrawIndexedPrimitive(nPrimType, nStartVert, nTotalVertCount, nStartIndex, nTotalIndexCount / 3);

		//update our model shadow tri count
		IncFrameStat(eFS_ModelShadowTriangles, nTotalIndexCount / 3);	

		//success on this one
		return true;
	}

#ifdef NOLF2SRC_MODERN
	// MODERN.md M-E69: retail locks the temporary index buffer with DISCARD
	// for every section it is given, whether or not a triangle survives the
	// cull, and never moves on from its start (m_nTempIBIndex stays 0, so
	// every draw reads from index 0 and the buffer is thrown away each
	// time). With Shadows on High every section of the world inside each
	// shadow's projection comes through here, three shadows a frame. Here
	// the buffer is locked only once a triangle survives, filled on from
	// where the last section stopped (NOOVERWRITE), drawn from there, and
	// discarded only when it is full.
	{
		uint16 *pOutIndices = NULL;
		uint32 nBaseIndex = 0;
		const uint16 *pEndIndex = &pIndices[nTotalIndexCount];
		LTVector vPolyNormal;

		for (; pIndices < pEndIndex; pIndices += 3)
		{
			const SRBVertex &v0 = pVertices[ pIndices[0] ];
			const SRBVertex &v1 = pVertices[ pIndices[1] ];
			const SRBVertex &v2 = pVertices[ pIndices[2] ];

			vPolyNormal = (v2.m_vPos - v0.m_vPos).Cross(v1.m_vPos - v0.m_vPos);
			float fMag = vPolyNormal.Mag();

			if(fabs(vPolyNormal.Dot(m_vTransBSphereCenter - v0.m_vPos)) > m_fBSphereRad * fMag)
				continue;

			if (m_ProjectorPlane.Normal().Dot(vPolyNormal) > 0.01f)
				continue;

			// The buffer full: draw what this section has in it, start over
			if (pOutIndices && (m_nTempIBIndex + nBaseIndex + 3 > k_nTempIBSize))
			{
				m_pTempIB->Unlock();
				pOutIndices = NULL;
				PD3DDEVICE->SetIndices(m_pTempIB, 0);
				PD3DDEVICE->DrawIndexedPrimitive(nPrimType, nStartVert, nTotalVertCount, m_nTempIBIndex, nBaseIndex / 3);
				IncFrameStat(eFS_ModelShadowTriangles, nBaseIndex / 3);
				m_nTempIBIndex = k_nTempIBSize;
				nBaseIndex = 0;
			}

			if (!pOutIndices)
			{
				if (m_nTempIBIndex + 3 > k_nTempIBSize)
					m_nTempIBIndex = 0;

				HRESULT hr = m_pTempIB->Lock(m_nTempIBIndex * sizeof(uint16), (k_nTempIBSize - m_nTempIBIndex) * sizeof(uint16),
								(BYTE**)&pOutIndices, m_nTempIBIndex ? D3DLOCK_NOOVERWRITE : D3DLOCK_DISCARD);
				if (FAILED(hr))
				{
					m_bErrorOccurred = true;
					return false;
				}
			}

			pOutIndices[0] = (uint16)(pIndices[0] + nVertOffset);
			pOutIndices[1] = (uint16)(pIndices[1] + nVertOffset);
			pOutIndices[2] = (uint16)(pIndices[2] + nVertOffset);
			pOutIndices += 3;
			nBaseIndex += 3;
		}

		if (pOutIndices)
		{
			m_pTempIB->Unlock();
			PD3DDEVICE->SetIndices(m_pTempIB, 0);
			PD3DDEVICE->DrawIndexedPrimitive(nPrimType, nStartVert, nTotalVertCount, m_nTempIBIndex, nBaseIndex / 3);
			IncFrameStat(eFS_ModelShadowTriangles, nBaseIndex / 3);
			m_nTempIBIndex += nBaseIndex;
		}

		return true;
	}
#else
	//now actually render the polygons by building up our culled index buffer list, and
	//rendering the polygons
	uint16 *pOutIndices;

	HRESULT hr = m_pTempIB->Lock(m_nTempIBIndex * sizeof(uint16), (k_nTempIBSize - m_nTempIBIndex) * sizeof(uint16), 
					(BYTE**)&pOutIndices, m_nTempIBIndex ? D3DLOCK_NOOVERWRITE : D3DLOCK_DISCARD);
	
	//sanity check
	if (FAILED(hr))
	{
		ASSERT(!"Failed on model shadow lighting index buffer lock!");
		m_bErrorOccurred = true;
		return false;
	}

	//setup info to keep track of our running index list that we will fill up
	uint32 nBaseIndex = 0;

	const uint16 *pEndIndex = &pIndices[nTotalIndexCount];

	//---------------------------------
	//variables for finding backfacing

	//the polygon normal
	LTVector vPolyNormal;

	for (; pIndices < pEndIndex; pIndices += 3)
	{
		// Get the vertex positions
		const SRBVertex &v0 = pVertices[ pIndices[0] ];
		const SRBVertex &v1 = pVertices[ pIndices[1] ];
		const SRBVertex &v2 = pVertices[ pIndices[2] ];

		//find the polygon normal
		vPolyNormal = (v2.m_vPos - v0.m_vPos).Cross(v1.m_vPos - v0.m_vPos);

		float fMag = vPolyNormal.Mag();
		//vPolyNormal.Normalize();

		//bounding sphere culling
		if(fabs(vPolyNormal.Dot(m_vTransBSphereCenter - v0.m_vPos)) > m_fBSphereRad * fMag)
			continue;

		if (m_ProjectorPlane.Normal().Dot(vPolyNormal) > 0.01f)
			continue;

		// Do we need to make space, if so we can just render this block and reset
		if (m_nTempIBIndex >= k_nTempIBSize)
		{
			//allow D3D to have the index buffer again
			m_pTempIB->Unlock();

			//draw our polys
			PD3DDEVICE->SetIndices(m_pTempIB, 0);
			PD3DDEVICE->DrawIndexedPrimitive(nPrimType, nStartVert, nTotalVertCount, 0, nBaseIndex / 3);

			//update our model shadow tri count
			IncFrameStat(eFS_ModelShadowTriangles, nBaseIndex / 3);	

			//reset and reobtain our handle to the indices
			m_nTempIBIndex	= 0;
			nBaseIndex		= 0;

			m_pTempIB->Lock(0, 0, (BYTE**)&pOutIndices, D3DLOCK_DISCARD);
		}

		// Write out the indices
		pOutIndices[0] = (uint16)(pIndices[0] + nVertOffset);
		pOutIndices[1] = (uint16)(pIndices[1] + nVertOffset);
		pOutIndices[2] = (uint16)(pIndices[2] + nVertOffset);

		// Move ahead in the output
		pOutIndices		+= 3;
		nBaseIndex		+= 3;
	}

	//release our hold on the index buffer
	m_pTempIB->Unlock();
	
	//see if we had vertices still waiting around in the list
	if (nBaseIndex != m_nTempIBIndex)
	{
		//we did, so we need to render them
		PD3DDEVICE->SetIndices(m_pTempIB, 0);
		PD3DDEVICE->DrawIndexedPrimitive(nPrimType, nStartVert, nTotalVertCount, 0, nBaseIndex / 3);

		//update our model shadow tri count
		IncFrameStat(eFS_ModelShadowTriangles, nBaseIndex / 3);	
		
		if (m_nTempIBIndex == k_nTempIBSize)
			m_nTempIBIndex = 0;
	}

	return true;
#endif
}

#ifdef NOLF2SRC_VITA
// Vita: the shadow multiplies the screen by its texture plus the fade's. The
// texture's border is white (RenderModelShadow and the blur leave a texel
// around), and so are the fade's ends, before the model and past the
// shadow's reach; both clamp. So a box wholly to one side of the texture, or
// wholly in one end of the fade, is multiplied by one.
bool CModelShadowShader::ChangesNothing(const LTVector& vMin, const LTVector& vMax) const
{
	if (!m_bCanCull)
		return false;
	const float cx = (vMin.x + vMax.x) * 0.5f, cy = (vMin.y + vMax.y) * 0.5f, cz = (vMin.z + vMax.z) * 0.5f;
	// (a unit more, for rounding)
	const float ex = (vMax.x - vMin.x) * 0.5f + 1.0f, ey = (vMax.y - vMin.y) * 0.5f + 1.0f, ez = (vMax.z - vMin.z) * 0.5f + 1.0f;
	const float (&a)[4][4] = m_aCull;
#define NOLF2_LOW(f0, f1, f2, f3)	((f0) * cx + (f1) * cy + (f2) * cz + (f3) - (fabsf(f0) * ex + fabsf(f1) * ey + fabsf(f2) * ez))
#define NOLF2_HIGH(f0, f1, f2, f3)	((f0) * cx + (f1) * cy + (f2) * cz + (f3) + (fabsf(f0) * ex + fabsf(f1) * ey + fabsf(f2) * ez))
	const float fHalfTexel = 0.5f / m_nFadeTextureX;
	if (NOLF2_HIGH(a[3][0], a[3][1], a[3][2], a[3][3]) <= fHalfTexel
		|| NOLF2_LOW(a[3][0], a[3][1], a[3][2], a[3][3]) >= 1.0f - fHalfTexel)
		return true;
	for (int n = 0; n < 2; ++n)
		if (NOLF2_HIGH(a[n][0], a[n][1], a[n][2], a[n][3]) <= 0.0f
			|| NOLF2_LOW(a[n][0] - a[2][0], a[n][1] - a[2][1], a[n][2] - a[2][2], a[n][3] - a[2][3]) >= 0.0f)
			return true;
#undef NOLF2_LOW
#undef NOLF2_HIGH
	return false;
}

// Vita: what ChangesNothing tells of a box, for the screen: the shadow shows
// only between the four sides of its texture and the two ends of its fade.
// The six planes' eight corners, cut at the near plane, are projected with the
// transforms that the world is drawn with.
bool CModelShadowShader::ScreenArea(RECT& Area) const
{
	D3DVIEWPORT8 View;
	PD3DDEVICE->GetViewport(&View);
	Area.left	= View.X;
	Area.top	= View.Y;
	Area.right	= View.X + View.Width;
	Area.bottom	= View.Y + View.Height;
	if (!m_bCanCull)
		return true;

	D3DXMATRIX mView, mProj;
	PD3DDEVICE->GetTransform(D3DTS_VIEW, &mView);
	PD3DDEVICE->GetTransform(D3DTS_PROJECTION, &mProj);
	const D3DXMATRIX mClip = mView * mProj;

	const float (&a)[4][4] = m_aCull;
	const float fHalfTexel = 0.5f / m_nFadeTextureX;
	float aCorner[8][4];	// in clip space; bits 0, 1, 2: which side of u, v, the fade
	for (int n = 0; n < 8; ++n)
	{
		float p[3][4];
		for (int k = 0; k < 4; ++k)
		{
			p[0][k] = a[0][k] - ((n & 1) ? a[2][k] : 0.0f);
			p[1][k] = a[1][k] - ((n & 2) ? a[2][k] : 0.0f);
			p[2][k] = a[3][k];
		}
		p[2][3] -= (n & 4) ? 1.0f - fHalfTexel : fHalfTexel;
		const LTVector v0(p[0][0], p[0][1], p[0][2]), v1(p[1][0], p[1][1], p[1][2]), v2(p[2][0], p[2][1], p[2][2]);
		const LTVector c12 = v1.Cross(v2), c20 = v2.Cross(v0), c01 = v0.Cross(v1);
		const float fDet = v0.Dot(c12);
		if (fabsf(fDet) <= 1e-6f * v0.Mag() * v1.Mag() * v2.Mag())
			return true;
		const LTVector vAt = (c12 * p[0][3] + c20 * p[1][3] + c01 * p[2][3]) * (-1.0f / fDet);
		// Past the light the sides cross over: no box
		if (a[2][0] * vAt.x + a[2][1] * vAt.y + a[2][2] * vAt.z + a[2][3] <= 0.0f)
			return true;
		for (int k = 0; k < 4; ++k)
			aCorner[n][k] = vAt.x * mClip.m[0][k] + vAt.y * mClip.m[1][k] + vAt.z * mClip.m[2][k] + mClip.m[3][k];
	}

	float x0 = 1e9f, y0 = 1e9f, x1 = -1e9f, y1 = -1e9f;
	bool bAny = false;
	const auto Point = [&](const float* p, const float* q, float t)
	{
		const float w = p[3] + (q[3] - p[3]) * t;
		if (w <= 0.0f)
			return;
		const float x = (p[0] + (q[0] - p[0]) * t) / w, y = (p[1] + (q[1] - p[1]) * t) / w;
		x0 = LTMIN(x0, x); x1 = LTMAX(x1, x);
		y0 = LTMIN(y0, y); y1 = LTMAX(y1, y);
		bAny = true;
	};
	for (int n = 0; n < 8; ++n)
	{
		const float* p = aCorner[n];
		if (p[2] >= 0.0f)
			Point(p, p, 0.0f);
		for (int b = 1; b < 8; b <<= 1)
			if (!(n & b))
			{
				const float* q = aCorner[n | b];
				if ((p[2] < 0.0f) != (q[2] < 0.0f))
					Point(p, q, p[2] / (p[2] - q[2]));
			}
	}
	if (!bAny)
		return false;

	// Two pixels more on each side, for rounding
	const float w = View.Width * 0.5f, h = View.Height * 0.5f;
	const float fLeft = LTMAX((x0 + 1.0f) * w - 2.0f, 0.0f), fRight = LTMIN((x1 + 1.0f) * w + 3.0f, 2.0f * w);
	const float fTop = LTMAX((1.0f - y1) * h - 2.0f, 0.0f), fBottom = LTMIN((1.0f - y0) * h + 3.0f, 2.0f * h);
	if (fLeft >= fRight || fTop >= fBottom)
		return false;
	Area.right	= View.X + (LONG)fRight;
	Area.bottom	= View.Y + (LONG)fBottom;
	Area.left	= View.X + (LONG)fLeft;
	Area.top	= View.Y + (LONG)fTop;
	return Area.left < Area.right && Area.top < Area.bottom;
}

void CModelShadowShader::SetScreenArea(const RECT& Area)
{
	m_Area = Area;
	nolf2_r_region(&m_Area);
	m_fX0 = m_fY0 = 1e9f;
	m_fX1 = m_fY1 = -1e9f;
	D3DVIEWPORT8 View;
	PD3DDEVICE->GetViewport(&View);
	const float fWide = 2.0f / View.Width, fHigh = 2.0f / View.Height;
	m_aAreaAt[0] = (Area.left - (LONG)View.X) * fWide - 1.0f;
	m_aAreaAt[1] = 1.0f - (Area.bottom - (LONG)View.Y) * fHigh;
	m_aAreaAt[2] = (Area.right - (LONG)View.X) * fWide - 1.0f;
	m_aAreaAt[3] = 1.0f - (Area.top - (LONG)View.Y) * fHigh;

	D3DXMATRIX mView, mProj;
	PD3DDEVICE->GetTransform(D3DTS_VIEW, &mView);
	PD3DDEVICE->GetTransform(D3DTS_PROJECTION, &mProj);
	const D3DXMATRIX mClip = mView * mProj;
	const float (&a)[4][4] = m_aCull;
	const float fHalfTexel = 0.5f / m_nFadeTextureX;
	for (int k = 0; k < 4; ++k)
	{
		for (int n = 0; n < 4; ++n)
			m_aClip[n][k] = mClip.m[k][n];
		m_aSides[0][k] = a[0][k];
		m_aSides[1][k] = a[2][k] - a[0][k];
		m_aSides[2][k] = a[1][k];
		m_aSides[3][k] = a[2][k] - a[1][k];
		m_aSides[4][k] = a[3][k] - (k == 3 ? fHalfTexel : 0.0f);
		m_aSides[5][k] = (k == 3 ? 1.0f - fHalfTexel : 0.0f) - a[3][k];
		m_aSides[6][k] = m_aClip[2][k];
		m_aSides[7][k] = m_aClip[3][k] + m_aClip[0][k];
		m_aSides[8][k] = m_aClip[3][k] - m_aClip[0][k];
		m_aSides[9][k] = m_aClip[3][k] + m_aClip[1][k];
		m_aSides[10][k] = m_aClip[3][k] - m_aClip[1][k];
	}
	// (a unit more around the shadow, as in ChangesNothing)
	for (int n = 0; n < 6; ++n)
		m_aSides[n][3] += LTVector(m_aSides[n][0], m_aSides[n][1], m_aSides[n][2]).Mag();
}

bool CModelShadowShader::GatherShown(const uint16* pIndices, const SRBVertex* pVertices, const LTVector* pBoxes, uint32 nIndices, int32 nOffset,
									 uint32 nStartVert, uint32 nVerts, Nolf2Gather& Gather)
{
	if (!m_bCanCull)
		return false;
	const bool bBackFaces = !g_CV_ModelShadow_Proj_BackFaceCull.m_Val;
	uint32 nKept = 0;
	// By boxes of 16 triangles: most lie past one of the sides
	for (const uint16* pAll = pIndices + nIndices; pIndices < pAll; pBoxes += 2)
	{
		const uint16* pEnd = LTMIN(pIndices + 16 * 3, pAll);
		const LTVector &vAt = pBoxes[0], &vHalf = pBoxes[1];
		uint32 nCross = 0;	// the sides that the box is not wholly inside of
		bool bNone = false;
		for (int n = 0; n < 11 && !bNone; ++n)
		{
			const float* s = m_aSides[n];
			const float fAt = s[0] * vAt.x + s[1] * vAt.y + s[2] * vAt.z + s[3];
			const float fReach = fabsf(s[0]) * vHalf.x + fabsf(s[1]) * vHalf.y + fabsf(s[2]) * vHalf.z;
			bNone = fAt + fReach < 0.0f;
			if (fAt - fReach <= 1e-3f * fReach)
				nCross |= 1 << n;
		}
		if (bNone)
		{
			pIndices = pEnd;
			continue;
		}
		int nSmall = -1;	// whether the box is small on the screen: not known yet
		for (; pIndices < pEnd; pIndices += 3)
		{
			// (three triangles on: the vertices are seldom in the cache)
			if (pAll - pIndices >= 12)
			{
				__builtin_prefetch(&pVertices[pIndices[9]].m_vPos);
				__builtin_prefetch(&pVertices[pIndices[10]].m_vPos);
				__builtin_prefetch(&pVertices[pIndices[11]].m_vPos);
			}
			const LTVector* v[3] = { &pVertices[pIndices[0]].m_vPos, &pVertices[pIndices[1]].m_vPos, &pVertices[pIndices[2]].m_vPos };
			// Wholly past one of the sides: most are
			uint32 nCut = 0;
			bool bOut = false;
			for (int n = 0; n < 11 && !bOut; ++n)
			{
				if (!(nCross >> n & 1))
					continue;
				const float* s = m_aSides[n];
				const bool b0 = s[0] * v[0]->x + s[1] * v[0]->y + s[2] * v[0]->z + s[3] < 0.0f;
				const bool b1 = s[0] * v[1]->x + s[1] * v[1]->y + s[2] * v[1]->z + s[3] < 0.0f;
				const bool b2 = s[0] * v[2]->x + s[1] * v[2]->y + s[2] * v[2]->z + s[3] < 0.0f;
				bOut = b0 && b1 && b2;
				if (b0 || b1 || b2)
					nCut |= 1 << n;
			}
			if (bOut)
				continue;
			if (!bBackFaces)
			{
				// What RenderSection leaves out
				const LTVector vNormal = (*v[2] - *v[0]).Cross(*v[1] - *v[0]);
				if (fabsf(vNormal.Dot(m_vTransBSphereCenter - *v[0])) > m_fBSphereRad * vNormal.Mag() || m_ProjectorPlane.Normal().Dot(vNormal) > 0.01f)
					continue;
			}
			// Cutting the triangle only tells how much of the screen to draw on. For
			// a box that is small there, the box tells it well enough: past the
			// shadow's sides the GPU multiplies by one
			if (nSmall < 0)
			{
				nSmall = 0;
				float aAt[4], aHalf[4];
				for (int n = 0; n < 4; ++n)
				{
					aAt[n] = m_aClip[n][0] * vAt.x + m_aClip[n][1] * vAt.y + m_aClip[n][2] * vAt.z + m_aClip[n][3];
					aHalf[n] = fabsf(m_aClip[n][0]) * vHalf.x + fabsf(m_aClip[n][1]) * vHalf.y + fabsf(m_aClip[n][2]) * vHalf.z;
				}
				const float w0 = aAt[3] - aHalf[3], w1 = aAt[3] + aHalf[3];
				if (w0 > 1e-3f * w1)
				{
					const float d0 = 1.0f / w0, d1 = 1.0f / w1;
					float x0 = aAt[0] - aHalf[0], x1 = aAt[0] + aHalf[0], y0 = aAt[1] - aHalf[1], y1 = aAt[1] + aHalf[1];
					x0 = LTMAX(x0 * (x0 < 0.0f ? d0 : d1), m_aAreaAt[0]);
					y0 = LTMAX(y0 * (y0 < 0.0f ? d0 : d1), m_aAreaAt[1]);
					x1 = LTMIN(x1 * (x1 > 0.0f ? d0 : d1), m_aAreaAt[2]);
					y1 = LTMIN(y1 * (y1 > 0.0f ? d0 : d1), m_aAreaAt[3]);
					// (off the shadow's area altogether: the cutting sees to it)
					if (x0 < x1 && y0 < y1 && (x1 - x0) * (y1 - y0) <= 0.08f)
					{
						nSmall = 1;
						m_fX0 = LTMIN(m_fX0, x0);
						m_fX1 = LTMAX(m_fX1, x1);
						m_fY0 = LTMIN(m_fY0, y0);
						m_fY1 = LTMAX(m_fY1, y1);
					}
				}
			}
			if (nSmall)
			{
				Gather.Add(pIndices, 3, nOffset, nStartVert, nVerts);
				++nKept;
				continue;
			}
			// The part inside
			LTVector aPoly[2][16];
			int nPoints = 3, nAt = 0;
			for (int k = 0; k < 3; ++k)
				aPoly[0][k] = *v[k];
			for (int n = 0; n < 11 && nPoints; ++n)
			{
				if (!(nCut >> n & 1))
					continue;
				const float* s = m_aSides[n];
				const LTVector* p = aPoly[nAt];
				LTVector* q = aPoly[nAt ^= 1];
				int nOut = 0;
				float fLast = s[0] * p[nPoints - 1].x + s[1] * p[nPoints - 1].y + s[2] * p[nPoints - 1].z + s[3];
				for (int k = 0; k < nPoints; ++k)
				{
					const float f = s[0] * p[k].x + s[1] * p[k].y + s[2] * p[k].z + s[3];
					const LTVector& vLast = p[k ? k - 1 : nPoints - 1];
					if ((f < 0.0f) != (fLast < 0.0f))
						q[nOut++] = vLast + (p[k] - vLast) * (fLast / (fLast - f));
					if (f >= 0.0f)
						q[nOut++] = p[k];
					fLast = f;
				}
				nPoints = nOut;
			}
			if (!nPoints)
				continue;
			for (int k = 0; k < nPoints; ++k)
			{
				const LTVector& p = aPoly[nAt][k];
				float c[4];
				for (int n = 0; n < 4; ++n)
					c[n] = m_aClip[n][0] * p.x + m_aClip[n][1] * p.y + m_aClip[n][2] * p.z + m_aClip[n][3];
				const float w = LTMAX(c[3], 1e-4f);
				m_fX0 = LTMIN(m_fX0, c[0] / w);
				m_fX1 = LTMAX(m_fX1, c[0] / w);
				m_fY0 = LTMIN(m_fY0, c[1] / w);
				m_fY1 = LTMAX(m_fY1, c[1] / w);
			}
			Gather.Add(pIndices, 3, nOffset, nStartVert, nVerts);
			++nKept;
		}
	}
	IncFrameStat(eFS_ModelShadowTriangles, nKept);
	return true;
}

void CModelShadowShader::DrawShown(Nolf2Gather& Gather)
{
	if (Gather.Empty())
		return;
	// Two pixels more on each side, for rounding
	D3DVIEWPORT8 View;
	PD3DDEVICE->GetViewport(&View);
	const float w = View.Width * 0.5f, h = View.Height * 0.5f;
	RECT r;
	r.left		= LTMAX(m_Area.left, (LONG)View.X + (LONG)LTMAX((m_fX0 + 1.0f) * w - 2.0f, 0.0f));
	r.top		= LTMAX(m_Area.top, (LONG)View.Y + (LONG)LTMAX((1.0f - m_fY1) * h - 2.0f, 0.0f));
	r.right		= LTMIN(m_Area.right, (LONG)View.X + (LONG)LTMIN((m_fX1 + 1.0f) * w + 3.0f, 2.0f * w));
	r.bottom	= LTMIN(m_Area.bottom, (LONG)View.Y + (LONG)LTMIN((1.0f - m_fY0) * h + 3.0f, 2.0f * h));
	m_fX0 = m_fY0 = 1e9f;
	m_fX1 = m_fY1 = -1e9f;
	if (r.left < r.right && r.top < r.bottom)
	{
		nolf2_r_region(&r);
		Gather.Draw(PD3DDEVICE->GetDevice());
		nolf2_r_region(&m_Area);
	}
	else
		Gather.Clear();
}

bool CModelShadowShader::CanGather() const
{
	return !g_CV_ModelShadow_Proj_BackFaceCull.m_Val;
}
#endif
//determines if this device supports perspective shadows
bool CModelShadowShader::CanSupportPerspective()
{
	//see if we have already validated
	if(m_bValidatedPerspective)
	{
		return !m_bFailedValidation;
	}

	//alright, we haven't tested, so just say that we can
	return true;
}

//sets up all render states
bool CModelShadowShader::SetRenderStates()
{
	//save the appropriate states
	PD3DDEVICE->GetRenderState(D3DRS_FOGENABLE, &m_nSBFogEnable);

	//setup our blend to modulate with the frame buffer
	PD3DDEVICE->SetRenderState(D3DRS_ALPHABLENDENABLE,  TRUE);
	PD3DDEVICE->SetRenderState(D3DRS_SRCBLEND,			D3DBLEND_ZERO);
	PD3DDEVICE->SetRenderState(D3DRS_DESTBLEND,			D3DBLEND_SRCCOLOR);

	PD3DDEVICE->SetRenderState(D3DRS_ZENABLE,			D3DZB_TRUE);
	PD3DDEVICE->SetRenderState(D3DRS_ZWRITEENABLE,		FALSE);
	PD3DDEVICE->SetRenderState(D3DRS_ZFUNC,				D3DCMP_EQUAL);

	PD3DDEVICE->SetRenderState(D3DRS_LIGHTING,			FALSE);
	PD3DDEVICE->SetRenderState(D3DRS_FOGENABLE,			FALSE);
	PD3DDEVICE->SetRenderState(D3DRS_CULLMODE,			D3DCULL_CCW);
	
	//-----------------------------
	// Texture stage 0
	//-----------------------------

	//setup the texture so that it will clamp UV coordinates on our shadow texture
	PD3DDEVICE->SetTextureStageState(0, D3DTSS_ADDRESSU, D3DTADDRESS_CLAMP);
	PD3DDEVICE->SetTextureStageState(0, D3DTSS_ADDRESSV, D3DTADDRESS_CLAMP);

	//setup our input parameters for the texture coordinates
	if(m_bPerspective)
	{
		PD3DDEVICE->SetTextureStageState(0, D3DTSS_TEXTURETRANSFORMFLAGS, D3DTTFF_COUNT3 | D3DTTFF_PROJECTED);
	}
	else
	{
		PD3DDEVICE->SetTextureStageState(0, D3DTSS_TEXTURETRANSFORMFLAGS, D3DTTFF_COUNT2);
	}

	PD3DDEVICE->SetTextureStageState(0, D3DTSS_TEXCOORDINDEX, D3DTSS_TCI_CAMERASPACEPOSITION | 0); 

	//setup our texture transform
	PD3DDEVICE->SetTransform(D3DTS_TEXTURE0, &m_mWorldToProjector);

	//setup our base shadow texture
	d3d_SetTextureDirect(m_pShadowTexture, 0);

	//-----------------------------
	// Texture stage 1
	//-----------------------------

	//setup the texture so that it will clamp UV coordinates on our shadow texture
	PD3DDEVICE->SetTextureStageState(1, D3DTSS_ADDRESSU, D3DTADDRESS_CLAMP);
	PD3DDEVICE->SetTextureStageState(1, D3DTSS_ADDRESSV, D3DTADDRESS_CLAMP);

	//setup our input parameters for the texture coordinates
	PD3DDEVICE->SetTextureStageState(1, D3DTSS_TEXTURETRANSFORMFLAGS, D3DTTFF_COUNT2);
	PD3DDEVICE->SetTextureStageState(1, D3DTSS_TEXCOORDINDEX, D3DTSS_TCI_CAMERASPACEPOSITION | 1); 

	//setup our texture transform
	PD3DDEVICE->SetTransform(D3DTS_TEXTURE1, &m_mFadeTex);

	//setup our base shadow texture
	d3d_SetTextureDirect(m_pFadeTexture, 1);


	//--------------------
	// Texture pipe
	//--------------------
	
	//for this we just want to basically pick texture 1 modulated with the diffuse, non PMA
	PD3DDEVICE->SetTextureStageState(0, D3DTSS_COLORARG1, D3DTA_TEXTURE);
	PD3DDEVICE->SetTextureStageState(0, D3DTSS_COLORARG2, D3DTA_DIFFUSE);
	PD3DDEVICE->SetTextureStageState(0, D3DTSS_COLOROP, D3DTOP_SELECTARG1);


	PD3DDEVICE->SetTextureStageState(0, D3DTSS_ALPHAARG1, D3DTA_TEXTURE);
	PD3DDEVICE->SetTextureStageState(0, D3DTSS_ALPHAARG2, D3DTA_DIFFUSE);
	PD3DDEVICE->SetTextureStageState(0, D3DTSS_ALPHAOP, D3DTOP_MODULATE);

	if(g_CV_ModelShadow_Proj_Fade.m_Val)
	{
		//for this we just want to add the colors together
		PD3DDEVICE->SetTextureStageState(1, D3DTSS_COLORARG1, D3DTA_CURRENT);
		PD3DDEVICE->SetTextureStageState(1, D3DTSS_COLORARG2, D3DTA_TEXTURE);
		PD3DDEVICE->SetTextureStageState(1, D3DTSS_COLOROP, D3DTOP_ADD);


		PD3DDEVICE->SetTextureStageState(1, D3DTSS_ALPHAARG1, D3DTA_CURRENT);
		PD3DDEVICE->SetTextureStageState(1, D3DTSS_ALPHAARG2, D3DTA_TEXTURE);
		PD3DDEVICE->SetTextureStageState(1, D3DTSS_ALPHAOP, D3DTOP_SELECTARG1);

		//end of the line
		PD3DDEVICE->SetTextureStageState(2, D3DTSS_COLOROP, D3DTOP_DISABLE);
		PD3DDEVICE->SetTextureStageState(2, D3DTSS_ALPHAOP, D3DTOP_DISABLE);
	}
	else
	{
		//end of the line
		PD3DDEVICE->SetTextureStageState(1, D3DTSS_COLOROP, D3DTOP_DISABLE);
		PD3DDEVICE->SetTextureStageState(1, D3DTSS_ALPHAOP, D3DTOP_DISABLE);
	}


#ifdef ALPHATEST_SHADOWS
	//setup the alpha ref to reject anything that isn't in the shadow, thus helping fillrate
	PD3DDEVICE->SetRenderState(D3DRS_ALPHAREF,			0);
	PD3DDEVICE->SetRenderState(D3DRS_ALPHATESTENABLE,	TRUE);
	PD3DDEVICE->SetRenderState(D3DRS_ALPHAFUNC,			D3DCMP_NOTEQUAL);
#endif

	//we now need to handle validation of the device, since the GeForce 1 & 2 don't properly
	//handle the projected flag on the first texture transformation. So see if we can validate this,
	//if so, great, we can continue using perspective, otherwise use ortho
	if(m_bPerspective && !m_bValidatedPerspective)
	{
		DWORD nPasses;
		if(FAILED(PD3DDEVICE->ValidateDevice(&nPasses)))
		{
			m_bFailedValidation = true;
			m_bValidatedPerspective = true;
	
			//since our values will be incorrect anyway, don't render
			return false;
		}

		m_bFailedValidation = false;
		m_bValidatedPerspective = true;
	}

	return true;
}

//restores the render states that were modified
bool CModelShadowShader::RestoreRenderStates()
{

#ifdef ALPHATEST_SHADOWS
	PD3DDEVICE->SetRenderState(D3DRS_ALPHABLENDENABLE,  FALSE);
	PD3DDEVICE->SetRenderState(D3DRS_ALPHAREF,			ALPHAREF_NONE);
	PD3DDEVICE->SetRenderState(D3DRS_ALPHAFUNC,			D3DCMP_GREATEREQUAL);
#endif

	PD3DDEVICE->SetRenderState(D3DRS_CULLMODE,			D3DCULL_NONE);
	PD3DDEVICE->SetRenderState(D3DRS_ZENABLE,			D3DZB_TRUE);
	PD3DDEVICE->SetRenderState(D3DRS_ZWRITEENABLE,		TRUE);
	PD3DDEVICE->SetRenderState(D3DRS_ZFUNC,				D3DCMP_LESSEQUAL);
	PD3DDEVICE->SetRenderState(D3DRS_FOGENABLE,			m_nSBFogEnable);

	//restore the texture wrapping
	PD3DDEVICE->SetTextureStageState(0, D3DTSS_ADDRESSU, D3DTADDRESS_WRAP);
	PD3DDEVICE->SetTextureStageState(0, D3DTSS_ADDRESSV, D3DTADDRESS_WRAP);
	PD3DDEVICE->SetTextureStageState(1, D3DTSS_ADDRESSU, D3DTADDRESS_WRAP);
	PD3DDEVICE->SetTextureStageState(1, D3DTSS_ADDRESSV, D3DTADDRESS_WRAP);

	//turn off the texture transformation
	PD3DDEVICE->SetTextureStageState(0, D3DTSS_TEXTURETRANSFORMFLAGS,  D3DTTFF_DISABLE);
	PD3DDEVICE->SetTextureStageState(0, D3DTSS_TEXCOORDINDEX, D3DTSS_TCI_PASSTHRU | 0); 
	PD3DDEVICE->SetTextureStageState(1, D3DTSS_TEXTURETRANSFORMFLAGS,  D3DTTFF_DISABLE);
	PD3DDEVICE->SetTextureStageState(1, D3DTSS_TEXCOORDINDEX, D3DTSS_TCI_PASSTHRU | 1); 

	//turn off Z biasing
//	PD3DDEVICE->SetRenderState(D3DRS_SLOPESCALEDEPTHBIAS, F2DW(0.0f));
//	PD3DDEVICE->SetRenderState(D3DRS_DEPTHBIAS, F2DW(0.0f));
	PD3DDEVICE->SetRenderState(D3DRS_ZBIAS, 0);	// RETAIL: as Contract J.A.C.K.'s

	//clear out the textures
	d3d_DisableTexture(0);
	d3d_DisableTexture(1);

	return true;
}

//determines the Z bias given the specified shader
uint32 CModelShadowShader::GetZBias(ERenderShader eShaderID) const
{
	switch(eShaderID)
	{
	case eShader_Lightmap_Texture:
	case eShader_Lightmap_Texture_Detail:
	case eShader_Lightmap_Texture_EnvMap:
	case eShader_Lightmap_Texture_EnvBumpMap:
	case eShader_Lightmap_DualTexture:
		return 1;
		break;
	default:
		//by default assume it is not alpha blended
		return 0;
		break;
	}
}

//determines if the specified shader should be excluded from being shadowed
bool CModelShadowShader::IsExcluded(ERenderShader eShaderID) const
{
	switch(eShaderID)
	{
	case eShader_Invalid:
	case eShader_Lightmap:
		return true;
		break;
	
	default:
		//by default assume it is not alpha blended
		return false;
		break;
	}

	return false;
}

//called to set up the shadow information
void CModelShadowShader::SetShadowInfo(	const ViewParams& Params,			//the view params for rendering
									    IDirect3DBaseTexture8* pTexture,	//the texture for the shadow
										const ShadowLightInfo* pInfo,		//info for the projection
										float fTexScaleX, float fTexScaleY,	//scale of the texture to the area
										bool bPerspective,					//ortho or perspective
										float fProjDist,					//the maximum distance that this shadow can project
										float fFadeOffset
									)
{
	//check the params
	assert(pTexture);
	assert(pInfo);

	//copy over our information
	m_vProjectorPos		= pInfo->m_vLightOrigin;
	m_pShadowTexture	= pTexture;
	m_fProjDist			= fProjDist;
	m_bPerspective		= bPerspective;

	//now copy over and adjust the plane
	m_ProjectorPlane	= pInfo->m_ProjectionPlane;

	// Setup the texture coordinate transform.  We get the tcoords by projecting
	// onto the plane, subtracting pInfo->m_vWindowTopLeft, and doing a dot 
	// product with the orientation vectors.

	//find our vectors in camera space since that is where the vertex positions will be located
	LTVector vCamUL			= Params.m_mView * pInfo->m_vWindowTopLeft;

	LTVector vCamRight;
	LTVector vCamUp;
	LTVector vCamForward;
	Params.m_mView.Apply3x3(pInfo->m_Vecs[0], vCamRight);
	Params.m_mView.Apply3x3(pInfo->m_Vecs[1], vCamUp);

	vCamForward = vCamUp.Cross(vCamRight);

	//create our matrix that will find the dot product along each axis
	LTVector vCamLightOrg	= Params.m_mView * pInfo->m_vLightOrigin;

	//the distance to the near clip plane
	float fNearClip = (pInfo->m_vProjectionCenter - pInfo->m_vLightOrigin).Mag();
	float fFarClip  = (fNearClip + m_fProjDist);

	//create our matrix that will scale the dot products to the appropriate UV coordinates
	float fSizeX = pInfo->m_fSizeX;
	float fSizeY = pInfo->m_fSizeY;

	//the position of the far upper right corner
	LTVector vFarURCorner;

	//build our final transformation matrix, along with the far upper left point (used for culling)
	if (m_bPerspective) 
	{
		D3DXMATRIX mDot(	vCamRight.x,					vCamUp.x,				vCamForward.x, 0.0f,
							vCamRight.y,					vCamUp.y,				vCamForward.y, 0.0f,
							vCamRight.z,					vCamUp.z,				vCamForward.z, 0.0f, 
							-vCamRight.Dot(vCamLightOrg),	-vCamUp.Dot(vCamLightOrg), -vCamForward.Dot(vCamLightOrg), 1.0f
						);


		D3DXMATRIX mProj(	fNearClip / fSizeX,		0.0f,					0.0f,		0.0f,
							0.0f,					-fNearClip / fSizeY,	0.0f,		0.0f,
							0.5f,					0.5f,					1.0f,		0.0f,
							0.0f,					0.0f,					0.0f,		1.0f
						);

		m_mWorldToProjector = mDot * mProj;
		
		//now we need to calculate the far upper right corner

		//find the near UR corner
		LTVector vNearCenter = m_ProjectorPlane.Normal() * m_ProjectorPlane.Dist();
		LTVector vNearURCorner = vNearCenter + pInfo->m_Vecs[0] * (fSizeX * 0.5f) + pInfo->m_Vecs[1] * (fSizeY * 0.5f);

		//now find the normalized direction vector to the corner
		LTVector vToCorner = vNearURCorner - pInfo->m_vLightOrigin;
		vToCorner.Normalize();

		//now find the rate of change with respect to the forward direction
		float fScale = vToCorner.Dot(m_ProjectorPlane.Normal());

		//now advance the corner along the appropriate length
		float fDist = (vNearCenter - pInfo->m_vLightOrigin).Mag() + m_fProjDist;

		vFarURCorner = vToCorner * fDist / fScale;
	}
	else
	{
		D3DXMATRIX mDot(	vCamRight.x,					vCamUp.x,				vCamForward.x, 0.0f,
							vCamRight.y,					vCamUp.y,				vCamForward.y, 0.0f,
							vCamRight.z,					vCamUp.z,				vCamForward.z, 0.0f, 
							-vCamRight.Dot(vCamUL),			-vCamUp.Dot(vCamUL),	-vCamForward.Dot(vCamLightOrg), 1.0f
						);


		D3DXMATRIX mScale(	fTexScaleX / fSizeX,				0.0f,								0.0f, 0.0f,
							0.0f,								fTexScaleY / fSizeY,				0.0f, 0.0f,
							0.0f,								0.0f,								1.0f, 0.0f, 
							( 1.0f - fTexScaleX ) * 0.5f,		( 1.0f - fTexScaleY ) * 0.5f,		0.0f, 1.0f
						);

		// Our transform is to simply do a dot product on each plane axis, and then scale it accordingly
		m_mWorldToProjector = mDot * mScale;

		//figure out the far upper left point

		//first move it to the center of the far clip
		vFarURCorner = m_ProjectorPlane.Normal() * (m_ProjectorPlane.Dist() + m_fProjDist);

		//now offset it to the upper right
		vFarURCorner += pInfo->m_Vecs[0] * (fSizeX * 0.5f) + pInfo->m_Vecs[1] * (fSizeY * 0.5f);
	}
	
	//create a bounding sphere that encompasses the shadow area for quick culling
	m_vBSphereCenter	= m_vProjectorPos + m_ProjectorPlane.Normal() * 
							(m_ProjectorPlane.DistTo(m_vProjectorPos) + m_fProjDist * 0.5f);
	m_fBSphereRad		= (m_vBSphereCenter - vFarURCorner).Mag();	

	//our transformed bounding sphere center is just our standard center
	m_vTransBSphereCenter = m_vBSphereCenter;


	//now setup our fade matrix, which is a dot product with the distance from the shadow
	//plane so that at near it is 1/TexX, and at far it is 1
	LTVector vScaledNormal = vCamForward;
	vScaledNormal.Normalize();
	vScaledNormal /= (m_fProjDist + fFadeOffset);

	//find out what percentage of the texture needs to be moved back for the offset
	float fTexelFadeOffset = fFadeOffset / (m_fProjDist + fFadeOffset);

	//offset the distance by the size amount
	LTVector vPlanePos = Params.m_mView * (m_ProjectorPlane.Normal() * m_ProjectorPlane.Dist());
	float fOffset = -vScaledNormal.Dot(vPlanePos) + 1.0f / m_nFadeTextureX + fTexelFadeOffset;

	D3DXMATRIX mFade(	vScaledNormal.x,	vCamRight.x, 0.0f, 0.0f,
						vScaledNormal.y,	vCamRight.y, 0.0f, 0.0f,
						vScaledNormal.z,	vCamRight.z, 1.0f, 0.0f, 
						fOffset,			0.0f,		 0.0f, 1.0f
					);

	m_mFadeTex = mFade;
#ifdef NOLF2SRC_VITA
	// Vita: the two transforms take a point in camera space (a row vector);
	// put the view before them. The fade's u goes last
	const D3DXMATRIX* aFrom[4] = { &m_mWorldToProjector, &m_mWorldToProjector, &m_mWorldToProjector, &m_mFadeTex };
	const int aColumn[4] = { 0, 1, 2, 0 };
	for (int n = 0; n < 4; ++n)
	{
		const D3DXMATRIX& T = *aFrom[n];
		for (int k = 0; k < 4; ++k)
		{
			m_aCull[n][k] = k == 3 ? T.m[3][aColumn[n]] : 0.0f;
			for (int i = 0; i < 3; ++i)
				m_aCull[n][k] += Params.m_mView.m[i][k] * T.m[i][aColumn[n]];
		}
	}
	if (!m_bPerspective)	// two coordinates: nothing divides them
	{
		m_aCull[2][0] = m_aCull[2][1] = m_aCull[2][2] = 0.0f;
		m_aCull[2][3] = 1.0f;
	}
	// The side of the light where the shadow falls has q above zero
	const LTVector& c = pInfo->m_vProjectionCenter;
	if (m_aCull[2][0] * c.x + m_aCull[2][1] * c.y + m_aCull[2][2] * c.z + m_aCull[2][3] < 0.0f)
		for (int n = 0; n < 3; ++n)
			for (int k = 0; k < 4; ++k)
				m_aCull[n][k] = -m_aCull[n][k];
	// Behind the light, where q turns over, only the fade makes it white: it
	// must be at its white end already where the light is
	const LTVector& l = pInfo->m_vLightOrigin;
	const float fFadeAtLight = m_aCull[3][0] * l.x + m_aCull[3][1] * l.y + m_aCull[3][2] * l.z + m_aCull[3][3];
	m_bCanCull = g_CV_ModelShadow_Proj_Fade.m_Val != 0 && !g_CV_ModelShadow_Proj_TintFill.m_Val
		&& (!m_bPerspective || fFadeAtLight <= 0.5f / m_nFadeTextureX);
#endif

}

//called to bind any device specific data to this object
bool CModelShadowShader::Bind()
{
	if (m_bBound)
		return true;

	// Don't try to bind again, even if we fail
	m_bBound = true;

	// Create the index buffer
	HRESULT hr = PD3DDEVICE->CreateIndexBuffer(	k_nTempIBSize * sizeof(uint16), 
												D3DUSAGE_DYNAMIC | D3DUSAGE_WRITEONLY, D3DFMT_INDEX16, 
												D3DPOOL_DEFAULT, &m_pTempIB);

	//sanity check
	if (FAILED(hr))
	{
		dsi_ConsolePrint("Unable to create model shadow index buffer.");
		return false;
	}

	ASSERT(!m_pFadeTexture);
	m_nFadeTextureX = LTMAX(8, LTMIN(256, 128));
	hr = PD3DDEVICE->CreateTexture(m_nFadeTextureX, 1, 1, 0, D3DFMT_A8R8G8B8, D3DPOOL_MANAGED, &m_pFadeTexture);

	if (FAILED(hr))
	{
		dsi_ConsolePrint("Unable to create dynamic lighting Z texture.");
		Release();
		return false;
	}

	//now we need to actually fill in the fade texture
	D3DLOCKED_RECT sRect;

	m_pFadeTexture->LockRect(0, &sRect, 0, 0);

	ASSERT(SUCCEEDED(hr));
	ASSERT(sRect.pBits);
	ASSERT(sRect.Pitch);

	uint32* pCurTexel = (uint32*)sRect.pBits;

	//note that the first color MUST be white. This will cause the shadow not
	//to appear between the model and the light
	pCurTexel[0] = D3DRGBA(1.0f, 1.0f, 1.0f, 1.0f);
	for (uint32 nZLoop = 1; nZLoop < m_nFadeTextureX; ++nZLoop)
	{
		float fValue = (float)(nZLoop - 1) / (m_nFadeTextureX - 2);
		float fFinalValue = LTMAX(0.0f, fValue * 1.2f - 0.2f);
		pCurTexel[nZLoop] = D3DRGBA(fFinalValue, fFinalValue, fFinalValue, 1.0f);
	}
	m_pFadeTexture->UnlockRect(0);

	m_nTempIBIndex = 0;

	return true;
}

//called to free any device specific data to this object
bool CModelShadowShader::Release()
{
	if (!m_bBound)
		return true;

	//free our index buffer
	if (m_pTempIB)
	{
		m_pTempIB->Release();
		m_pTempIB = NULL;
	}

	if(m_pFadeTexture)
	{
		m_pFadeTexture->Release();
		m_pFadeTexture = NULL;
	}

	m_bBound = false;

	return true;
}
