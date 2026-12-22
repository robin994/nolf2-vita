// ----------------------------------------------------------------------------
// d3d8_key.cpp: what tells one draw's shader and pipeline from another's: a
// text for the logs, and its checksum for the caches. Only the state that
// changes the shader's code is in the shader's key; values are uniforms.
// ----------------------------------------------------------------------------

#include "d3d8_backend.h"

#include <stdarg.h>
#include <stdio.h>

static void Add(std::string& s, const char* fmt, ...) __attribute__((format(printf, 2, 3)));
static void Add(std::string& s, const char* fmt, ...)
{
	char a[128];
	va_list ap;
	va_start(ap, fmt);
	vsnprintf(a, sizeof(a), fmt, ap);
	va_end(ap);
	s += a;
}

static bool UsesArg0(DWORD op) { return op == D3DTOP_MULTIPLYADD || op == D3DTOP_LERP; }

// What selects the shader: the state that changes its code, not its
// uniforms' values
std::string nolf2_shader_key(const IDirect3DDevice8* p)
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
std::string nolf2_pipeline_key(const IDirect3DDevice8* p)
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

static inline void Mix(DWORD& h, DWORD n) { h = (h ^ n) * 16777619u; h ^= h >> 15; }

// The checksums of what ShaderKey and PipelineKey write
DWORD nolf2_shader_hash(const IDirect3DDevice8* p)
{
	const Nolf2D3DState& s = p->m_State;
	const DWORD* rs = s.aRS;
	DWORD h = 2166136261u;
	Mix(h, s.nVertexShader);
	Mix(h, s.nPixelShader);
	if ((s.nVertexShader & D3DFVF_POSITION_MASK) != D3DFVF_XYZRHW)
	{
		if (rs[D3DRS_LIGHTING])
		{
			DWORD n = 1;
			for (UINT i = 0; i < NOLF2_D3D_LIGHTS; ++i)
				if (p->m_aLightOn[i])
					n += 1u << (8 * (p->m_aLights[i].Type & 3));
			Mix(h, n);
			Mix(h, rs[D3DRS_DIFFUSEMATERIALSOURCE] | rs[D3DRS_AMBIENTMATERIALSOURCE] << 2 | rs[D3DRS_SPECULARMATERIALSOURCE] << 4
				| rs[D3DRS_EMISSIVEMATERIALSOURCE] << 6 | (rs[D3DRS_COLORVERTEX] != 0) << 8 | (rs[D3DRS_NORMALIZENORMALS] != 0) << 9);
		}
		Mix(h, rs[D3DRS_VERTEXBLEND] ? rs[D3DRS_VERTEXBLEND] | (rs[D3DRS_INDEXEDVERTEXBLENDENABLE] != 0) << 9 : 0);
	}
	Mix(h, (rs[D3DRS_SPECULARENABLE] != 0) | (rs[D3DRS_ALPHATESTENABLE] ? rs[D3DRS_ALPHAFUNC] << 1 : 0)
		| (rs[D3DRS_FOGENABLE] ? 0x100 | rs[D3DRS_FOGTABLEMODE] << 9 | rs[D3DRS_FOGVERTEXMODE] << 12 | (rs[D3DRS_RANGEFOGENABLE] != 0) << 15 : 0));
	for (UINT i = 0; i < NOLF2_D3D_STAGES; ++i)
	{
		const DWORD* t = s.aTSS[i];
		if (!s.nPixelShader && t[D3DTSS_COLOROP] == D3DTOP_DISABLE)
			break;
		IDirect3DBaseTexture8* pTex = s.aTextures[i];
		if (s.nPixelShader && !pTex)
			continue;
		DWORD nTex = 0;
		if (pTex)
		{
			nTex = pTex->m_Type;
			if (nTex == D3DRTYPE_TEXTURE)
			{
				D3DFORMAT f = ((IDirect3DTexture8*)pTex)->m_aLevels[0]->m_Desc.Format;
				if (f == D3DFMT_V8U8 || f == D3DFMT_X8L8V8U8)
					nTex = 1;
			}
		}
		Mix(h, i | nTex << 4 | t[D3DTSS_TEXCOORDINDEX] << 8);
		Mix(h, t[D3DTSS_TEXTURETRANSFORMFLAGS]);
		if (!s.nPixelShader)
		{
			Mix(h, t[D3DTSS_COLOROP] | t[D3DTSS_COLORARG1] << 8 | t[D3DTSS_COLORARG2] << 16);
			Mix(h, t[D3DTSS_ALPHAOP] | t[D3DTSS_ALPHAARG1] << 8 | t[D3DTSS_ALPHAARG2] << 16 | t[D3DTSS_RESULTARG] << 24);
			if (UsesArg0(t[D3DTSS_COLOROP]))
				Mix(h, t[D3DTSS_COLORARG0]);
			if (UsesArg0(t[D3DTSS_ALPHAOP]))
				Mix(h, t[D3DTSS_ALPHAARG0] | 0x100);
		}
	}
	return h;
}

DWORD nolf2_pipeline_hash(const IDirect3DDevice8* p)
{
	const DWORD* rs = p->m_State.aRS;
	DWORD h = 2166136261u;
	Mix(h, rs[D3DRS_ALPHABLENDENABLE] ? rs[D3DRS_SRCBLEND] | rs[D3DRS_DESTBLEND] << 8 | rs[D3DRS_BLENDOP] << 16 : 0);
	Mix(h, rs[D3DRS_ZENABLE] ? rs[D3DRS_ZFUNC] | (rs[D3DRS_ZWRITEENABLE] != 0) << 8 | rs[D3DRS_ZBIAS] << 16 : 0);
	Mix(h, rs[D3DRS_STENCILENABLE] ? rs[D3DRS_STENCILFUNC] | rs[D3DRS_STENCILPASS] << 8 : 0);
	Mix(h, rs[D3DRS_CULLMODE] | rs[D3DRS_COLORWRITEENABLE] << 8 | rs[D3DRS_FILLMODE] << 16);
	return h;
}
