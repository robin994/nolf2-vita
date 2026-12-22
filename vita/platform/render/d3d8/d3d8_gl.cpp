// ----------------------------------------------------------------------------
// d3d8_gl.cpp: the backend that draws, on vitaGL (NOLF2_RENDERER=gl). All the
// port's GL calls are here.
//
// - Shaders come from d3d8_shader.cpp, compiled when a key is first drawn and
//   kept by vitaGL's cache in the data folder. A program is a shader and a
//   blend state: on the Vita blending is part of the fragment program, and
//   vitaGL patches a program again whenever its blend state changes.
// - Textures and buffers go to the GPU at the first draw that uses them after
//   a lock.
// - Every entry point takes one lock: the loading screen draws from its own
//   thread. Objects freed on any thread are deleted at the next present.
//
// Not done yet (docs/PORT_PLAN.md, F3): render targets other than the back
// buffer (their draws are dropped), bump maps, the game's pixel shaders, the
// gamma ramp.
//
// d3d8.log: each new shader, GL errors, and the means of every 120 frames.
// capture.txt in the data folder lists frame numbers: each one's picture is
// written to capture_N.ppm. Number 0 is a test card drawn when the device is
// made.
// ----------------------------------------------------------------------------

#include "d3d8_shader.h"

#include <psp2/gxm.h>
#include <psp2/kernel/processmgr.h>
#include <psp2/kernel/sysmem.h>
#include <psp2/kernel/threadmgr.h>
#include <vitaGL.h>

#include <map>
#include <math.h>
#include <set>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <vector>

namespace
{
	SceKernelLwMutexWork g_Mutex __attribute__((aligned(8)));

	struct Lock
	{
		Lock() { sceKernelLockLwMutex(&g_Mutex, 1, NULL); }
		~Lock() { sceKernelUnlockLwMutex(&g_Mutex, 1); }
	};

	struct GLShader
	{
		Nolf2Shader Desc;
		GLuint nVS, nFS;
		bool bOK;
	};

	struct Program
	{
		GLShader* pShader;
		GLuint nName;	// 0: did not compile
		GLint nVC, nFC;
		bool bSet;		// aVC and aFC are what the GPU has
		std::vector<float> aVC;
		float aFC[NOLF2_FC][4];
	};

	typedef std::map<DWORD, GLShader*> ShaderMap;
	typedef std::map<uint64_t, Program*> ProgramMap;
	ShaderMap g_Shaders;
	ProgramMap g_Programs;
	std::map<uint64_t, GLuint> g_Samplers;
	std::vector<GLuint> g_FreeTextures, g_FreeBuffers;
	std::set<UINT> g_Captures;
	FILE* g_pLog;
	UINT g_nFrame, g_nErrors;
	bool g_bInit, g_bTarget;	// drawing goes to a target not done yet

	struct Counts { UINT nDraws, nDropped, nSkipped, nTexBytes, nBufBytes; uint64_t nDraw, nPresent, nCompile; } g_Sum;
	const UINT k_nReport = 120;

	// The GL state as last set, so as not to set it again; ~0 is unknown
	struct
	{
		Program* pProgram;
		DWORD nBlend, nDepth, nBias, nStencil, nStencilMask, nCull, nAttrs;
		D3DVIEWPORT8 Viewport;
		RECT Scissor;
		GLuint aTextures[NOLF2_D3D_STAGES], aSamplers[NOLF2_D3D_STAGES];
	} g_GL;

	uint64_t Now() { return sceKernelGetProcessTimeWide(); }

	void CheckError(const char* pWhere)
	{
		GLenum n = glGetError();
		if (n != GL_NO_ERROR && g_nErrors++ < 40)
			fprintf(g_pLog, "%u GL error %x: %s\n", g_nFrame, (unsigned)n, pWhere);
	}

	void ForgetState()
	{
		memset(&g_GL, 0xff, sizeof(g_GL));
		g_GL.pProgram = NULL;
		g_GL.nAttrs = 0;
		for (GLuint i = 0; i < 16; ++i)
			glDisableVertexAttribArray(i);
	}

	// --- Textures ----------------------------------------------------------

	struct Native { GLenum Internal, Format, Type; };	// Type 0: compressed

	bool FindNative(D3DFORMAT Fmt, Native& n)
	{
		switch ((DWORD)Fmt)
		{
		case D3DFMT_DXT1: n = { GL_COMPRESSED_RGBA_S3TC_DXT1_EXT, 0, 0 }; return true;
		case D3DFMT_DXT3: n = { GL_COMPRESSED_RGBA_S3TC_DXT3_EXT, 0, 0 }; return true;
		case D3DFMT_DXT5: n = { GL_COMPRESSED_RGBA_S3TC_DXT5_EXT, 0, 0 }; return true;
		case D3DFMT_A8R8G8B8: case D3DFMT_X8R8G8B8: n = { GL_BGRA, GL_BGRA, GL_UNSIGNED_BYTE }; return true;
		case D3DFMT_R5G6B5: n = { GL_RGB, GL_RGB, GL_UNSIGNED_SHORT_5_6_5 }; return true;
		case D3DFMT_A1R5G5B5: case D3DFMT_X1R5G5B5: n = { GL_RGBA, GL_RGBA, GL_UNSIGNED_SHORT_5_5_5_1 }; return true;
		case D3DFMT_A4R4G4B4: n = { GL_RGBA, GL_RGBA, GL_UNSIGNED_SHORT_4_4_4_4 }; return true;
		default: return false;
		}
	}

	// A level's bits as the GPU stores them, in Temp when they differ from
	// the ones Direct3D keeps
	const BYTE* NativeBits(IDirect3DSurface8* p, std::vector<BYTE>& Temp)
	{
		const D3DSURFACE_DESC& d = p->m_Desc;
		const UINT nPixels = d.Width * d.Height;
		p->m_bDirty = false;
		g_Sum.nTexBytes += d.Size;
		if (!p->m_pBits)
		{
			Temp.assign(d.Size, 0);
			return &Temp[0];
		}
		const DWORD Fmt = (DWORD)d.Format;
		if (Fmt == D3DFMT_X8R8G8B8)
		{
			Temp.resize(d.Size);
			const DWORD* pFrom = (const DWORD*)p->m_pBits;
			DWORD* pTo = (DWORD*)&Temp[0];
			for (UINT i = 0; i < nPixels; ++i)
				pTo[i] = pFrom[i] | 0xff000000u;
			return &Temp[0];
		}
		if (Fmt == D3DFMT_X1R5G5B5 || Fmt == D3DFMT_A1R5G5B5 || Fmt == D3DFMT_A4R4G4B4)
		{
			Temp.resize(d.Size);
			const WORD* pFrom = (const WORD*)p->m_pBits;
			WORD* pTo = (WORD*)&Temp[0];
			for (UINT i = 0; i < nPixels; ++i)
				pTo[i] = Fmt == D3DFMT_A4R4G4B4 ? (WORD)(pFrom[i] << 4 | pFrom[i] >> 12)
					: (WORD)(pFrom[i] << 1 | (Fmt == D3DFMT_X1R5G5B5 ? 1 : pFrom[i] >> 15));
			return &Temp[0];
		}
		return p->m_pBits;
	}

	// The compressed blocks in the order sceGxm wants a swizzled texture's
	// (x in the odd bits, y in the even ones, a square tile after the other)
	void Swizzle(BYTE* pTo, const BYTE* pFrom, UINT w, UINT h, UINT nBytes)
	{
		const UINT t = w < h ? w : h;
		for (UINT y = 0; y < h; ++y)
			for (UINT x = 0; x < w; ++x, pFrom += nBytes)
			{
				UINT n = (x / t + y / t) * t * t;
				for (UINT b = 0; (1u << b) < t; ++b)
					n |= (x >> b & 1) << (2 * b + 1) | (y >> b & 1) << (2 * b);
				memcpy(pTo + n * nBytes, pFrom, nBytes);
			}
	}

	// Every level of the texture bound. vitaGL makes the memory, and the
	// levels are written here: its own upload copies compressed ones with the
	// GPU while the next level moves the memory (and copies none of those
	// under four pixels), and makes the uncompressed ones from level 0.
	void Upload(IDirect3DTexture8* t)
	{
		const D3DSURFACE_DESC& d = t->m_aLevels[0]->m_Desc;
		Native n;
		if (!FindNative(d.Format, n))
		{
			for (UINT i = 0; i < t->m_nLevels; ++i)
				t->m_aLevels[i]->m_bDirty = false;
			if (g_nErrors++ < 40)
				fprintf(g_pLog, "%u texture format %x not drawn\n", g_nFrame, (unsigned)d.Format);
			return;
		}
		if ((d.Width & (d.Width - 1)) | (d.Height & (d.Height - 1)))
			if (t->m_nLevels > 1 && g_nErrors++ < 40)
				fprintf(g_pLog, "%u texture %ux%u with levels\n", g_nFrame, d.Width, d.Height);
		std::vector<BYTE> Temp;
		if (!n.Type)
		{
			glCompressedTexImage2D(GL_TEXTURE_2D, 0, n.Internal, d.Width, d.Height, 0, d.Size, NULL);
			if (t->m_nLevels > 1)
			{
				const D3DSURFACE_DESC& l = t->m_aLevels[t->m_nLevels - 1]->m_Desc;
				glCompressedTexImage2D(GL_TEXTURE_2D, t->m_nLevels - 1, n.Internal, l.Width, l.Height, 0, l.Size, NULL);
			}
			if (BYTE* pTo = (BYTE*)vglGetTexDataPointer(GL_TEXTURE_2D))
				for (UINT i = 0; i < t->m_nLevels; ++i)
				{
					const D3DSURFACE_DESC& l = t->m_aLevels[i]->m_Desc;
					Swizzle(pTo, NativeBits(t->m_aLevels[i], Temp), (l.Width + 3) / 4, (l.Height + 3) / 4, nolf2_fmt_bytes(l.Format));
					pTo += l.Size;
				}
		}
		else
		{
			// vitaGL counts the levels until one side is a pixel
			UINT nLevels = 1;
			while (nLevels < t->m_nLevels && (d.Width >> nLevels) && (d.Height >> nLevels))
				++nLevels;
			glTexImage2D(GL_TEXTURE_2D, 0, n.Internal, d.Width, d.Height, 0, n.Format, n.Type, NativeBits(t->m_aLevels[0], Temp));
			for (UINT i = 1; i < nLevels; ++i)
				glTexImage2D(GL_TEXTURE_2D, i, n.Internal, d.Width >> i, d.Height >> i, 0, n.Format, n.Type, NativeBits(t->m_aLevels[i], Temp));
			if (nLevels > 1)
			{
				sceGxmTransferFinish();	// its own levels
				const UINT nBytes = nolf2_fmt_bytes(d.Format);
				BYTE* pTo = (BYTE*)vglGetTexDataPointer(GL_TEXTURE_2D);
				for (UINT i = 0; pTo && i < nLevels; ++i)
				{
					const UINT w = d.Width >> i, h = d.Height >> i, nPitch = (w < 8 ? 8 : w) * nBytes;
					if (i)
					{
						const BYTE* pFrom = NativeBits(t->m_aLevels[i], Temp);
						for (UINT y = 0; y < h; ++y)
							memcpy(pTo + y * nPitch, pFrom + y * w * nBytes, w * nBytes);
					}
					pTo += nPitch * h;
				}
			}
			for (UINT i = nLevels; i < t->m_nLevels; ++i)
				t->m_aLevels[i]->m_bDirty = false;
		}
		CheckError("texture upload");
	}

	// vitaGL has no mipmaps for cubes
	void UploadFace(IDirect3DSurface8* p, GLenum Target)
	{
		Native n;
		std::vector<BYTE> Temp;
		const D3DSURFACE_DESC& d = p->m_Desc;
		const BYTE* pBits = NativeBits(p, Temp);
		if (!FindNative(d.Format, n))
			return;
		if (!n.Type)
			glCompressedTexImage2D(Target, 0, n.Internal, d.Width, d.Height, 0, d.Size, pBits);
		else
			glTexImage2D(Target, 0, n.Internal, d.Width, d.Height, 0, n.Format, n.Type, pBits);
		CheckError("cube upload");
	}

	void BindTexture(UINT nStage, GLenum Target, GLuint nName)
	{
		if (g_GL.aTextures[nStage] == nName)
			return;
		g_GL.aTextures[nStage] = nName;
		glActiveTexture(GL_TEXTURE0 + nStage);
		glBindTexture(Target, nName);
	}

	void UseTexture(UINT nStage, IDirect3DBaseTexture8* p)
	{
		if (p->m_Type == D3DRTYPE_CUBETEXTURE)
		{
			IDirect3DCubeTexture8* c = (IDirect3DCubeTexture8*)p;
			bool bNew = !c->m_nGLName, bDirty = bNew;
			for (int f = 0; f < 6; ++f)
				bDirty |= c->m_aFaces[f][0]->m_bDirty;
			if (bNew)
				glGenTextures(1, (GLuint*)&c->m_nGLName);
			BindTexture(nStage, GL_TEXTURE_CUBE_MAP, c->m_nGLName);
			if (!bDirty)
				return;
			glActiveTexture(GL_TEXTURE0 + nStage);
			for (int f = 0; f < 6; ++f)
				UploadFace(c->m_aFaces[f][0], GL_TEXTURE_CUBE_MAP_POSITIVE_X + f);
			return;
		}
		IDirect3DTexture8* t = (IDirect3DTexture8*)p;
		bool bNew = !t->m_nGLName, bDirty = bNew;
		for (UINT i = 0; i < t->m_nLevels; ++i)
			bDirty |= t->m_aLevels[i]->m_bDirty;
		if (bNew)
			glGenTextures(1, (GLuint*)&t->m_nGLName);
		BindTexture(nStage, GL_TEXTURE_2D, t->m_nGLName);
		if (!bDirty)
			return;
		glActiveTexture(GL_TEXTURE0 + nStage);
		Upload(t);
	}

	void UseSampler(UINT nStage, const DWORD* t, UINT nLevels)
	{
		float fBias;
		memcpy(&fBias, &t[D3DTSS_MIPMAPLODBIAS], sizeof(fBias));
		int nBias = (int)floorf(fBias * 8.0f + 0.5f);	// sceGxm's step is an eighth
		nBias = nBias < -31 ? -31 : nBias > 32 ? 32 : nBias;
		const DWORD nMip = nLevels > 1 ? t[D3DTSS_MIPFILTER] : 0;
		const bool bMin = t[D3DTSS_MINFILTER] > D3DTEXF_POINT, bMag = t[D3DTSS_MAGFILTER] > D3DTEXF_POINT;
		const uint64_t k = t[D3DTSS_ADDRESSU] | t[D3DTSS_ADDRESSV] << 4 | nMip << 8 | (DWORD)bMin << 12 | (DWORD)bMag << 13 | (DWORD)(nBias + 31) << 16;
		GLuint& n = g_Samplers[k];
		if (!n)
		{
			static const GLenum k_aWrap[6] = { GL_REPEAT, GL_REPEAT, GL_MIRRORED_REPEAT, GL_CLAMP_TO_EDGE, GL_CLAMP_TO_EDGE, GL_MIRROR_CLAMP_EXT };
			glGenSamplers(1, &n);
			glSamplerParameteri(n, GL_TEXTURE_WRAP_S, k_aWrap[t[D3DTSS_ADDRESSU] % 6]);
			glSamplerParameteri(n, GL_TEXTURE_WRAP_T, k_aWrap[t[D3DTSS_ADDRESSV] % 6]);
			glSamplerParameteri(n, GL_TEXTURE_MAG_FILTER, bMag ? GL_LINEAR : GL_NEAREST);
			glSamplerParameteri(n, GL_TEXTURE_MIN_FILTER, !nMip ? (bMin ? GL_LINEAR : GL_NEAREST)
				: nMip == D3DTEXF_POINT ? (bMin ? GL_LINEAR_MIPMAP_NEAREST : GL_NEAREST_MIPMAP_NEAREST)
				: (bMin ? GL_LINEAR_MIPMAP_LINEAR : GL_NEAREST_MIPMAP_LINEAR));
			glSamplerParameteri(n, GL_TEXTURE_LOD_BIAS, nBias);
			CheckError("sampler");
		}
		if (g_GL.aSamplers[nStage] != n)
			glBindSampler(nStage, g_GL.aSamplers[nStage] = n);
	}

	// --- Buffers -----------------------------------------------------------

	// Binds it, sent whole when it has changed: vitaGL gives the draws already
	// made their old copy
	template <class T> void UseBuffer(T* p, GLenum Target)
	{
		const bool bNew = !p->m_nGLName;
		if (bNew)
			glGenBuffers(1, (GLuint*)&p->m_nGLName);
		glBindBuffer(Target, p->m_nGLName);
		if (!bNew && p->m_nDirtyLo >= p->m_nDirtyHi)
			return;
		glBufferData(Target, p->m_Desc.Size, p->m_pBits, (p->m_Desc.Usage & D3DUSAGE_DYNAMIC) ? GL_DYNAMIC_DRAW : GL_STATIC_DRAW);
		p->m_nDirtyLo = p->m_Desc.Size;
		p->m_nDirtyHi = 0;
		p->m_bDiscard = false;
		g_Sum.nBufBytes += p->m_Desc.Size;
		CheckError("buffer upload");
	}

	// --- Programs ----------------------------------------------------------

	GLuint Compile(GLenum Type, const std::string& sText)
	{
		GLuint n = glCreateShader(Type);
		const char* p = sText.c_str();
		glShaderSource(n, 1, &p, NULL);
		glCompileShader(n);
		GLint bOK = GL_FALSE;
		glGetShaderiv(n, GL_COMPILE_STATUS, &bOK);
		if (bOK)
			return n;
		char a[2048] = "";
		glGetShaderInfoLog(n, sizeof(a) - 1, NULL, a);
		fprintf(g_pLog, "%u did not compile:\n%s\n%s\n", g_nFrame, sText.c_str(), a);
		return 0;
	}

	GLShader* FindShader(IDirect3DDevice8* pDevice)
	{
		GLShader*& p = g_Shaders[nolf2_shader_hash(pDevice)];
		if (p)
			return p;
		p = new GLShader;
		const uint64_t nStart = Now();
		nolf2_shader_make(pDevice, p->Desc);
		p->nVS = Compile(GL_CG_VERTEX_SHADER_EXT, p->Desc.sVertex);
		p->nFS = Compile(GL_CG_FRAGMENT_SHADER_EXT, p->Desc.sFragment);
		p->bOK = p->nVS && p->nFS && p->Desc.nVC <= NOLF2_MAX_VC;
		const uint64_t nTime = Now() - nStart;
		g_Sum.nCompile += nTime;
		fprintf(g_pLog, "%u new shader %u: %s | %s | %.1f ms%s%s%s\n", g_nFrame, (unsigned)g_Shaders.size(),
			nolf2_shader_key(pDevice).c_str(), nolf2_pipeline_key(pDevice).c_str(), nTime / 1000.0f,
			p->bOK ? "" : " FAILED", p->Desc.sProblem.empty() ? "" : " NOT DONE: ", p->Desc.sProblem.c_str());
		p->Desc.sVertex.clear();
		p->Desc.sFragment.clear();
		fflush(g_pLog);
		return p;
	}

	DWORD BlendState(const DWORD* rs)
	{
		return (rs[D3DRS_ALPHABLENDENABLE] ? 1 | rs[D3DRS_SRCBLEND] << 4 | rs[D3DRS_DESTBLEND] << 8 | rs[D3DRS_BLENDOP] << 12 : 0)
			| (rs[D3DRS_COLORWRITEENABLE] & 15) << 16;
	}

	Program* FindProgram(IDirect3DDevice8* pDevice, DWORD nBlend)
	{
		GLShader* pShader = FindShader(pDevice);
		Program*& p = g_Programs[(uint64_t)(uintptr_t)pShader << 32 | nBlend];
		if (p)
			return p;
		p = new Program;
		p->pShader = pShader;
		p->nName = 0;
		p->bSet = false;
		if (!pShader->bOK)
			return p;
		const Nolf2Shader& d = pShader->Desc;
		p->aVC.resize(d.nVC * 4);
		GLuint n = glCreateProgram();
		glAttachShader(n, pShader->nVS);
		glAttachShader(n, pShader->nFS);
		for (UINT i = 0; i < d.nAttrs; ++i)
			glBindAttribLocation(n, i, d.aAttrs[i].pName);
		glLinkProgram(n);
		GLint bOK = GL_FALSE;
		glGetProgramiv(n, GL_LINK_STATUS, &bOK);
		CheckError("link");
		if (!bOK)
		{
			fprintf(g_pLog, "%u did not link: %s\n", g_nFrame, nolf2_shader_key(pDevice).c_str());
			return p;
		}
		p->nName = n;
		p->nVC = glGetUniformLocation(n, "vc");
		p->nFC = glGetUniformLocation(n, "fc");
		glUseProgram(n);
		g_GL.pProgram = p;
		for (UINT i = 0; i < NOLF2_D3D_STAGES; ++i)
			if (d.aStages[i].bSampled)
			{
				char a[4] = { 's', (char)('0' + i), 0, 0 };
				glUniform1i(glGetUniformLocation(n, a), i);
			}
		CheckError("program");
		return p;
	}

	// --- The fixed state ---------------------------------------------------

	void SetArea(IDirect3DDevice8* pDevice, bool bRHW)
	{
		const D3DVIEWPORT8& v = pDevice->m_State.Viewport;
		const LONG h = (LONG)pDevice->m_pTarget->m_Desc.Height;
		// A transformed vertex brings its own depth, not the viewport's range
		D3DVIEWPORT8 w = v;
		if (bRHW)
		{
			w.MinZ = 0.0f;
			w.MaxZ = 1.0f;
		}
		if (memcmp(&g_GL.Viewport, &w, sizeof(w)))
		{
			g_GL.Viewport = w;
			glViewport(v.X, h - (LONG)(v.Y + v.Height), v.Width, v.Height);
			glDepthRangef(w.MinZ, w.MaxZ);
		}
		// Direct3D clips to the viewport what GL lets out of it
		RECT r = { (LONG)v.X, (LONG)v.Y, (LONG)(v.X + v.Width), (LONG)(v.Y + v.Height) };
		if (memcmp(&g_GL.Scissor, &r, sizeof(r)))
		{
			g_GL.Scissor = r;
			glScissor(r.left, h - r.bottom, r.right - r.left, r.bottom - r.top);
		}
	}

	void Enable(GLenum n, bool b) { if (b) glEnable(n); else glDisable(n); }

	GLenum BlendFactor(DWORD n)
	{
		static const GLenum k_a[12] = { GL_ONE, GL_ZERO, GL_ONE, GL_SRC_COLOR, GL_ONE_MINUS_SRC_COLOR, GL_SRC_ALPHA,
			GL_ONE_MINUS_SRC_ALPHA, GL_DST_ALPHA, GL_ONE_MINUS_DST_ALPHA, GL_DST_COLOR, GL_ONE_MINUS_DST_COLOR, GL_SRC_ALPHA_SATURATE };
		return n < 12 ? k_a[n] : GL_ONE;
	}

	GLenum StencilOp(DWORD n)
	{
		static const GLenum k_a[9] = { GL_KEEP, GL_KEEP, GL_ZERO, GL_REPLACE, GL_INCR, GL_DECR, GL_INVERT, GL_INCR_WRAP, GL_DECR_WRAP };
		return n < 9 ? k_a[n] : GL_KEEP;
	}

	void SetFixed(const DWORD* rs, DWORD nBlend)
	{
		if (g_GL.nBlend != nBlend)
		{
			g_GL.nBlend = nBlend;
			Enable(GL_BLEND, nBlend & 1);
			if (nBlend & 1)
			{
				static const GLenum k_aOp[6] = { GL_FUNC_ADD, GL_FUNC_ADD, GL_FUNC_SUBTRACT, GL_FUNC_REVERSE_SUBTRACT, GL_MIN, GL_MAX };
				DWORD nSrc = rs[D3DRS_SRCBLEND], nDst = rs[D3DRS_DESTBLEND];
				if (nSrc == D3DBLEND_BOTHSRCALPHA) { nSrc = D3DBLEND_SRCALPHA; nDst = D3DBLEND_INVSRCALPHA; }
				if (nSrc == D3DBLEND_BOTHINVSRCALPHA) { nSrc = D3DBLEND_INVSRCALPHA; nDst = D3DBLEND_SRCALPHA; }
				glBlendFunc(BlendFactor(nSrc), BlendFactor(nDst));
				glBlendEquation(k_aOp[rs[D3DRS_BLENDOP] % 6]);
			}
			const DWORD m = nBlend >> 16;
			glColorMask(m & 1 ? GL_TRUE : GL_FALSE, m & 2 ? GL_TRUE : GL_FALSE, m & 4 ? GL_TRUE : GL_FALSE, m & 8 ? GL_TRUE : GL_FALSE);
		}
		const DWORD nDepth = rs[D3DRS_ZENABLE] ? 1 | (rs[D3DRS_ZWRITEENABLE] ? 2 : 0) | rs[D3DRS_ZFUNC] << 4 : 0;
		if (g_GL.nDepth != nDepth)
		{
			g_GL.nDepth = nDepth;
			Enable(GL_DEPTH_TEST, nDepth & 1);
			glDepthMask(nDepth & 2 ? GL_TRUE : GL_FALSE);
			if (nDepth)
				glDepthFunc(GL_NEVER + rs[D3DRS_ZFUNC] - 1);	// the same order
		}
		if (g_GL.nBias != rs[D3DRS_ZBIAS])
		{
			g_GL.nBias = rs[D3DRS_ZBIAS];
			Enable(GL_POLYGON_OFFSET_FILL, g_GL.nBias != 0);
			glPolygonOffset(-(float)g_GL.nBias, -(float)g_GL.nBias);
		}
		const DWORD nStencil = rs[D3DRS_STENCILENABLE] ? 1 | rs[D3DRS_STENCILFUNC] << 4 | rs[D3DRS_STENCILFAIL] << 8
			| rs[D3DRS_STENCILZFAIL] << 12 | rs[D3DRS_STENCILPASS] << 16 | (rs[D3DRS_STENCILREF] & 255) << 20 : 0;
		const DWORD nMask = (rs[D3DRS_STENCILMASK] & 255) | (rs[D3DRS_STENCILWRITEMASK] & 255) << 8;
		if (g_GL.nStencil != nStencil || (nStencil && g_GL.nStencilMask != nMask))
		{
			g_GL.nStencil = nStencil;
			g_GL.nStencilMask = nMask;
			Enable(GL_STENCIL_TEST, nStencil != 0);
			if (nStencil)
			{
				glStencilFunc(GL_NEVER + rs[D3DRS_STENCILFUNC] - 1, rs[D3DRS_STENCILREF] & 255, nMask & 255);
				glStencilOp(StencilOp(rs[D3DRS_STENCILFAIL]), StencilOp(rs[D3DRS_STENCILZFAIL]), StencilOp(rs[D3DRS_STENCILPASS]));
				glStencilMask(nMask >> 8);
			}
		}
		if (g_GL.nCull != rs[D3DRS_CULLMODE])
		{
			g_GL.nCull = rs[D3DRS_CULLMODE];
			Enable(GL_CULL_FACE, g_GL.nCull != D3DCULL_NONE);
			// The faces to drop are the ones wound the named way on the screen
			glFrontFace(g_GL.nCull == D3DCULL_CCW ? GL_CW : GL_CCW);
			glCullFace(GL_BACK);
		}
	}

	// --- Pictures ----------------------------------------------------------

	void Capture(UINT nFrame)
	{
		const UINT w = 960, h = 544;
		BYTE* p = (BYTE*)malloc(w * h * 4);
		if (!p)
			return;
		glReadPixels(0, 0, w, h, GL_RGBA, GL_UNSIGNED_BYTE, p);
		CheckError("capture");
		char a[32];
		snprintf(a, sizeof(a), "capture_%u.ppm", nFrame);
		if (FILE* f = fopen(a, "wb"))
		{
			fprintf(f, "P6 %u %u 255\n", w, h);
			for (UINT i = 0; i < w * h; ++i)
				memmove(p + i * 3, p + i * 4, 3);
			for (UINT y = h; y--; )		// GL's first row is the lowest
				fwrite(p + y * w * 3, 3, w, f);
			fclose(f);
			fprintf(g_pLog, "%u captured\n", nFrame);
			fflush(g_pLog);
		}
		free(p);
	}

	// Through the device as the engine draws. On a dark blue ground:
	// - a quad with red, green, blue and white corners (clockwise from the
	//   top left) from (100,100) to (400,300), wound clockwise as the culling
	//   Direct3D starts with wants;
	// - the same at (500,100) wound the other way: it must not show;
	// - a 2x2 texture (red, green / blue, half transparent white) from
	//   (100,350) to (228,478);
	// - a one pixel white frame around the screen's edge.
	void TestCard(IDirect3DDevice8* d)
	{
		struct V { float x, y, z, w; DWORD c; float u, v; };
		const DWORD FVF = D3DFVF_XYZRHW | D3DFVF_DIFFUSE | D3DFVF_TEX1;
		d->Clear(0, NULL, D3DCLEAR_TARGET | D3DCLEAR_ZBUFFER, 0xff102040, 1.0f, 0);
		d->SetVertexShader(FVF);
		d->SetTextureStageState(0, D3DTSS_COLOROP, D3DTOP_SELECTARG2);
		d->SetTextureStageState(0, D3DTSS_COLORARG2, D3DTA_DIFFUSE);
		const float z = 0.5f;
		V a[4] = { { 100, 100, z, 1, 0xffff0000, 0, 0 }, { 400, 100, z, 1, 0xff00ff00, 1, 0 },
			{ 400, 300, z, 1, 0xff0000ff, 1, 1 }, { 100, 300, z, 1, 0xffffffff, 0, 1 } };
		d->DrawPrimitiveUP(D3DPT_TRIANGLEFAN, 2, a, sizeof(V));
		V b[4] = { a[0], a[3], a[2], a[1] };
		for (int i = 0; i < 4; ++i)
			b[i].x += 400;
		d->DrawPrimitiveUP(D3DPT_TRIANGLEFAN, 2, b, sizeof(V));
		const struct { float x0, y0, x1, y1; } aEdge[4] = { { 0, 0, 960, 1 }, { 0, 543, 960, 544 }, { 0, 0, 1, 544 }, { 959, 0, 960, 544 } };
		for (int i = 0; i < 4; ++i)
		{
			// Direct3D 8 fills the pixels whose whole coordinates are inside
			const float x0 = aEdge[i].x0 - 0.5f, y0 = aEdge[i].y0 - 0.5f, x1 = aEdge[i].x1 - 0.5f, y1 = aEdge[i].y1 - 0.5f;
			V e[4] = { { x0, y0, z, 1, ~0u, 0, 0 }, { x1, y0, z, 1, ~0u, 0, 0 }, { x1, y1, z, 1, ~0u, 0, 0 }, { x0, y1, z, 1, ~0u, 0, 0 } };
			d->DrawPrimitiveUP(D3DPT_TRIANGLEFAN, 2, e, sizeof(V));
		}
		IDirect3DTexture8* t = NULL;
		D3DLOCKED_RECT r;
		if (d->CreateTexture(2, 2, 1, 0, D3DFMT_A4R4G4B4, D3DPOOL_MANAGED, &t) == D3D_OK && t->LockRect(0, &r, NULL, 0) == D3D_OK)
		{
			const WORD c[4] = { 0xff00, 0xf0f0, 0xf00f, 0x8fff };
			memcpy(r.pBits, c, 4);
			memcpy((BYTE*)r.pBits + r.Pitch, c + 2, 4);
			t->UnlockRect(0);
			d->SetTexture(0, t);
			d->SetTextureStageState(0, D3DTSS_COLOROP, D3DTOP_MODULATE);
			d->SetRenderState(D3DRS_ALPHABLENDENABLE, TRUE);
			d->SetRenderState(D3DRS_SRCBLEND, D3DBLEND_SRCALPHA);
			d->SetRenderState(D3DRS_DESTBLEND, D3DBLEND_INVSRCALPHA);
			V q[4] = { { 100, 350, z, 1, ~0u, 0, 0 }, { 228, 350, z, 1, ~0u, 1, 0 }, { 228, 478, z, 1, ~0u, 1, 1 }, { 100, 478, z, 1, ~0u, 0, 1 } };
			d->DrawPrimitiveUP(D3DPT_TRIANGLEFAN, 2, q, sizeof(V));
			d->SetTexture(0, NULL);
			t->Release();
		}
		Capture(0);
		vglSwapBuffers(GL_FALSE);
		// As the device was made
		D3DPRESENT_PARAMETERS PP = d->m_PP;
		d->Reset(&PP);
	}

	void LogMemory(const char* pWhen)
	{
		SceKernelFreeMemorySizeInfo m;
		memset(&m, 0, sizeof(m));
		m.size = sizeof(m);
		sceKernelGetFreeMemorySize(&m);
		nolf2_log("d3d8: free memory %s: main %d KB, video %d KB, contiguous %d KB", pWhen,
			m.size_user >> 10, m.size_cdram >> 10, m.size_phycont >> 10);
	}
}

bool nolf2_r_init(IDirect3DDevice8* pDevice)
{
	if (g_bInit)	// vitaGL starts once in a process
	{
		Lock l;
		ForgetState();
		return true;
	}
	g_pLog = fopen("d3d8.log", "w");
	if (!g_pLog)
		return false;
	sceKernelCreateLwMutex(&g_Mutex, "d3d8", SCE_KERNEL_MUTEX_ATTR_RECURSIVE, 0, NULL);
	Lock l;
	LogMemory("before vitaGL");
	vglSetShaderCachePath("ux0:data/nolf2/shader_cache");
	// 24 MB of main memory stay out of vitaGL's pools, for threads and the
	// system's libraries
	const GLboolean bOK = vglInitWithCustomThreshold(0, 960, 544, 24 * 1024 * 1024, 0, 0, 0, SCE_GXM_MULTISAMPLE_NONE);
	LogMemory("after vitaGL");
	// GL_TRUE means that it fell back to a smaller size
	nolf2_log("d3d8: vitaGL started (%d), vendor %s", (int)bOK, (const char*)glGetString(GL_VENDOR));
	vglWaitVblankStart(GL_TRUE);
	g_bInit = true;
	ForgetState();
	glEnable(GL_SCISSOR_TEST);
	CheckError("start");
	if (FILE* f = fopen("capture.txt", "r"))
	{
		unsigned n;
		while (fscanf(f, "%u", &n) == 1)
			g_Captures.insert(n);
		fclose(f);
	}
	if (g_Captures.count(0))
		TestCard(pDevice);
	return true;
}

void nolf2_r_term() {}

void nolf2_r_draw(IDirect3DDevice8* pDevice, const Nolf2D3DDraw& d)
{
	Lock l;
	const uint64_t nStart = Now();
	++g_Sum.nDraws;
	if (g_bTarget)
	{
		++g_Sum.nDropped;
		return;
	}
	const Nolf2D3DState& s = pDevice->m_State;
	const DWORD nBlend = BlendState(s.aRS);
	Program* p = FindProgram(pDevice, nBlend);
	if (!p->nName || !s.Viewport.Width || !s.Viewport.Height)
	{
		++g_Sum.nSkipped;
		return;
	}
	const Nolf2Shader& S = p->pShader->Desc;
	SetArea(pDevice, S.bRHW);
	SetFixed(s.aRS, nBlend);
	if (g_GL.pProgram != p)
	{
		g_GL.pProgram = p;
		glUseProgram(p->nName);
	}

	float aVC[NOLF2_MAX_VC][4], aFC[NOLF2_FC][4];
	nolf2_shader_vertex_constants(pDevice, S, aVC);
	nolf2_shader_fragment_constants(pDevice, aFC);
	if (S.nVC && (!p->bSet || memcmp(&p->aVC[0], aVC, S.nVC * 16)))
	{
		memcpy(&p->aVC[0], aVC, S.nVC * 16);
		glUniform4fv(p->nVC, S.nVC, &aVC[0][0]);
	}
	if (!p->bSet || memcmp(p->aFC, aFC, sizeof(aFC)))
	{
		memcpy(p->aFC, aFC, sizeof(aFC));
		glUniform4fv(p->nFC, NOLF2_FC, &aFC[0][0]);
	}
	p->bSet = true;

	for (UINT i = 0; i < NOLF2_D3D_STAGES; ++i)
		if (S.aStages[i].bSampled)
		{
			UseTexture(i, s.aTextures[i]);
			UseSampler(i, s.aTSS[i], S.aStages[i].bCube ? 1 : s.aTextures[i]->m_nLevels);
		}

	const BYTE* pVerts = (const BYTE*)d.pVerts;
	if (pVerts)
		glBindBuffer(GL_ARRAY_BUFFER, 0);
	else
		UseBuffer(s.aStreams[0].p, GL_ARRAY_BUFFER);
	const DWORD nAttrs = (1u << S.nAttrs) - 1;
	for (UINT i = 0; i < 16; ++i)
		if ((nAttrs ^ g_GL.nAttrs) >> i & 1)
		{
			if (nAttrs >> i & 1)
				glEnableVertexAttribArray(i);
			else
				glDisableVertexAttribArray(i);
		}
	g_GL.nAttrs = nAttrs;
	for (UINT i = 0; i < S.nAttrs; ++i)
	{
		const Nolf2Attr& a = S.aAttrs[i];
		glVertexAttribPointer(i, a.nSize, a.bColor ? GL_UNSIGNED_BYTE : GL_FLOAT, a.bColor ? GL_TRUE : GL_FALSE, d.nStride, pVerts + a.nOffset);
	}

	static const GLenum k_aMode[7] = { GL_POINTS, GL_POINTS, GL_LINES, GL_LINE_STRIP, GL_TRIANGLES, GL_TRIANGLE_STRIP, GL_TRIANGLE_FAN };
	const GLenum Mode = k_aMode[(UINT)d.Type % 7];
	const UINT nCount = nolf2_prim_verts(d.Type, d.nPrims);
	if (!d.bIndexed)
		glDrawArrays(Mode, d.nStart, nCount);
	else
	{
		// The index of a vertex past the last one an indexed draw reaches is
		// what vitaGL sizes its copy of given vertices by
		if (d.pIndices)
			glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, 0);
		else
			UseBuffer(s.pIndices, GL_ELEMENT_ARRAY_BUFFER);
		const BYTE* pIndices = d.pIndices ? (const BYTE*)d.pIndices : (const BYTE*)(uintptr_t)(d.nStart * 2);
		glDrawRangeElementsBaseVertex(Mode, d.nMin, d.nMin + d.nVerts - 1, nCount, GL_UNSIGNED_SHORT, (void*)pIndices, d.pVerts ? 0 : s.nBaseVertex);
	}
	CheckError("draw");
	g_Sum.nDraw += Now() - nStart;
}

void nolf2_r_clear(IDirect3DDevice8* pDevice, DWORD nRects, const D3DRECT* pRects, DWORD Flags, D3DCOLOR Color, float Z, DWORD Stencil)
{
	Lock l;
	if (g_bTarget)
		return;
	GLbitfield n = 0;
	if (Flags & D3DCLEAR_TARGET)
	{
		n |= GL_COLOR_BUFFER_BIT;
		glClearColor(((Color >> 16) & 255) / 255.0f, ((Color >> 8) & 255) / 255.0f, (Color & 255) / 255.0f, (Color >> 24) / 255.0f);
	}
	if (Flags & D3DCLEAR_ZBUFFER)
	{
		n |= GL_DEPTH_BUFFER_BIT;
		glClearDepthf(Z);
		glDepthMask(GL_TRUE);
		g_GL.nDepth = ~0u;
	}
	if (Flags & D3DCLEAR_STENCIL)
	{
		n |= GL_STENCIL_BUFFER_BIT;
		glClearStencil(Stencil & 255);
		glStencilMask(255);
		g_GL.nStencil = ~0u;
	}
	SetArea(pDevice, false);
	if (!nRects || !pRects)
		glClear(n);
	else
	{
		const RECT v = g_GL.Scissor;
		const LONG h = (LONG)pDevice->m_pTarget->m_Desc.Height;
		for (DWORD i = 0; i < nRects; ++i)
		{
			const LONG x1 = pRects[i].x1 > v.left ? pRects[i].x1 : v.left, y1 = pRects[i].y1 > v.top ? pRects[i].y1 : v.top;
			const LONG x2 = pRects[i].x2 < v.right ? pRects[i].x2 : v.right, y2 = pRects[i].y2 < v.bottom ? pRects[i].y2 : v.bottom;
			if (x1 >= x2 || y1 >= y2)
				continue;
			glScissor(x1, h - y2, x2 - x1, y2 - y1);
			glClear(n);
		}
		glScissor(v.left, h - v.bottom, v.right - v.left, v.bottom - v.top);
	}
	CheckError("clear");
}

void nolf2_r_set_target(IDirect3DDevice8* pDevice)
{
	Lock l;
	g_bTarget = pDevice->m_pTarget != pDevice->m_pBack;
	static bool s_bLogged;
	if (g_bTarget && !s_bLogged)
	{
		s_bLogged = true;
		fprintf(g_pLog, "%u render target %ux%u: its draws are dropped\n", g_nFrame,
			pDevice->m_pTarget->m_Desc.Width, pDevice->m_pTarget->m_Desc.Height);
	}
}

void nolf2_r_present(IDirect3DDevice8*)
{
	Lock l;
	++g_nFrame;
	if (g_Captures.count(g_nFrame))
		Capture(g_nFrame);
	const uint64_t nStart = Now();
	vglSwapBuffers(GL_FALSE);
	if (!g_FreeTextures.empty())
	{
		glDeleteTextures((GLsizei)g_FreeTextures.size(), &g_FreeTextures[0]);
		g_FreeTextures.clear();
		// A name may come back for another texture
		memset(g_GL.aTextures, 0xff, sizeof(g_GL.aTextures));
	}
	if (!g_FreeBuffers.empty())
	{
		glDeleteBuffers((GLsizei)g_FreeBuffers.size(), &g_FreeBuffers[0]);
		g_FreeBuffers.clear();
	}
	CheckError("present");
	g_Sum.nPresent += Now() - nStart;
	if (g_nFrame % k_nReport)
		return;
	const float f = 1.0f / k_nReport;
	fprintf(g_pLog, "%u per frame: draws %.0f (dropped %.0f, skipped %.0f) in %.2f ms, present %.2f ms, compiling %.2f ms,"
		" KB: tex %.1f buffers %.1f | programs %u, samplers %u, free KB: video %u, main %u, contiguous %u\n",
		g_nFrame, g_Sum.nDraws * f, g_Sum.nDropped * f, g_Sum.nSkipped * f, g_Sum.nDraw * f / 1000, g_Sum.nPresent * f / 1000,
		g_Sum.nCompile * f / 1000, g_Sum.nTexBytes * f / 1024, g_Sum.nBufBytes * f / 1024, (unsigned)g_Programs.size(), (unsigned)g_Samplers.size(),
		(unsigned)(vglMemFree(VGL_MEM_VRAM) >> 10), (unsigned)(vglMemFree(VGL_MEM_RAM) >> 10), (unsigned)(vglMemFree(VGL_MEM_PHYCONT) >> 10));
	memset(&g_Sum, 0, sizeof(g_Sum));	// no flush: the card takes longer than a frame
}

void nolf2_r_locked(D3DRESOURCETYPE, UINT) {}

void nolf2_r_free_texture(IDirect3DBaseTexture8* p)
{
	const DWORD n = p->m_Type == D3DRTYPE_CUBETEXTURE ? ((IDirect3DCubeTexture8*)p)->m_nGLName : ((IDirect3DTexture8*)p)->m_nGLName;
	if (!n)
		return;
	Lock l;
	g_FreeTextures.push_back(n);
}

void nolf2_r_free_buffer(D3DRESOURCETYPE, DWORD nGLName)
{
	if (!nGLName)
		return;
	Lock l;
	g_FreeBuffers.push_back(nGLName);
}
