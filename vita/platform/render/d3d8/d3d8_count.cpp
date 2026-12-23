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

#include <psp2/kernel/processmgr.h>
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
	// By the checksum of the state; the text is made only when one is new,
	// so counting costs little beside the renderer's own time
	struct Seen { std::string sKey; UINT nDraws; };
	typedef std::map<DWORD, Seen> SeenMap;
	SeenMap g_Shaders, g_Pipelines;
	DWORD g_nLastShader, g_nLastPipeline;
	uint64_t g_nTicks;	// inside nolf2_r_draw, microseconds
	FILE* g_pLog;

	void ListByCount(const char* pName, const SeenMap& Map)
	{
		std::vector<std::pair<UINT, std::string> > a;
		for (SeenMap::const_iterator it = Map.begin(); it != Map.end(); ++it)
			a.push_back(std::make_pair(it->second.nDraws, it->second.sKey));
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
	const uint64_t nStart = sceKernelGetProcessTimeWide();
	++g_Sum.nDraws;
	++g_nFrameDraws;
	g_Sum.nPrims += d.nPrims;
	g_Sum.nVerts += d.nVerts;
	if (d.pVerts)
	{
		++g_Sum.nUP;
		g_Sum.nUPBytes += d.nVerts * d.nStride + (d.pIndices ? nolf2_prim_verts(d.Type, d.nPrims) * 2 : 0);
	}
	const DWORD nShader = nolf2_shader_hash(pDevice), nPipeline = nolf2_pipeline_hash(pDevice);
	Seen &Sh = g_Shaders[nShader], &Pi = g_Pipelines[nPipeline];
	if (!Pi.nDraws++)
		Pi.sKey = nolf2_pipeline_key(pDevice);
	if (!Sh.nDraws++)
	{
		Sh.sKey = nolf2_shader_key(pDevice);
		fprintf(g_pLog, "%u new shader %u: %s | %s\n", g_nFrame, (unsigned)g_Shaders.size(), Sh.sKey.c_str(), Pi.sKey.c_str());
	}
	if (nShader != g_nLastShader || nPipeline != g_nLastPipeline)
	{
		++g_Sum.nBatches;
		g_nLastShader = nShader;
		g_nLastPipeline = nPipeline;
	}
	g_nTicks += sceKernelGetProcessTimeWide() - nStart;
}

void nolf2_r_clear(IDirect3DDevice8*, DWORD, const D3DRECT*, DWORD, D3DCOLOR, float, DWORD) { ++g_Sum.nClears; }
void nolf2_r_set_target(IDirect3DDevice8*) { ++g_Sum.nTargets; }
void nolf2_r_keep_depth(bool) {}
void nolf2_r_warm_target(IDirect3DTexture8*) {}
void nolf2_r_level(const char*) {}
void nolf2_r_textures() {}
void nolf2_r_region(const RECT*) {}
BYTE* nolf2_r_verts(UINT) { return NULL; }
void nolf2_r_verts_done(BYTE*) {}
void nolf2_r_gamma(const D3DGAMMARAMP*) {}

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
		" counting %.2f ms KB: up %.1f vb %.1f ib %.1f tex %.1f targets %.1f clears %.1f | memory KB: %u textures %u, surfaces %u, vb %u, ib %u\n",
		g_nFrame, g_Sum.nDraws * f, g_nMaxDraws, g_Sum.nUP * f, g_Sum.nBatches * f, g_Sum.nPrims * f, g_Sum.nVerts * f,
		g_nTicks * f / 1000, g_Sum.nUPBytes * f / 1024, g_Sum.nVBBytes * f / 1024, g_Sum.nIBBytes * f / 1024, g_Sum.nTexBytes * f / 1024,
		g_Sum.nTargets * f, g_Sum.nClears * f,
		m.nTextures, m.nTexBytes >> 10, m.nSurfBytes >> 10, m.nVBBytes >> 10, m.nIBBytes >> 10);
	memset(&g_Sum, 0, sizeof(g_Sum));
	g_nMaxDraws = 0;
	g_nTicks = 0;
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
