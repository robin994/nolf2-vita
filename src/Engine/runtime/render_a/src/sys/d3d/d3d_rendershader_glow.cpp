#include "precompile.h"
#include "d3d_rendershader_glow.h"
#include "common_draw.h"
#include "d3d_texture.h"
#include "memstats_world.h"
#include "d3d_renderblock.h"
#include "texturescriptinstance.h"

//indicates that a new shader is being started
bool CRenderShader_Glow::BeginNewShader(uint32 nFVF, uint32 nVertSize, IDirect3DIndexBuffer8* pIB, IDirect3DVertexBuffer8* pVB)
{
	// Set up our call
	if (pIB)
		PD3DDEVICE->SetIndices(pIB, 0);
	PD3DDEVICE->SetVertexShader(nFVF);
	if (pVB)
		PD3DDEVICE->SetStreamSource(0, pVB, nVertSize);

	return true;
}

//draws a shader in just pitch black
void CRenderShader_Glow::DrawGlow(SharedTexture* pTexture, CTextureScriptInstance* pTexEffect, ETextureScriptChannel eChannel, uint32 nVertStart, uint32 nVertCount, uint32 nIndexStart, uint32 nTriCount)
{
	//setup our render states so that it will just be pitch black
	StateSet ss0(D3DRS_TEXTUREFACTOR, 0x00000000);

	StageStateSet tss00(0, D3DTSS_COLORARG1, D3DTA_TEXTURE);
	StageStateSet tss01(0, D3DTSS_COLORARG2, D3DTA_TFACTOR);
	StageStateSet tss02(0, D3DTSS_COLOROP, D3DTOP_BLENDTEXTUREALPHA);

	StageStateSet tss03(0, D3DTSS_ALPHAARG1, D3DTA_DIFFUSE);
	StageStateSet tss04(0, D3DTSS_ALPHAARG2, D3DTA_TEXTURE);
	StageStateSet tss05(0, D3DTSS_ALPHAOP, D3DTOP_MODULATE);

	StageStateSet tss10(1, D3DTSS_COLOROP, D3DTOP_DISABLE);
	StageStateSet tss11(1, D3DTSS_ALPHAOP, D3DTOP_DISABLE);

	//install the texture
	d3d_SetTexture(pTexture, 0, eFS_WorldBaseTexMemory);

	//setup the texture script if appropriate
	if(pTexEffect)
		pTexEffect->Install(1, eChannel);

	//now render away
	PD3DDEVICE->DrawIndexedPrimitive(	D3DPT_TRIANGLELIST, nVertStart, nVertCount,
										nIndexStart, nTriCount);

	//remove the texture script
	if(pTexEffect)
		pTexEffect->Uninstall(1, eChannel);

	//try to not leak
	d3d_DisableTexture(0);
}


//draws a shader in just pitch black
void CRenderShader_Glow::DrawBlack(uint32 nVertStart, uint32 nVertCount, uint32 nIndexStart, uint32 nTriCount)
{
	//setup our render states so that it will just be pitch black
	StateSet ss0(D3DRS_TEXTUREFACTOR, 0x00000000);

	StageStateSet tss00(0, D3DTSS_COLORARG1, D3DTA_TFACTOR);
	StageStateSet tss01(0, D3DTSS_COLOROP, D3DTOP_SELECTARG1);

	StageStateSet tss02(0, D3DTSS_ALPHAARG1, D3DTA_DIFFUSE);
	StageStateSet tss03(0, D3DTSS_ALPHAOP, D3DTOP_SELECTARG1);

	StageStateSet tss10(1, D3DTSS_COLOROP, D3DTOP_DISABLE);
	StageStateSet tss11(1, D3DTSS_ALPHAOP, D3DTOP_DISABLE);

	//now render away
	PD3DDEVICE->DrawIndexedPrimitive(	D3DPT_TRIANGLELIST, nVertStart, nVertCount,
										nIndexStart, nTriCount);
}

#ifdef NOLF2SRC_VITA
// Vita: the black sections of a world that wait to be drawn
struct SBlackQueue
{
	IDirect3DVertexBuffer8* pVB;
	uint32 nVertSize, nFVF;
	bool bAlphaTest;
	Nolf2Gather cGather;
};
static std::vector<SBlackQueue> g_aBlack;
static uint32 g_nBlack;		// those in use; the others keep their memory

Nolf2Gather& CRenderShader_Glow::QueueBlack(IDirect3DVertexBuffer8* pVB, uint32 nVertSize, uint32 nFVF, bool bAlphaTest)
{
	for (uint32 i = 0; i < g_nBlack; ++i)
		if (g_aBlack[i].pVB == pVB && g_aBlack[i].bAlphaTest == bAlphaTest)
			return g_aBlack[i].cGather;
	if (g_nBlack == g_aBlack.size())
		g_aBlack.push_back(SBlackQueue());
	SBlackQueue& cNew = g_aBlack[g_nBlack++];
	cNew.pVB = pVB;
	cNew.nVertSize = nVertSize;
	cNew.nFVF = nFVF;
	cNew.bAlphaTest = bAlphaTest;
	return cNew.cGather;
}

bool CRenderShader_Glow::FlushBlack()
{
	if (!g_nBlack)
		return false;

	//setup our render states so that it will just be pitch black
	StateSet ss0(D3DRS_TEXTUREFACTOR, 0x00000000);

	StageStateSet tss00(0, D3DTSS_COLORARG1, D3DTA_TFACTOR);
	StageStateSet tss01(0, D3DTSS_COLOROP, D3DTOP_SELECTARG1);

	StageStateSet tss02(0, D3DTSS_ALPHAARG1, D3DTA_DIFFUSE);
	StageStateSet tss03(0, D3DTSS_ALPHAOP, D3DTOP_SELECTARG1);

	StageStateSet tss10(1, D3DTSS_COLOROP, D3DTOP_DISABLE);
	StageStateSet tss11(1, D3DTSS_ALPHAOP, D3DTOP_DISABLE);

	for (uint32 i = 0; i < g_nBlack; ++i)
	{
		SBlackQueue& cBlack = g_aBlack[i];
		StateSet ssAlphaTest(D3DRS_ALPHATESTENABLE, cBlack.bAlphaTest);
		PD3DDEVICE->SetVertexShader(cBlack.nFVF);
		PD3DDEVICE->SetStreamSource(0, cBlack.pVB, cBlack.nVertSize);
		cBlack.cGather.Draw(PD3DDEVICE->GetDevice());
	}
	PD3DDEVICE->SetStreamSource(0, 0, 0);
	g_nBlack = 0;
	return true;
}
#endif
