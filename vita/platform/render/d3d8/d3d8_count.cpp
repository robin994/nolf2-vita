// ----------------------------------------------------------------------------
// d3d8_count.cpp: the backend that draws nothing and counts what it is asked
// (NOLF2_RENDERER=count), to size the vitaGL one before writing it: draws,
// vertices and bytes a frame, and every distinct shader the fixed pipeline's
// state asks for (the list to compile ahead of play).
//
// d3d8.log in the data folder: a line when a shader is first seen, one every
// 120 frames with the means per frame and the resources' memory, and every
// 1200 frames the shaders by number of draws.
// ----------------------------------------------------------------------------

#include "d3d8_backend.h"

#include <algorithm>
#include <map>
#include <stdio.h>
#include <string>
#include <string.h>
#include <vector>

namespace
{
	struct Counts
	{
		UINT nDraws, nUP, nPrims, nVerts, nUPBytes, nTexBytes, nVBBytes, nIBBytes, nTargets, nClears, nBatches;
	};

	const UINT k_nReport = 120;
	Counts g_Sum;
	UINT g_nFrame, g_nMaxDraws, g_nFrameDraws;
	std::map<std::string, UINT> g_Shaders, g_Pipelines;
	std::string g_sLast;
	FILE* g_pLog;

	void Add(std::string& s, const char* fmt, ...) __attribute__((format(printf, 2, 3)));
	void Add(std::string& s, const char* fmt, ...)
	{
		char a[128];
		va_list ap;
		va_start(ap, fmt);
		vsnprintf(a, sizeof(a), fmt, ap);
		va_end(ap);
		s += a;
	}

	bool UsesArg0(DWORD op) { return op == D3DTOP_MULTIPLYADD || op == D3DTOP_LERP; }

	// What selects the shader: the state that changes its code, not its
	// uniforms' values
	std::string ShaderKey(const IDirect3DDevice8* p)
	{
		const Nolf2D3DState& s = p->m_State;
		std::string k;
		Add(k, "fvf=%lx", (unsigned long)s.nVertexShader);
		const bool bRHW = (s.nVertexShader & D3DFVF_POSITION_MASK) == D3DFVF_XYZRHW;
		if (!bRHW)
		{
			if (s.aRS[D3DRS_LIGHTING])
			{
				UINT n[4] = { 0, 0, 0, 0 };
				for (UINT i = 0; i < NOLF2_D3D_LIGHTS; ++i)
					if (p->m_aLightOn[i])
						++n[p->m_aLights[i].Type & 3];
				Add(k, " lit=p%us%ud%u,src%lu%lu%lu%lu%s%s", n[1], n[2], n[3],
					(unsigned long)s.aRS[D3DRS_DIFFUSEMATERIALSOURCE], (unsigned long)s.aRS[D3DRS_AMBIENTMATERIALSOURCE],
					(unsigned long)s.aRS[D3DRS_SPECULARMATERIALSOURCE], (unsigned long)s.aRS[D3DRS_EMISSIVEMATERIALSOURCE],
					s.aRS[D3DRS_COLORVERTEX] ? "" : ",nocv", s.aRS[D3DRS_NORMALIZENORMALS] ? ",norm" : "");
			}
			if (s.aRS[D3DRS_VERTEXBLEND])
				Add(k, " skin=%lu%s", (unsigned long)s.aRS[D3DRS_VERTEXBLEND], s.aRS[D3DRS_INDEXEDVERTEXBLENDENABLE] ? "i" : "");
		}
		if (s.aRS[D3DRS_SPECULARENABLE])
			k += " spec";
		if (s.aRS[D3DRS_FOGENABLE])
			Add(k, " fog=t%luv%lu%s", (unsigned long)s.aRS[D3DRS_FOGTABLEMODE], (unsigned long)s.aRS[D3DRS_FOGVERTEXMODE],
				s.aRS[D3DRS_RANGEFOGENABLE] ? "r" : "");
		if (s.aRS[D3DRS_ALPHATESTENABLE])
			Add(k, " at=%lu", (unsigned long)s.aRS[D3DRS_ALPHAFUNC]);
		if (s.nPixelShader)
			Add(k, " ps=%08lx", (unsigned long)s.nPixelShader);
		for (UINT i = 0; i < NOLF2_D3D_STAGES; ++i)
		{
			const DWORD* t = s.aTSS[i];
			if (!s.nPixelShader && t[D3DTSS_COLOROP] == D3DTOP_DISABLE)
				break;
			if (s.nPixelShader && !s.aTextures[i])
				continue;
			char cTex = '-';
			if (s.aTextures[i])
			{
				cTex = s.aTextures[i]->m_Type == D3DRTYPE_CUBETEXTURE ? 'c' : '2';
				if (cTex == '2')
				{
					D3DFORMAT f = ((IDirect3DTexture8*)s.aTextures[i])->m_aLevels[0]->m_Desc.Format;
					if (f == D3DFMT_V8U8 || f == D3DFMT_X8L8V8U8)
						cTex = 'b';
				}
			}
			Add(k, " %u:%c", i, cTex);
			if (!s.nPixelShader)
			{
				Add(k, ",c%lu(%lx,%lx", (unsigned long)t[D3DTSS_COLOROP], (unsigned long)t[D3DTSS_COLORARG1], (unsigned long)t[D3DTSS_COLORARG2]);
				if (UsesArg0(t[D3DTSS_COLOROP]))
					Add(k, ",%lx", (unsigned long)t[D3DTSS_COLORARG0]);
				Add(k, ")a%lu(%lx,%lx)", (unsigned long)t[D3DTSS_ALPHAOP], (unsigned long)t[D3DTSS_ALPHAARG1], (unsigned long)t[D3DTSS_ALPHAARG2]);
				if (t[D3DTSS_RESULTARG] != D3DTA_CURRENT)
					Add(k, "r%lx", (unsigned long)t[D3DTSS_RESULTARG]);
			}
			Add(k, "t%lx", (unsigned long)t[D3DTSS_TEXCOORDINDEX]);
			if (t[D3DTSS_TEXTURETRANSFORMFLAGS])
				Add(k, "m%lx", (unsigned long)t[D3DTSS_TEXTURETRANSFORMFLAGS]);
		}
		return k;
	}

	// The fixed state besides it: blending, depth, culling, stencil
	std::string PipelineKey(const IDirect3DDevice8* p)
	{
		const DWORD* rs = p->m_State.aRS;
		std::string k;
		if (rs[D3DRS_ALPHABLENDENABLE])
			Add(k, "blend=%lu,%lu op%lu ", (unsigned long)rs[D3DRS_SRCBLEND], (unsigned long)rs[D3DRS_DESTBLEND], (unsigned long)rs[D3DRS_BLENDOP]);
		if (rs[D3DRS_ZENABLE])
			Add(k, "z=%lu%s bias%lu ", (unsigned long)rs[D3DRS_ZFUNC], rs[D3DRS_ZWRITEENABLE] ? "w" : "", (unsigned long)rs[D3DRS_ZBIAS]);
		if (rs[D3DRS_STENCILENABLE])
			Add(k, "stencil=%lu,%lu ", (unsigned long)rs[D3DRS_STENCILFUNC], (unsigned long)rs[D3DRS_STENCILPASS]);
		Add(k, "cull%lu mask%lx fill%lu", (unsigned long)rs[D3DRS_CULLMODE], (unsigned long)rs[D3DRS_COLORWRITEENABLE], (unsigned long)rs[D3DRS_FILLMODE]);
		return k;
	}

	void ListByCount(const char* pName, const std::map<std::string, UINT>& Map)
	{
		std::vector<std::pair<UINT, std::string> > a;
		for (std::map<std::string, UINT>::const_iterator it = Map.begin(); it != Map.end(); ++it)
			a.push_back(std::make_pair(it->second, it->first));
		std::sort(a.rbegin(), a.rend());
		fprintf(g_pLog, "== %s: %u\n", pName, (unsigned)a.size());
		for (size_t i = 0; i < a.size(); ++i)
			fprintf(g_pLog, "%8u %s\n", a[i].first, a[i].second.c_str());
	}
}

bool nolf2_r_init(IDirect3DDevice8*)
{
	if (!g_pLog)
		g_pLog = fopen("d3d8.log", "w");
	nolf2_log("d3d8: counting backend, nothing is drawn");
	return g_pLog != NULL;
}

void nolf2_r_term() {}

void nolf2_r_draw(IDirect3DDevice8* pDevice, const Nolf2D3DDraw& d)
{
	++g_Sum.nDraws;
	++g_nFrameDraws;
	g_Sum.nPrims += d.nPrims;
	g_Sum.nVerts += d.nVerts;
	if (d.pVerts)
	{
		++g_Sum.nUP;
		g_Sum.nUPBytes += d.nVerts * d.nStride + (d.pIndices ? nolf2_prim_verts(d.Type, d.nPrims) * 2 : 0);
	}
	std::string k = ShaderKey(pDevice);
	std::string f = PipelineKey(pDevice);
	UINT& n = g_Shaders[k];
	if (!n++)
	{
		fprintf(g_pLog, "%u new shader %u: %s | %s\n", g_nFrame, (unsigned)g_Shaders.size(), k.c_str(), f.c_str());
		fflush(g_pLog);
	}
	++g_Pipelines[f];
	k += '|';
	k += f;
	if (k != g_sLast)
	{
		++g_Sum.nBatches;
		g_sLast.swap(k);
	}
}

void nolf2_r_clear(IDirect3DDevice8*, DWORD, const D3DRECT*, DWORD, D3DCOLOR, float, DWORD) { ++g_Sum.nClears; }
void nolf2_r_set_target(IDirect3DDevice8*) { ++g_Sum.nTargets; }

void nolf2_r_present(IDirect3DDevice8*)
{
	++g_nFrame;
	g_nMaxDraws = std::max(g_nMaxDraws, g_nFrameDraws);
	g_nFrameDraws = 0;
	if (g_nFrame % k_nReport)
		return;
	const float f = 1.0f / k_nReport;
	const Nolf2D3DMem& m = g_Nolf2D3DMem;
	fprintf(g_pLog, "%u per frame: draws %.0f (max %u, up %.0f, state changes %.0f) prims %.0f verts %.0f"
		" KB: up %.1f vb %.1f ib %.1f tex %.1f targets %.1f clears %.1f | memory KB: %u textures %u, surfaces %u, vb %u, ib %u\n",
		g_nFrame, g_Sum.nDraws * f, g_nMaxDraws, g_Sum.nUP * f, g_Sum.nBatches * f, g_Sum.nPrims * f, g_Sum.nVerts * f,
		g_Sum.nUPBytes * f / 1024, g_Sum.nVBBytes * f / 1024, g_Sum.nIBBytes * f / 1024, g_Sum.nTexBytes * f / 1024,
		g_Sum.nTargets * f, g_Sum.nClears * f,
		m.nTextures, m.nTexBytes >> 10, m.nSurfBytes >> 10, m.nVBBytes >> 10, m.nIBBytes >> 10);
	memset(&g_Sum, 0, sizeof(g_Sum));
	g_nMaxDraws = 0;
	if (g_nFrame % (k_nReport * 10) == 0)
	{
		ListByCount("shaders", g_Shaders);
		ListByCount("pipelines", g_Pipelines);
	}
	fflush(g_pLog);
}

void nolf2_r_locked(D3DRESOURCETYPE Type, UINT nBytes)
{
	(Type == D3DRTYPE_VERTEXBUFFER ? g_Sum.nVBBytes : Type == D3DRTYPE_INDEXBUFFER ? g_Sum.nIBBytes : g_Sum.nTexBytes) += nBytes;
}

void nolf2_r_free_texture(IDirect3DBaseTexture8*) {}
void nolf2_r_free_buffer(D3DRESOURCETYPE, DWORD) {}
