// ----------------------------------------------------------------------------
// d3d8_shader.cpp: Direct3D 8's fixed pipeline as Cg text, one vertex and one
// fragment shader for each shader key, with the state's values as constants.
//
// Conventions:
// - D3D multiplies row vectors; a matrix is sent as its columns, so each
//   component of the result is one dot product.
// - Clip z goes from D3D's 0..w to GL's -w..w, and D3D 8's pixel centres
//   (whole numbers) to GL's (halves), both in the matrix that ends in clip
//   space. Every unskinned shader transforms the position with that one
//   matrix, so passes drawn over each other get the same depth.
// - A colour is clamped to 0..1 after the lights and after each stage.
// - The fragment shader has colours in half floats, which hold every value of
//   a texture's or the screen's 8 bits; coordinates and what comes from them
//   stay whole floats. The GPU does four halves where it does two floats.
//
// - The game's three pixel shaders (all of them ps.1.x) are written here by
//   hand, known by the checksum of their tokens.
//
// What a key asks and this file does not do is named in sProblem: the
// backend logs it and draws in magenta.
// ----------------------------------------------------------------------------

#include "d3d8_shader.h"

#include <arm_neon.h>
#include <math.h>
#include <stdarg.h>
#include <stdio.h>
#include <string.h>

namespace
{
	void Add(std::string& s, const char* fmt, ...) __attribute__((format(printf, 2, 3)));
	void Add(std::string& s, const char* fmt, ...)
	{
		char a[512];
		va_list ap;
		va_start(ap, fmt);
		vsnprintf(a, sizeof(a), fmt, ap);
		va_end(ap);
		s += a;
	}

	void Problem(Nolf2Shader& S, const char* pWhat, DWORD n)
	{
		Add(S.sProblem, "%s%s %lx", S.sProblem.empty() ? "" : ", ", pWhat, (unsigned long)n);
	}

	float F(DWORD n) { float f; memcpy(&f, &n, sizeof(f)); return f; }

	// The arguments an operation reads: bit 0 ARG0, bit 1 ARG1, bit 2 ARG2
	UINT ArgsOf(DWORD op)
	{
		switch (op)
		{
		case D3DTOP_DISABLE: return 0;
		case D3DTOP_SELECTARG1: return 2;
		case D3DTOP_SELECTARG2: return 4;
		case D3DTOP_MULTIPLYADD: case D3DTOP_LERP: return 7;
		default: return 6;
		}
	}

	// The operations that read a colour's alpha by themselves
	int BlendSource(DWORD op)
	{
		switch (op)
		{
		case D3DTOP_BLENDDIFFUSEALPHA: return D3DTA_DIFFUSE;
		case D3DTOP_BLENDTEXTUREALPHA: case D3DTOP_BLENDTEXTUREALPHAPM: return D3DTA_TEXTURE;
		case D3DTOP_BLENDFACTORALPHA: return D3DTA_TFACTOR;
		case D3DTOP_BLENDCURRENTALPHA: return D3DTA_CURRENT;
		default: return -1;
		}
	}

	std::string Source(DWORD a, UINT nStage)
	{
		char t[8];
		switch (a & D3DTA_SELECTMASK)
		{
		case D3DTA_DIFFUSE: return "d0";
		case D3DTA_CURRENT: return nStage ? "cur" : "d0";
		case D3DTA_TEXTURE: snprintf(t, sizeof(t), "t%u", nStage); return t;
		case D3DTA_TFACTOR: return "k0";
		case D3DTA_SPECULAR: return "d1";
		default: return "tmp";
		}
	}

	std::string Arg(DWORD a, UINT nStage, bool bAlpha)
	{
		std::string s = Source(a, nStage) + (bAlpha ? ".a" : (a & D3DTA_ALPHAREPLICATE) ? ".aaa" : ".rgb");
		return (a & D3DTA_COMPLEMENT) ? "(1.0 - " + s + ")" : s;
	}

	// One operation's text; v is a scalar for alpha, three components else
	std::string Op(Nolf2Shader& S, DWORD op, const DWORD* t, UINT nStage, bool bAlpha)
	{
		const std::string a1 = Arg(t[bAlpha ? D3DTSS_ALPHAARG1 : D3DTSS_COLORARG1], nStage, bAlpha);
		const std::string a2 = Arg(t[bAlpha ? D3DTSS_ALPHAARG2 : D3DTSS_COLORARG2], nStage, bAlpha);
		const std::string a0 = Arg(t[bAlpha ? D3DTSS_ALPHAARG0 : D3DTSS_COLORARG0], nStage, bAlpha);
		const std::string w1 = Arg(t[D3DTSS_COLORARG1] & ~(DWORD)D3DTA_ALPHAREPLICATE, nStage, true);
		const int nBlend = BlendSource(op);
		if (nBlend >= 0)
		{
			const std::string f = Source(nBlend, nStage) + ".a";
			return op == D3DTOP_BLENDTEXTUREALPHAPM ? a1 + " + " + a2 + " * (1.0 - " + f + ")"
				: "lerp(" + a2 + ", " + a1 + ", " + f + ")";
		}
		switch (op)
		{
		case D3DTOP_SELECTARG1: return a1;
		case D3DTOP_SELECTARG2: return a2;
		case D3DTOP_MODULATE: return a1 + " * " + a2;
		case D3DTOP_MODULATE2X: return a1 + " * " + a2 + " * 2.0";
		case D3DTOP_MODULATE4X: return a1 + " * " + a2 + " * 4.0";
		case D3DTOP_ADD: return a1 + " + " + a2;
		case D3DTOP_ADDSIGNED: return a1 + " + " + a2 + " - 0.5";
		case D3DTOP_ADDSIGNED2X: return "(" + a1 + " + " + a2 + " - 0.5) * 2.0";
		case D3DTOP_SUBTRACT: return a1 + " - " + a2;
		case D3DTOP_ADDSMOOTH: return a1 + " + " + a2 + " * (1.0 - " + a1 + ")";
		case D3DTOP_MULTIPLYADD: return a0 + " + " + a1 + " * " + a2;
		case D3DTOP_LERP: return "lerp(" + a2 + ", " + a1 + ", " + a0 + ")";
		case D3DTOP_DOTPRODUCT3:
			if (!bAlpha)
				return "dot(" + a1 + " - 0.5, " + a2 + " - 0.5) * 4.0";
			break;
		case D3DTOP_MODULATEALPHA_ADDCOLOR:
			if (!bAlpha)
				return a1 + " + " + w1 + " * " + a2;
			break;
		case D3DTOP_MODULATECOLOR_ADDALPHA:
			if (!bAlpha)
				return a1 + " * " + a2 + " + " + w1;
			break;
		case D3DTOP_MODULATEINVALPHA_ADDCOLOR:
			if (!bAlpha)
				return "(1.0 - " + w1 + ") * " + a2 + " + " + a1;
			break;
		case D3DTOP_MODULATEINVCOLOR_ADDALPHA:
			if (!bAlpha)
				return "(1.0 - " + a1 + ") * " + a2 + " + " + w1;
			break;
		default:
			break;
		}
		Problem(S, bAlpha ? "alpha operation" : "colour operation", op);
		return "0.0";
	}

	// A stage whose colour asks for a texture that isn't set is off for
	// Direct3D, and those after it with it. The game counts on that: the hands
	// that hold a weapon have no reflection map, their render style reads one
	bool LacksTexture(const Nolf2D3DState& s, UINT nStage)
	{
		static const D3DTEXTURESTAGESTATETYPE k_aArgs[3] = { D3DTSS_COLORARG0, D3DTSS_COLORARG1, D3DTSS_COLORARG2 };
		const DWORD* t = s.aTSS[nStage];
		for (int n = 0; n < 3 && !s.aTexKind[nStage]; ++n)
			if ((ArgsOf(t[D3DTSS_COLOROP]) >> n & 1) && (t[k_aArgs[n]] & D3DTA_SELECTMASK) == D3DTA_TEXTURE)
				return true;
		return false;
	}

	UINT CoordSize(DWORD FVF, UINT n)
	{
		static const UINT k_aSize[4] = { 2, 3, 4, 1 };
		return k_aSize[(FVF >> (16 + n * 2)) & 3];
	}

	void Attr(Nolf2Shader& S, const char* pName, UINT nOffset, UINT nSize, bool bColor)
	{
		Nolf2Attr a = { pName, nOffset, nSize, bColor };
		S.aAttrs[S.nAttrs++] = a;
	}

	bool IsBump(DWORD op) { return op == D3DTOP_BUMPENVMAP || op == D3DTOP_BUMPENVMAPLUMINANCE; }

	// The game's pixel shaders; their constants c0 to c3 are fc[3] to fc[6]
	enum { PS_SCREENGLOW = 0x33410378, PS_BLURSHADOW = (int)0xc0644e77, PS_ENVBUMPMAP = (int)0xab9e8f64 };

	bool PixelShader(Nolf2Shader& S, const Nolf2D3DState& s, std::string& sBody, bool& bDiffuse)
	{
		const int n = (int)s.nPixelShader;
		S.nFC = NOLF2_FC + 4;
		for (UINT i = 0; i < NOLF2_PS_STAGES; ++i)
			if (s.aTexKind[i] && (n != PS_ENVBUMPMAP || i == 0 || i == 3))
			{
				S.aStages[i].bSampled = S.aStages[i].bCoord = true;
				S.aStages[i].bCube = s.aTexKind[i] == NOLF2_TEX_CUBE;
			}
		if (n == PS_SCREENGLOW || n == PS_BLURSHADOW)
		{
			for (UINT i = 0; i < NOLF2_PS_STAGES; ++i)
				if (S.aStages[i].bSampled)
					Add(sBody, "\thalf4 t%u = @%u;\n", i, i);
				else
					Add(sBody, "\thalf4 t%u = half4(0.0, 0.0, 0.0, 1.0);\n", i);
			sBody += n == PS_SCREENGLOW ? "\tcur = saturate(half4(fc[3]) * t0 + half4(fc[4]) * t1 + half4(fc[5]) * t2 + half4(fc[6]) * t3);\n"
				: "\tcur = (t0 + t1 + t2 + t3) * 0.25;\n";
			return true;
		}
		if (n == PS_ENVBUMPMAP && S.aStages[0].bSampled && !S.aStages[0].bCube && S.aStages[3].bCube)
		{
			// The normal in the map through the three vectors of the vertex, whose
			// fourth components are the direction to the eye; the cube is read
			// where that is reflected (texm3x3vspec, times the normal's square
			// length: a cube asks only for a direction)
			for (UINT i = 1; i < 4; ++i)
				S.aStages[i].bCoord = S.aStages[i].bWhole = true;
			bDiffuse = true;
			sBody += "\tfloat3 n = @0.xyz * 2.0 - 1.0;\n"
				"\tfloat3 nn = float3(dot(iT1.xyz, n), dot(iT2.xyz, n), dot(iT3.xyz, n));\n"
				"\tfloat3 e = float3(iT1.w, iT2.w, iT3.w);\n"
				"\tcur.rgb = saturate(d0.rgb * half3(texCUBE(s3, nn * (2.0 * dot(nn, e)) - e * dot(nn, nn)).rgb) * 2.0);\n"
				"\tcur.a = saturate(half(fc[3].a) * d0.a);\n";
			return true;
		}
		return false;
	}

	const char* k_aFloat[5] = { "", "float", "float2", "float3", "float4" };
	const char k_aComp[] = "xyzw";
}

void nolf2_shader_make(const IDirect3DDevice8* p, Nolf2Shader& S)
{
	const Nolf2D3DState& s = p->m_State;
	const DWORD* rs = s.aRS;
	const DWORD FVF = s.nVertexShader, nPos = FVF & D3DFVF_POSITION_MASK;

	S.nFVF = FVF;
	S.bRHW = nPos == D3DFVF_XYZRHW;
	S.bLit = !S.bRHW && rs[D3DRS_LIGHTING];
	S.bNormalize = rs[D3DRS_NORMALIZENORMALS] != 0;
	S.nMatrices = 1;
	S.bView = S.bNormal = S.bBlend = false;
	S.nAttrs = S.nVC = 0;
	S.nFC = NOLF2_FC;
	memset(S.aLights, 0, sizeof(S.aLights));
	memset(S.aStages, 0, sizeof(S.aStages));
	if (!S.bRHW && rs[D3DRS_VERTEXBLEND])
	{
		if (rs[D3DRS_VERTEXBLEND] <= 3 && !rs[D3DRS_INDEXEDVERTEXBLENDENABLE])
		{
			S.bBlend = true;
			S.nMatrices = rs[D3DRS_VERTEXBLEND] + 1;
		}
		else
			Problem(S, "vertex blend", rs[D3DRS_VERTEXBLEND]);
	}
	S.bFogTable = rs[D3DRS_FOGENABLE] && rs[D3DRS_FOGTABLEMODE];
	S.bFogVertex = rs[D3DRS_FOGENABLE] && !S.bFogTable;
	const DWORD nFogMode = S.bFogTable ? rs[D3DRS_FOGTABLEMODE] : rs[D3DRS_FOGVERTEXMODE];

	// --- The fragment shader's body, and with it what it needs
	std::string sBody;
	bool bDiffuse = false, bSpecular = false, bTemp = false;
	UINT nStages = 0;
	if (s.nPixelShader)
	{
		nStages = NOLF2_PS_STAGES;
		if (!PixelShader(S, s, sBody, bDiffuse))
			Problem(S, "pixel shader", s.nPixelShader);
	}
	for (; nStages < NOLF2_D3D_STAGES && !s.nPixelShader && s.aTSS[nStages][D3DTSS_COLOROP] != D3DTOP_DISABLE && !LacksTexture(s, nStages); ++nStages) {}
	if (!nStages)
		bDiffuse = true;
	for (UINT i = 0; i < nStages && !s.nPixelShader; ++i)
	{
		const DWORD* t = s.aTSS[i];
		const DWORD c = t[D3DTSS_COLOROP], a = t[D3DTSS_ALPHAOP];
		DWORD aArgs[8];
		UINT nArgs = 0;
		static const D3DTEXTURESTAGESTATETYPE k_aC[3] = { D3DTSS_COLORARG0, D3DTSS_COLORARG1, D3DTSS_COLORARG2 };
		static const D3DTEXTURESTAGESTATETYPE k_aA[3] = { D3DTSS_ALPHAARG0, D3DTSS_ALPHAARG1, D3DTSS_ALPHAARG2 };
		for (int n = 0; n < 3; ++n)
		{
			if (ArgsOf(c) >> n & 1) aArgs[nArgs++] = t[k_aC[n]];
			if (ArgsOf(a) >> n & 1) aArgs[nArgs++] = t[k_aA[n]];
		}
		if (BlendSource(c) >= 0) aArgs[nArgs++] = BlendSource(c);
		if (BlendSource(a) >= 0) aArgs[nArgs++] = BlendSource(a);
		if (!i && a == D3DTOP_DISABLE)
			bDiffuse = true;
		// A bump map leaves the colour alone and moves the next stage's texture
		const bool bBump = IsBump(c);
		bool bTexture = bBump;
		if (bBump && !i)
			bDiffuse = true;
		for (UINT n = 0; n < nArgs; ++n)
			switch (aArgs[n] & D3DTA_SELECTMASK)
			{
			case D3DTA_DIFFUSE: bDiffuse = true; break;
			case D3DTA_CURRENT: if (!i) bDiffuse = true; break;
			case D3DTA_TEXTURE: bTexture = true; break;
			case D3DTA_SPECULAR: bSpecular = true; break;
			case D3DTA_TEMP: bTemp = true; break;
			default: break;
			}
		if (bTexture)
		{
			if (s.aTexKind[i])
			{
				S.aStages[i].bSampled = S.aStages[i].bCoord = true;
				S.aStages[i].bCube = s.aTexKind[i] == NOLF2_TEX_CUBE;
				if (bBump && S.nFC + 2 <= NOLF2_MAX_FC)
				{
					S.aStages[i].nBump = S.nFC;
					S.nFC += 2;
				}
			}
			else
				// Only the alpha reads a texture that isn't there: opaque black
				Add(sBody, "\thalf4 t%u = half4(0.0, 0.0, 0.0, 1.0);\n", i);
		}
		const std::string sColor = bBump ? std::string(i ? "cur.rgb" : "d0.rgb") : Op(S, c, t, i, false);
		const std::string sAlpha = a == D3DTOP_DISABLE ? (i ? "cur.a" : "d0.a")
			: c == D3DTOP_DOTPRODUCT3 ? "cur.r" : Op(S, a, t, i, true);
		// The sample goes before the stage's own lines
		if (S.aStages[i].bSampled)
			Add(sBody, "\thalf4 t%u = @%u;\n", i, i);
		// A bump map's texel is u, v and luminance in blue, green and red, the
		// first two signed with 128 added
		if (const UINT nBump = S.aStages[i].nBump)
			Add(sBody, "\tfloat2 e%u = (t%u.bg * 255.0 - 128.0) / 127.0;\n\tfloat2 b%u = float2(dot(e%u, fc[%u].xz), dot(e%u, fc[%u].yw));\n",
				i, i, i, i, nBump, i, nBump);
		if (i && S.aStages[i].bSampled && S.aStages[i - 1].nBump && s.aTSS[i - 1][D3DTSS_COLOROP] == D3DTOP_BUMPENVMAPLUMINANCE)
			Add(sBody, "\tt%u.rgb *= half(saturate(t%u.r * fc[%u].x + fc[%u].y));\n", i, i - 1, S.aStages[i - 1].nBump + 1, S.aStages[i - 1].nBump + 1);
		Add(sBody, "\tr.rgb = saturate(%s);\n\tr.a = saturate(%s);\n", sColor.c_str(), sAlpha.c_str());
		if (t[D3DTSS_RESULTARG] == D3DTA_TEMP)
		{
			bTemp = true;
			sBody += "\ttmp = r;\n";
			if (!i)
			{
				bDiffuse = true;
				sBody += "\tcur = d0;\n";
			}
		}
		else
			sBody += "\tcur = r;\n";
	}
	const bool bAddSpecular = rs[D3DRS_SPECULARENABLE] != 0;
	if (bAddSpecular)
	{
		if (S.bLit)
			Problem(S, "specular lights", 1);
		bSpecular = true;
	}

	// --- Texture coordinates
	for (UINT i = 0; i < nStages; ++i)
	{
		if (!S.aStages[i].bCoord)
			continue;
		const DWORD* t = s.aTSS[i];
		S.aStages[i].nCoord = t[D3DTSS_TEXCOORDINDEX] & 0xffff;
		S.aStages[i].nGen = t[D3DTSS_TEXCOORDINDEX] >> 16;
		if (!S.bRHW)
		{
			S.aStages[i].nCount = t[D3DTSS_TEXTURETRANSFORMFLAGS] & 0xff;
			S.aStages[i].bProjected = S.aStages[i].nCount > 1 && (t[D3DTSS_TEXTURETRANSFORMFLAGS] & D3DTTFF_PROJECTED);
		}
		if (S.aStages[i].nGen)
		{
			S.aStages[i].nIn = 3;
			if (S.aStages[i].nGen > 3 || S.bRHW)
				Problem(S, "generated coordinates", t[D3DTSS_TEXCOORDINDEX]);
			S.bView = true;
			S.bNormal |= S.aStages[i].nGen != 2;
		}
		else
		{
			const UINT nTex = (FVF & D3DFVF_TEXCOUNT_MASK) >> D3DFVF_TEXCOUNT_SHIFT;
			S.aStages[i].nIn = S.aStages[i].nCoord < nTex ? CoordSize(FVF, S.aStages[i].nCoord) : 0;
		}
	}
	if (S.bBlend || S.bFogVertex)
		S.bView |= !S.bRHW;
	if (S.bLit)
	{
		for (UINT i = 0; i < NOLF2_D3D_LIGHTS; ++i)
			if (p->m_aLightOn[i])
				++S.aLights[p->m_aLights[i].Type & 3];
		if (S.aLights[1] + S.aLights[2] + S.aLights[3])
			S.bView = S.bNormal = true;
	}
	if (!(FVF & D3DFVF_NORMAL))
		S.bNormal = false;

	// --- Attributes, in the order Direct3D lays them out
	UINT nOffset = S.bRHW ? 16 : 12;
	Attr(S, "aPos", 0, S.bRHW ? 4 : 3, false);
	if (!S.bRHW && nPos >= D3DFVF_XYZB1)
	{
		UINT nBetas = (nPos - D3DFVF_XYZB1) / 2 + 1;
		if (S.bBlend)
		{
			UINT nHave = nBetas - ((FVF & D3DFVF_LASTBETA_UBYTE4) ? 1 : 0);
			if (nHave < S.nMatrices - 1)
				Problem(S, "blend weights", FVF);
			else
				Attr(S, "aW", nOffset, S.nMatrices - 1, false);
		}
		nOffset += nBetas * 4;
	}
	else if (S.bBlend)
		Problem(S, "blend weights", FVF);
	if (FVF & D3DFVF_NORMAL)
	{
		if (S.bNormal)
			Attr(S, "aN", nOffset, 3, false);
		nOffset += 12;
	}
	if (FVF & D3DFVF_PSIZE)
		nOffset += 4;
	const bool bColorVertex = S.bLit && rs[D3DRS_COLORVERTEX];
	const DWORD nSrcDiffuse = bColorVertex ? rs[D3DRS_DIFFUSEMATERIALSOURCE] : 0;
	const DWORD nSrcAmbient = bColorVertex ? rs[D3DRS_AMBIENTMATERIALSOURCE] : 0;
	const DWORD nSrcEmissive = bColorVertex ? rs[D3DRS_EMISSIVEMATERIALSOURCE] : 0;
	const DWORD aSrc[3] = { nSrcDiffuse, nSrcAmbient, nSrcEmissive };
	bool aNeed[2] = { bDiffuse && !S.bLit, (bSpecular && !S.bLit) || (S.bRHW && S.bFogVertex) };
	for (int i = 0; i < 3; ++i)
		if (S.bLit && bDiffuse && aSrc[i])
			aNeed[aSrc[i] - 1] = true;
	bool aHave[2] = { (FVF & D3DFVF_DIFFUSE) != 0, (FVF & D3DFVF_SPECULAR) != 0 };
	for (int i = 0; i < 2; ++i)
		if (aHave[i])
		{
			if (aNeed[i])
				Attr(S, i ? "aD1" : "aD0", nOffset, 4, true);
			nOffset += 4;
		}
	bool aCoord[8] = { false };
	for (UINT i = 0; i < nStages; ++i)
		if (S.aStages[i].bCoord && !S.aStages[i].nGen && S.aStages[i].nIn)
			aCoord[S.aStages[i].nCoord] = true;
	static const char* k_aT[8] = { "aT0", "aT1", "aT2", "aT3", "aT4", "aT5", "aT6", "aT7" };
	for (UINT i = 0; i < ((FVF & D3DFVF_TEXCOUNT_MASK) >> D3DFVF_TEXCOUNT_SHIFT) && i < 8; ++i)
	{
		if (aCoord[i])
			Attr(S, k_aT[i], nOffset, CoordSize(FVF, i), false);
		nOffset += CoordSize(FVF, i) * 4;
	}

	// --- The vertex shader. The constants are taken in the order that
	// nolf2_shader_vertex_constants writes them.
	std::string v;
	UINT n = 0;
	if (S.bRHW)
	{
		v += "\tfloat w = 1.0 / (aPos.w == 0.0 ? 1.0 : aPos.w);\n"
			"\toPos = float4((aPos.xy * vc[0].xy + vc[0].zw) * w, (aPos.z * 2.0 - 1.0) * w, w);\n";
		n = 1;
	}
	else
	{
		if (S.bBlend)
		{
			static const char* k_aW[4] = { "", "aW", "aW.x + aW.y", "aW.x + aW.y + aW.z" };
			Add(v, "\tfloat wl = 1.0 - (%s);\n\tfloat4 p = float4(aPos, 1.0);\n\tfloat3 pv = float3(0.0, 0.0, 0.0);\n", k_aW[S.nMatrices - 1]);
			if (S.bNormal)
				v += "\tfloat3 nv = float3(0.0, 0.0, 0.0);\n";
			for (UINT m = 0; m < S.nMatrices; ++m, n += 3)
			{
				char w[8] = "wl";
				if (m + 1 < S.nMatrices)
					snprintf(w, sizeof(w), S.nMatrices == 2 ? "aW" : "aW.%c", k_aComp[m]);
				Add(v, "\tpv += %s * float3(dot(p, vc[%u]), dot(p, vc[%u]), dot(p, vc[%u]));\n", w, n, n + 1, n + 2);
				if (S.bNormal)
					Add(v, "\tnv += %s * float3(dot(aN, vc[%u].xyz), dot(aN, vc[%u].xyz), dot(aN, vc[%u].xyz));\n", w, n, n + 1, n + 2);
			}
			Add(v, "\tfloat4 pe = float4(pv, 1.0);\n"
				"\toPos = float4(dot(pe, vc[%u]), dot(pe, vc[%u]), dot(pe, vc[%u]), dot(pe, vc[%u]));\n", n, n + 1, n + 2, n + 3);
			n += 4;
		}
		else
		{
			v += "\tfloat4 p = float4(aPos, 1.0);\n"
				"\toPos = float4(dot(p, vc[0]), dot(p, vc[1]), dot(p, vc[2]), dot(p, vc[3]));\n";
			n = 4;
			if (S.bView)
			{
				Add(v, "\tfloat3 pv = float3(dot(p, vc[%u]), dot(p, vc[%u]), dot(p, vc[%u]));\n", n, n + 1, n + 2);
				n += 3;
			}
			if (S.bNormal)
			{
				Add(v, "\tfloat3 nv = float3(dot(aN, vc[%u].xyz), dot(aN, vc[%u].xyz), dot(aN, vc[%u].xyz));\n", n, n + 1, n + 2);
				n += 3;
			}
		}
		if (S.bView && !S.bNormal)
			v += "\tfloat3 nv = float3(0.0, 0.0, 0.0);\n";
		else if (S.bNormal && S.bNormalize)
			v += "\tnv = normalize(nv);\n";
	}

	if (S.bLit)
	{
		// Material diffuse, ambient, emissive; the global ambient
		const UINT nMat = n;
		n += 4;
		if (bDiffuse)
			Add(v, "\tfloat3 la = vc[%u].rgb;\n\tfloat3 ld = float3(0.0, 0.0, 0.0);\n", nMat + 3);
		for (UINT i = 0; i < S.aLights[1] + S.aLights[2]; ++i, n += 6)
		{
			// Point and spot: position and range, attenuation, diffuse,
			// ambient, direction and falloff, cos theta/2 and phi/2, spot
			if (!bDiffuse)
				continue;
			Add(v, "\t{\n\t\tfloat3 l = vc[%u].xyz - pv;\n\t\tfloat d = length(l);\n\t\tl /= d;\n"
				"\t\tfloat a = d > vc[%u].w ? 0.0 : 1.0 / (vc[%u].x + vc[%u].y * d + vc[%u].z * d * d);\n", n, n, n + 1, n + 1, n + 1);
			if (i >= S.aLights[1])
				Add(v, "\t\ta *= pow(saturate((dot(-l, vc[%u].xyz) - vc[%u].y) / (vc[%u].x - vc[%u].y)), vc[%u].w);\n", n + 4, n + 5, n + 5, n + 5, n + 4);
			Add(v, "\t\tld += vc[%u].rgb * (a * max(dot(nv, l), 0.0));\n\t\tla += vc[%u].rgb * a;\n\t}\n", n + 2, n + 3);
		}
		for (UINT i = 0; i < S.aLights[3]; ++i, n += 3)
			if (bDiffuse)
				Add(v, "\tld += vc[%u].rgb * max(dot(nv, vc[%u].xyz), 0.0);\n\tla += vc[%u].rgb;\n", n + 1, n, n + 2);
		if (bDiffuse)
		{
			std::string aMat[3];
			for (UINT i = 0; i < 3; ++i)
				if (aSrc[i] && aHave[aSrc[i] - 1])
					aMat[i] = aSrc[i] == 1 ? "aD0.zyxw" : "aD1.zyxw";
				else
					Add(aMat[i], "vc[%u]", nMat + i);
			Add(v, "\toD0 = saturate(float4(%s.rgb + %s.rgb * la + %s.rgb * ld, %s.a));\n",
				aMat[2].c_str(), aMat[1].c_str(), aMat[0].c_str(), aMat[0].c_str());
		}
		if (bSpecular)
			v += "\toD1 = float4(0.0, 0.0, 0.0, 0.0);\n";
	}
	else
	{
		if (bDiffuse)
			v += aHave[0] ? "\toD0 = aD0.zyxw;\n" : "\toD0 = float4(1.0, 1.0, 1.0, 1.0);\n";
		if (bSpecular)
			v += aHave[1] ? "\toD1 = aD1.zyxw;\n" : "\toD1 = float4(0.0, 0.0, 0.0, 0.0);\n";
	}

	std::string sOut, sSample[NOLF2_D3D_STAGES], sSamplers;
	for (UINT i = 0; i < nStages; ++i)
	{
		if (!S.aStages[i].bCoord)
			continue;
		// The coordinates as Direct3D widens them: a texture's gets a 1 after
		// its last component, a generated one a w of 1
		const UINT nIn = S.aStages[i].nIn;
		std::string c;
		if (S.aStages[i].nGen)
		{
			static const char* k_aGen[4] = { "nv", "nv", "pv", "reflect(normalize(pv), nv)" };
			c = std::string("float4(") + k_aGen[S.aStages[i].nGen & 3] + ", 1.0)";
		}
		else if (!nIn)
			c = "float4(0.0, 0.0, 0.0, 0.0)";
		else
		{
			static const char* k_aWide[5] = { "", ", 1.0, 0.0, 0.0", ", 1.0, 0.0", ", 1.0", "" };
			Add(c, "float4(aT%u%s)", S.aStages[i].nCoord, k_aWide[nIn]);
		}
		const UINT nCount = S.aStages[i].nCount;
		Add(v, "\tfloat4 c%u = %s;\n", i, c.c_str());
		if (nCount)
		{
			std::string m;
			for (UINT k = 0; k < 4; ++k)
				if (k < nCount)
					Add(m, "%sdot(c%u, vc[%u])", k ? ", " : "", i, n + k);
				else
					m += ", 0.0";
			Add(v, "\tc%u = float4(%s);\n", i, m.c_str());
			n += nCount;
		}
		const UINT nOut = S.aStages[i].bProjected || S.aStages[i].bWhole ? 4 : S.aStages[i].bCube ? 3 : 2;
		Add(sOut, "\t%s @T%u : TEXCOORD%u,\n", k_aFloat[nOut], i, i);
		Add(v, "\toT%u = c%u%s;\n", i, i, nOut == 4 ? "" : nOut == 3 ? ".xyz" : ".xy");
		if (!S.aStages[i].bSampled)
			continue;
		char aMove[2][24] = { "", "" };	// what a bump map in the stage before adds
		if (i && S.aStages[i - 1].nBump)
		{
			snprintf(aMove[0], sizeof(aMove[0]), " + b%u", i - 1);
			snprintf(aMove[1], sizeof(aMove[1]), " + float3(b%u, 0.0)", i - 1);
		}
		Add(sSamplers, "uniform %s s%u;\n", S.aStages[i].bCube ? "samplerCUBE" : "sampler2D", i);
		if (S.aStages[i].bCube)
			Add(sSample[i], "texCUBE(s%u, iT%u.xyz%s)", i, i, aMove[1]);
		else if (S.aStages[i].bProjected)
			Add(sSample[i], "tex2D(s%u, iT%u.xy / iT%u.%c%s)", i, i, i, k_aComp[nCount - 1], aMove[0]);
		else
			Add(sSample[i], "tex2D(s%u, iT%u%s)", i, i, aMove[0]);
	}

	std::string sFog;
	if (S.bFogTable)
	{
		// By w, as a device with W fog does under a perspective projection;
		// the shader gets the distance, or for linear fog the factor (which
		// is linear in it)
		if (nFogMode == D3DFOG_LINEAR)
		{
			Add(v, "\toF = (vc[%u].y - oPos.w) * vc[%u].w;\n", n, n);
			sFog = "saturate(iF)";
		}
		else
		{
			v += "\toF = oPos.w;\n";
			sFog = nFogMode == D3DFOG_EXP ? "saturate(exp(-iF * fc[2].z))" : "saturate(exp(-iF * fc[2].z * iF * fc[2].z))";
		}
		++n;
	}
	else if (S.bFogVertex)
	{
		// Without a mode the factor is the specular colour's alpha
		if (S.bRHW || !nFogMode)
			v += aHave[1] && aNeed[1] ? "\toF = aD1.w;\n" : "\toF = 1.0;\n";
		else
		{
			v += rs[D3DRS_RANGEFOGENABLE] ? "\tfloat fd = length(pv);\n" : "\tfloat fd = abs(pv.z);\n";
			if (nFogMode == D3DFOG_LINEAR)
				Add(v, "\toF = saturate((vc[%u].y - fd) * vc[%u].w);\n", n, n);
			else if (nFogMode == D3DFOG_EXP)
				Add(v, "\toF = saturate(exp(-fd * vc[%u].z));\n", n);
			else
				Add(v, "\toF = saturate(exp(-fd * vc[%u].z * fd * vc[%u].z));\n", n, n);
		}
		++n;
		sFog = "iF";
	}
	S.nVC = n;
	if (n > NOLF2_MAX_VC)
		Problem(S, "constants", n);

	// --- Whole texts
	std::string sVar = sOut;
	if (bDiffuse) sVar += "\tfloat4 @D0 : COLOR0,\n";
	if (bSpecular) sVar += "\tfloat4 @D1 : COLOR1,\n";
	if (!sFog.empty()) sVar += "\tfloat @F : TEXCOORD7,\n";
	std::string sVOut, sFIn;
	for (size_t i = 0; i < sVar.size(); ++i)
		// The colours, in the fragment shader's 16 bits
		if (!sVar.compare(i, 9, "float4 @D")) { sVOut += "float4 "; sFIn += "half4 "; i += 6; }
		else if (sVar[i] == '@') { sVOut += 'o'; sFIn += 'i'; }
		else if (sVar[i] == '\t') { sVOut += "\tout "; sFIn += '\t'; }
		else { sVOut += sVar[i]; sFIn += sVar[i]; }

	Add(S.sVertex, "uniform float4 vc[%u];\nvoid main(\n", S.nVC ? S.nVC : 1);
	for (UINT i = 0; i < S.nAttrs; ++i)
		Add(S.sVertex, "\t%s %s,\n", k_aFloat[S.aAttrs[i].nSize], S.aAttrs[i].pName);
	S.sVertex += sVOut + "\tout float4 oPos : POSITION)\n{\n" + v + "}\n";

	S.sFragment = sSamplers;
	Add(S.sFragment, "uniform float4 fc[%u];\nfloat4 main(\n", S.nFC);
	if (sFIn.size() > 2)
		sFIn.erase(sFIn.size() - 2);	// the last comma
	S.sFragment += sFIn + ") : COLOR\n{\n";
	if (!S.sProblem.empty())
	{
		S.sFragment += "\treturn float4(1.0, 0.0, 1.0, 1.0);\n}\n";
		return;
	}
	if (bDiffuse) S.sFragment += "\thalf4 d0 = iD0;\n";
	if (bSpecular) S.sFragment += "\thalf4 d1 = iD1;\n";
	if (bTemp) S.sFragment += "\thalf4 tmp = half4(0.0, 0.0, 0.0, 0.0);\n";
	if (sBody.find("k0") != std::string::npos) S.sFragment += "\thalf4 k0 = half4(fc[0]);\n";
	S.sFragment += nStages ? "\thalf4 r, cur;\n" : "\thalf4 cur = d0;\n";
	for (size_t i = 0; i < sBody.size(); ++i)
		if (sBody[i] == '@')
			S.sFragment += sSample[sBody[++i] - '0'];
		else
			S.sFragment += sBody[i];
	if (bAddSpecular)
		S.sFragment += "\tcur.rgb = saturate(cur.rgb + d1.rgb);\n";
	if (rs[D3DRS_ALPHATESTENABLE] && rs[D3DRS_ALPHAFUNC] != D3DCMP_ALWAYS)
	{
		// Discards where the test fails
		static const char* k_aFail[9] = { "", "", ">=", "!=", ">", "<=", "==", "<", "" };
		const DWORD f = rs[D3DRS_ALPHAFUNC];
		if (f >= D3DCMP_LESS && f <= D3DCMP_GREATEREQUAL)
			Add(S.sFragment, "\tif (cur.a %s half(fc[1].a)) discard;\n", k_aFail[f]);
		else
			S.sFragment += "\tdiscard;\n";
	}
	if (!sFog.empty())
		S.sFragment += "\tcur.rgb = lerp(half3(fc[1].rgb), cur.rgb, half(" + sFog + "));\n";
	S.sFragment += "\treturn cur;\n}\n";
}

// ---------------------------------------------------------------------------
// Constants
// ---------------------------------------------------------------------------

namespace
{
	void Mul(const D3DMATRIX& a, const D3DMATRIX& b, D3DMATRIX& r)
	{
		const float32x4_t b0 = vld1q_f32(b.m[0]), b1 = vld1q_f32(b.m[1]), b2 = vld1q_f32(b.m[2]), b3 = vld1q_f32(b.m[3]);
		for (int i = 0; i < 4; ++i)
			vst1q_f32(r.m[i], vmlaq_n_f32(vmlaq_n_f32(vmlaq_n_f32(vmulq_n_f32(b0, a.m[i][0]), b1, a.m[i][1]), b2, a.m[i][2]), b3, a.m[i][3]));
	}

	void Columns(const D3DMATRIX& m, UINT n, float (*pOut)[4])
	{
		for (UINT c = 0; c < n; ++c)
			for (int r = 0; r < 4; ++r)
				pOut[c][r] = m.m[r][c];
	}

	// The inverse transpose of the 3x3 part, as columns
	void NormalColumns(const D3DMATRIX& m, float (*pOut)[4])
	{
		const float (*a)[4] = m.m;
		float c[3][3];
		for (int i = 0; i < 3; ++i)
			for (int j = 0; j < 3; ++j)
			{
				int i1 = (i + 1) % 3, i2 = (i + 2) % 3, j1 = (j + 1) % 3, j2 = (j + 2) % 3;
				c[i][j] = a[i1][j1] * a[i2][j2] - a[i1][j2] * a[i2][j1];
			}
		float d = a[0][0] * c[0][0] + a[0][1] * c[0][1] + a[0][2] * c[0][2];
		d = d ? 1.0f / d : 0.0f;
		for (int j = 0; j < 3; ++j)
		{
			for (int i = 0; i < 3; ++i)
				pOut[j][i] = c[i][j] * d;
			pOut[j][3] = 0.0f;
		}
	}

	void Color(float* p, const D3DCOLORVALUE& c) { p[0] = c.r; p[1] = c.g; p[2] = c.b; p[3] = c.a; }

	void Color(float* p, DWORD c)
	{
		p[0] = ((c >> 16) & 255) / 255.0f;
		p[1] = ((c >> 8) & 255) / 255.0f;
		p[2] = (c & 255) / 255.0f;
		p[3] = (c >> 24) / 255.0f;
	}

	// A direction or a point through the view matrix
	void ToView(const D3DMATRIX& v, const D3DVECTOR& a, float w, float* p)
	{
		for (int j = 0; j < 3; ++j)
			p[j] = a.x * v.m[0][j] + a.y * v.m[1][j] + a.z * v.m[2][j] + w * v.m[3][j];
	}

	void Normalize(float* p)
	{
		float f = sqrtf(p[0] * p[0] + p[1] * p[1] + p[2] * p[2]);
		if (f > 0.0f)
			for (int i = 0; i < 3; ++i)
				p[i] /= f;
	}
}

void nolf2_shader_vertex_constants(const IDirect3DDevice8* p, const Nolf2Shader& S, float (*o)[4])
{
	const Nolf2D3DState& s = p->m_State;
	const DWORD* rs = s.aRS;
	const float w = (float)s.Viewport.Width, h = (float)s.Viewport.Height;
	if (S.bRHW)
	{
		// Pixels of the target to the viewport's -1..1, y up
		o[0][0] = 2.0f / w;
		o[0][1] = -2.0f / h;
		o[0][2] = (0.5f - s.Viewport.X) * 2.0f / w - 1.0f;
		o[0][3] = 1.0f - (0.5f - s.Viewport.Y) * 2.0f / h;
		++o;
	}
	else
	{
		D3DMATRIX mClip = s.mProj;
		for (int r = 0; r < 4; ++r)
		{
			const float pw = mClip.m[r][3];
			mClip.m[r][0] += pw / w;
			mClip.m[r][1] -= pw / h;
			mClip.m[r][2] = mClip.m[r][2] * 2.0f - pw;
		}
		D3DMATRIX mWV;
		if (S.bBlend)
		{
			for (UINT m = 0; m < S.nMatrices; ++m, o += 3)
			{
				Mul(p->m_aWorld[m], s.mView, mWV);
				Columns(mWV, 3, o);
			}
			Columns(mClip, 4, o);
			o += 4;
		}
		else
		{
			D3DMATRIX m;
			Mul(p->m_aWorld[0], s.mView, mWV);
			Mul(mWV, mClip, m);
			Columns(m, 4, o);
			o += 4;
			if (S.bView)
			{
				Columns(mWV, 3, o);
				o += 3;
			}
			if (S.bNormal)
			{
				NormalColumns(mWV, o);
				o += 3;
			}
		}
	}
	if (S.bLit)
	{
		Color(o[0], s.Material.Diffuse);
		Color(o[1], s.Material.Ambient);
		Color(o[2], s.Material.Emissive);
		Color(o[3], rs[D3DRS_AMBIENT]);
		o += 4;
		for (UINT nType = 1; nType <= 3; ++nType)
			for (UINT i = 0, nLeft = S.aLights[nType]; i < NOLF2_D3D_LIGHTS && nLeft; ++i)
			{
				const D3DLIGHT8& l = p->m_aLights[i];
				if (!p->m_aLightOn[i] || (UINT)l.Type != nType)
					continue;
				--nLeft;
				if (nType == 3)
				{
					ToView(s.mView, l.Direction, 0.0f, o[0]);
					Normalize(o[0]);
					for (int k = 0; k < 3; ++k)
						o[0][k] = -o[0][k];
					o[0][3] = 0.0f;
					Color(o[1], l.Diffuse);
					Color(o[2], l.Ambient);
					o += 3;
					continue;
				}
				ToView(s.mView, l.Position, 1.0f, o[0]);
				o[0][3] = l.Range;
				o[1][0] = l.Attenuation0;
				o[1][1] = l.Attenuation1;
				o[1][2] = l.Attenuation2;
				o[1][3] = 0.0f;
				Color(o[2], l.Diffuse);
				Color(o[3], l.Ambient);
				ToView(s.mView, l.Direction, 0.0f, o[4]);
				Normalize(o[4]);
				o[4][3] = l.Falloff;
				o[5][0] = cosf(l.Theta * 0.5f);
				o[5][1] = cosf(l.Phi * 0.5f);
				if (o[5][0] <= o[5][1])
					o[5][0] = o[5][1] + 1e-4f;
				o[5][2] = o[5][3] = 0.0f;
				o += 6;
			}
	}
	for (UINT i = 0; i < NOLF2_D3D_STAGES; ++i)
		if (S.aStages[i].bCoord && S.aStages[i].nCount)
		{
			Columns(s.aTex[i], S.aStages[i].nCount, o);
			o += S.aStages[i].nCount;
		}
	if (S.bFogTable || S.bFogVertex)
	{
		const float fStart = F(rs[D3DRS_FOGSTART]), fEnd = F(rs[D3DRS_FOGEND]);
		o[0][0] = fStart;
		o[0][1] = fEnd;
		o[0][2] = F(rs[D3DRS_FOGDENSITY]);
		o[0][3] = fEnd != fStart ? 1.0f / (fEnd - fStart) : 1e6f;
	}
}

void nolf2_shader_fragment_constants(const IDirect3DDevice8* p, const Nolf2Shader& S, float (*o)[4])
{
	const DWORD* rs = p->m_State.aRS;
	Color(o[0], rs[D3DRS_TEXTUREFACTOR]);
	Color(o[1], rs[D3DRS_FOGCOLOR]);
	o[1][3] = (rs[D3DRS_ALPHAREF] & 255) / 255.0f;
	o[2][0] = F(rs[D3DRS_FOGSTART]);
	o[2][1] = F(rs[D3DRS_FOGEND]);
	o[2][2] = F(rs[D3DRS_FOGDENSITY]);
	o[2][3] = 0.0f;
	if (p->m_State.nPixelShader)
	{
		memcpy(o[NOLF2_FC], p->m_State.aPSConst, 4 * 16);
		return;
	}
	for (UINT i = 0; i < NOLF2_D3D_STAGES; ++i)
		if (const UINT n = S.aStages[i].nBump)
		{
			const DWORD* t = p->m_State.aTSS[i];
			o[n][0] = F(t[D3DTSS_BUMPENVMAT00]);
			o[n][1] = F(t[D3DTSS_BUMPENVMAT01]);
			o[n][2] = F(t[D3DTSS_BUMPENVMAT10]);
			o[n][3] = F(t[D3DTSS_BUMPENVMAT11]);
			o[n + 1][0] = F(t[D3DTSS_BUMPENVLSCALE]);
			o[n + 1][1] = F(t[D3DTSS_BUMPENVLOFFSET]);
			o[n + 1][2] = o[n + 1][3] = 0.0f;
		}
}
