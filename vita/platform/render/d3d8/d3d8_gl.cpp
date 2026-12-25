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
// - All the GL calls are on one thread of their own, on its own core. The
//   entry points (nolf2_r_*) read the device's state and what is dirty and
//   write commands to a ring; nothing the game may change or free meanwhile
//   is read by the drawing thread: bits and vertices are copied. The game is
//   at most a whole frame ahead.
// - Between the two, on a third core, a thread keeps a copy of the device's
//   state (a draw carries what has changed), finds each draw's program and
//   works out its constants. It writes them into the draw's own command, so
//   the drawing thread follows it along the same ring.
// - vitaGL's collector is on the fourth core, with CapUnlocker.
// - Every entry point takes one lock: the loading screen draws from its own
//   thread. The other two threads never take it.
// - Freed objects are deleted at the next present.
//
// - A texture made to be drawn to has a framebuffer of vitaGL's. Going to it
//   and back splits the frame into scenes, and on the Vita the depth of the
//   screen is lost between two unless it is stored and loaded again: only
//   when asked (nolf2_r_keep_depth), as it costs memory traffic.
//
// d3d8.log: each new shader, GL errors, and the means of every 120 frames.
// capture.txt in the data folder lists frame numbers: each one's picture is
// written to capture_N.ppm. Number 0 is a test card drawn when the device is
// made.
// ----------------------------------------------------------------------------

#include "d3d8_shader.h"
#include "nolf2_job.h"
#include "nolf2_prof.h"

#include <limits.h>
#include <psp2/gxm.h>
#include <psp2/kernel/processmgr.h>
#include <psp2/kernel/sysmem.h>
#include <psp2/kernel/threadmgr.h>
#include <vitaGL.h>
#define XXH_INLINE_ALL
#include "utils/xxhash_utils.h"	// vitaGL's, to know its files
#undef XXH_INLINE_ALL
extern "C" SceGxmContext* gxm_context;	// vitaGL's

#include <atomic>
#include <malloc.h>
#include <map>
#include <math.h>
#include <set>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unordered_map>
#include <vector>

extern bool g_bNolf2FourthCore;	// vita_main.cpp
extern "C" bool nolf2_movies_planned(void);	// bink_vita.cpp
extern "C" const uint32_t nolf2_ready[];	// d3d8_ready.bin, see Compile

extern "C" int g_nNolf2Shot;	// win32_misc.cpp

namespace
{
	SceKernelLwMutexWork g_Mutex __attribute__((aligned(8)));

	struct Lock
	{
		Lock() { sceKernelLockLwMutex(&g_Mutex, 1, NULL); }
		~Lock() { sceKernelUnlockLwMutex(&g_Mutex, 1); }
	};

	// The preparing thread makes the description, the drawing thread the rest
	struct GLShader
	{
		Nolf2Shader Desc;
		std::string sKey;
		GLuint nVS, nFS;
		bool bMade, bOK;
	};

	struct Program
	{
		GLShader* pShader;
		// The preparing thread's: the constants last sent
		bool bSet;
		UINT nVCAge, nFCAge;	// the states' they come from
		std::vector<float> aVC;
		float aFC[NOLF2_MAX_FC][4];
		std::string sState;	// see Describe; for the drawing thread, to save
		UINT nLevel;	// g_nLevel as last asked for
		// The drawing thread's
		bool bMade;
		GLuint nName;	// 0: did not compile
		GLint nVC, nFC;
	};

	// What a resource's m_nGLName points to; the name is the drawing thread's
	struct GLObject { GLuint nName, nFramebuffer; };

	typedef std::map<DWORD, GLShader*> ShaderMap;
	typedef std::map<uint64_t, Program*> ProgramMap;
	ShaderMap g_Shaders;	// the preparing thread's
	ProgramMap g_Programs;	// the preparing thread's
	std::map<DWORD, GLuint> g_Samplers;
	std::vector<GLObject*> g_FreeTextures, g_FreeBuffers;
	std::set<UINT> g_Captures;
	FILE* g_pLog;
	UINT g_nFrame, g_nErrors;	// the drawing thread's
	UINT g_nGameFrame;
	bool g_bInit, g_bDrop;	// g_bDrop: the target has no texture to draw to

	// Means for the log: the game's side and the drawing thread's
	struct GameCounts { UINT nMore, nDraws, nDropped, nSkipped, nTargets, nPS; uint64_t nRecord, nWait; } g_Game;
	struct Counts { UINT nSkipped, nTexBytes, nBufBytes; uint64_t nDraw, nUpload, nPresent, nCompile, nIdle; } g_Sum;
	const UINT k_nReport = 120;

	// The GL state as last set, so as not to set it again; ~0 is unknown
	struct
	{
		Program* pProgram;
		DWORD nBlend, nDepth, nBias, nStencil, nStencilMask, nCull, nAttrs;
		D3DVIEWPORT8 Viewport;
		RECT Scissor;
		GLuint aTextures[NOLF2_D3D_STAGES], aSamplers[NOLF2_D3D_STAGES];
		DWORD aSamplerKeys[NOLF2_D3D_STAGES];
		// The attributes' pointers, into nVB; nPointers 0 is unknown
		DWORD aPointers[16];	// AttrKey
		UINT nPointers, nStride;
		GLuint nVB;
	} g_GL;

	UINT g_nKept, g_nKeptWrong;	// CheckPointers

	uint64_t Now() { return sceKernelGetProcessTimeWide(); }

	void CheckError(const char* pWhere)
	{
		GLenum n = glGetError();
		if (n != GL_NO_ERROR && g_nErrors++ < 40)
			fprintf(g_pLog, "%u GL error %x: %s\n", g_nFrame, (unsigned)n, pWhere);
	}

	DWORD AttrKey(const Nolf2Attr& a) { return a.nOffset << 8 | a.nSize << 1 | (a.bColor ? 1 : 0); }

	bool HasPointers(const Nolf2Shader& S, GLuint nVB, UINT nStride)
	{
		if (g_GL.nPointers != S.nAttrs || g_GL.nVB != nVB || g_GL.nStride != nStride)
			return false;
		for (UINT i = 0; i < S.nAttrs; ++i)
			if (g_GL.aPointers[i] != AttrKey(S.aAttrs[i]))
				return false;
		return true;
	}

	void ForgetState()
	{
		memset(&g_GL, 0xff, sizeof(g_GL));
		g_GL.pProgram = NULL;
		g_GL.nAttrs = 0;
		g_GL.nPointers = 0;
		for (GLuint i = 0; i < 16; ++i)
			glDisableVertexAttribArray(i);
	}

	// --- The ring ----------------------------------------------------------

	enum CmdType { CMD_SKIP, CMD_CALL, CMD_TEXTURE, CMD_BUFFER, CMD_DRAW, CMD_MORE, CMD_CLEAR, CMD_TARGET, CMD_PRESENT, CMD_FREE_TEXTURE, CMD_FREE_BUFFER };
	struct Cmd { DWORD nType, nSize; };
	// Runs a function there
	struct CmdCall : Cmd { void (*pfn)(void*); void* pArg; };
	// Every level's bits, or the six faces', one after the other
	struct CmdTexture : Cmd { GLObject* pObject; D3DFORMAT Format; UINT nWidth, nHeight, nLevels, nBytes; bool bCube, bTarget; BYTE* pHeap; };
	struct CmdTarget : Cmd { GLObject* pObject; };	// NULL: the back buffer
	struct CmdBuffer : Cmd { GLObject* pObject; UINT nOffset, nBytes; bool bPiece, bIndices, bDynamic; BYTE* pHeap; };
	// Then the vertices and indices given, and the state that has changed:
	// nRS, nTSS, nMatrices and nLights times a word that says which and the
	// value, the material and the pixel shader's first four constants
	struct CmdDraw : Cmd
	{
		// The game's
		DWORD nFVF, nPixelShader, nCheck;	// nCheck: of the state, 0 if not asked
		BYTE aTexKind[NOLF2_D3D_STAGES], aLevels[NOLF2_D3D_STAGES];
		DWORD aLightOn[NOLF2_D3D_LIGHTS / 32];
		UINT nState, nRS, nTSS, nMatrices, nLights;	// nState: where in what follows
		bool bMaterial, bOpaque, bNoDepth;	// the target has no alpha; no depth buffer
		// The preparing thread's, until the next mark
		Program* pProgram;	// NULL: not drawn
		const float* pConstants;
		UINT nConstantsEnd;
		DWORD nBlend, nDepth, nBias, nStencil, nStencilMask, nCull;
		D3DVIEWPORT8 Viewport;
		UINT nTargetHeight;
		short aRegion[4];	// nolf2_r_region: first and last pixels; aRegion[2] < 0: none
		struct { GLObject* pObject; DWORD nSampler; } aStages[NOLF2_D3D_STAGES];
		GLObject *pVB, *pIB;
		GLenum Mode;
		UINT nStart, nCount, nMin, nVerts, nBase, nStride, nVertBytes;
		bool bVC, bFC;
		// The game's, with the targets, the objects and the viewport above
		bool bIndexed, bVerts, bIndices;
		BYTE* pHeap;	// the vertices and indices, if many
	};
	// The draw before it once more, with other indices of the same buffer
	struct CmdMore : Cmd { UINT nStart, nCount; DWORD nCheck; };
	struct CmdClear : Cmd { DWORD nRects, nFlags; D3DCOLOR Color; float fZ; DWORD nStencil; D3DVIEWPORT8 Viewport; UINT nTargetHeight; };
	struct CmdPresent : Cmd { UINT nFrame; bool bCapture, bReport; UINT nPrograms; uint64_t nPrepare; GameCounts Game; UINT nStateErrors; UINT aProf[NOLF2_PROF_COUNT], aFx[NOLF2_PROF_FXTYPES], nStolen, nJobs; };
	struct CmdFree : Cmd { GLObject* pObject; };

	const UINT k_nRing = 4 * 1024 * 1024;		// a power of two
	const UINT k_nInline = 64 * 1024;			// larger data goes to the heap
	const UINT k_nMaxHeap = 8 * 1024 * 1024;	// ... and waits there up to this
	BYTE* g_pRing;
	// Counts of bytes, not wrapped to the ring's size
	UINT g_nWrite;	// the game's; seen by the next thread once published
	std::atomic<UINT> g_nRead(0), g_nHeap(0);
	SceUID g_Done, g_Frames;
	UINT g_nUnpublished;

	// How far a thread may read the ring; the thread before it says so
	struct Gate
	{
		std::atomic<UINT> nTo;
		std::atomic<bool> bSleeping;
		SceUID Wake;

		void Open(UINT n)
		{
			nTo.store(n);
			if (bSleeping.exchange(false))
				sceKernelSignalSema(Wake, 1);
		}
		// Sleeps if there is nothing past n; a signal too many only comes back
		void Wait(UINT n)
		{
			bSleeping.store(true);
			if (n == nTo.load())
				sceKernelWaitSema(Wake, 1, NULL);
			bSleeping.store(false);
		}
	} g_ToPrepare, g_ToDraw;

	void Publish()
	{
		g_nUnpublished = 0;
		g_ToPrepare.Open(g_nWrite);
	}

	template <class T> T* Push(CmdType Type, UINT nExtra = 0)
	{
		const UINT nSize = (sizeof(T) + nExtra + 15) & ~15u;
		const UINT nAt = g_nWrite & (k_nRing - 1);
		const UINT nPad = nAt + nSize > k_nRing ? k_nRing - nAt : 0;
		if (g_nWrite + nPad + nSize - g_nRead.load() > k_nRing)
		{
			const uint64_t nStart = Now();
			Publish();
			while (g_nWrite + nPad + nSize - g_nRead.load() > k_nRing)
				sceKernelDelayThread(100);
			g_Game.nWait += Now() - nStart;
		}
		if (nPad)
		{
			Cmd* c = (Cmd*)(g_pRing + nAt);
			c->nType = CMD_SKIP;
			c->nSize = nPad;
			g_nWrite += nPad;
		}
		T* c = (T*)(g_pRing + (g_nWrite & (k_nRing - 1)));
		c->nType = Type;
		c->nSize = nSize;
		g_nWrite += nSize;
		return c;	// filled before the next Publish
	}

	void Done(void*) { sceKernelSignalSema(g_Done, 1); }

	// Runs pfn on the drawing thread, after all before it, and waits for it
	void Run(void (*pfn)(void*), void* pArg)
	{
		const uint64_t nStart = Now();
		if (pfn)
		{
			CmdCall* c = Push<CmdCall>(CMD_CALL);
			c->pfn = pfn;
			c->pArg = pArg;
		}
		CmdCall* c = Push<CmdCall>(CMD_CALL);
		c->pfn = Done;
		c->pArg = NULL;
		Publish();
		sceKernelWaitSema(g_Done, 1, NULL);
		g_Game.nWait += Now() - nStart;
	}

	void AtExit()
	{
		Lock l;
		Run(NULL, NULL);
	}

	// Memory for a command's data; FreeHeap is the drawing thread's
	BYTE* AllocHeap(UINT n)
	{
		if (g_nHeap.load() + n > k_nMaxHeap)
			Run(NULL, NULL);
		BYTE* p = (BYTE*)malloc(n);
		if (!p)
		{
			Run(NULL, NULL);
			p = (BYTE*)malloc(n);
		}
		if (p)
			g_nHeap += n;
		else
			nolf2_log("d3d8: no memory for %u bytes of a draw", n);
		return p;
	}

	void FreeHeap(BYTE* p, UINT n)
	{
		if (!p)
			return;
		free(p);
		g_nHeap -= n;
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
		case D3DFMT_V8U8: case D3DFMT_X8L8V8U8:
		case D3DFMT_A8R8G8B8: case D3DFMT_X8R8G8B8: n = { GL_BGRA, GL_BGRA, GL_UNSIGNED_BYTE }; return true;
		case D3DFMT_R5G6B5: n = { GL_RGB, GL_RGB, GL_UNSIGNED_SHORT_5_6_5 }; return true;
		case D3DFMT_A1R5G5B5: case D3DFMT_X1R5G5B5: n = { GL_RGBA, GL_RGBA, GL_UNSIGNED_SHORT_5_5_5_1 }; return true;
		case D3DFMT_A4R4G4B4: n = { GL_RGBA, GL_RGBA, GL_UNSIGNED_SHORT_4_4_4_4 }; return true;
		default: return false;
		}
	}

	// A level's bits as the GPU stores them, in Temp when they differ from
	// the ones Direct3D keeps
	const BYTE* NativeBits(DWORD Fmt, UINT nPixels, UINT nSize, const BYTE* pBits, std::vector<BYTE>& Temp)
	{
		g_Sum.nTexBytes += nSize;
		// Bump maps as the shaders want them: u in blue and v in green with 128
		// added, luminance in red
		if (Fmt == D3DFMT_V8U8 || Fmt == D3DFMT_X8L8V8U8)
		{
			Temp.resize(nPixels * 4);
			DWORD* pTo = (DWORD*)&Temp[0];
			for (UINT i = 0; i < nPixels; ++i)
				pTo[i] = ((Fmt == D3DFMT_V8U8 ? (DWORD)((const WORD*)pBits)[i] : ((const DWORD*)pBits)[i]) ^ 0x8080) | 0xff000000u;
			return &Temp[0];
		}
		if (Fmt == D3DFMT_X8R8G8B8)
		{
			Temp.resize(nSize);
			const DWORD* pFrom = (const DWORD*)pBits;
			DWORD* pTo = (DWORD*)&Temp[0];
			for (UINT i = 0; i < nPixels; ++i)
				pTo[i] = pFrom[i] | 0xff000000u;
			return &Temp[0];
		}
		if (Fmt == D3DFMT_X1R5G5B5 || Fmt == D3DFMT_A1R5G5B5 || Fmt == D3DFMT_A4R4G4B4)
		{
			Temp.resize(nSize);
			const WORD* pFrom = (const WORD*)pBits;
			WORD* pTo = (WORD*)&Temp[0];
			for (UINT i = 0; i < nPixels; ++i)
				pTo[i] = Fmt == D3DFMT_A4R4G4B4 ? (WORD)(pFrom[i] << 4 | pFrom[i] >> 12)
					: (WORD)(pFrom[i] << 1 | (Fmt == D3DFMT_X1R5G5B5 ? 1 : pFrom[i] >> 15));
			return &Temp[0];
		}
		return pBits;
	}

	// The compressed blocks in the order sceGxm wants a swizzled texture's
	// (x in the odd bits, y in the even ones, a square tile after the other).
	// Written from the first to the last: the GPU's memory isn't cached, and
	// a texture seen for the first time can't take half a frame
	template <typename T>
	void SwizzleBlocks(T* pTo, const T* pFrom, UINT w, UINT h)
	{
		static const struct Even	// the even bits of a byte, together
		{
			BYTE a[256];
			Even()
			{
				for (UINT i = 0; i < 256; ++i)
					a[i] = (BYTE)((i & 1) | (i >> 1 & 2) | (i >> 2 & 4) | (i >> 3 & 8));
			}
		} s_Even;
		const BYTE* a = s_Even.a;
		const UINT t = w < h ? w : h;
		for (UINT y0 = 0; y0 < h; y0 += t)
			for (UINT x0 = 0; x0 < w; x0 += t)
			{
				const T* pTile = pFrom + y0 * w + x0;
				if (t == 1)
				{
					*pTo++ = *pTile;
					continue;
				}
				for (UINT n = 0; n < t * t; n += 4, pTo += 4)
				{
					const UINT x = a[n >> 1 & 255] | a[n >> 9 & 255] << 4, y = a[n & 255] | a[n >> 8 & 255] << 4;
					const T* p = pTile + y * w + x;
					pTo[0] = p[0];
					pTo[1] = p[w];
					pTo[2] = p[1];
					pTo[3] = p[w + 1];
				}
			}
	}

	void Swizzle(BYTE* pTo, const BYTE* pFrom, UINT w, UINT h, UINT nBytes)
	{
		struct Block8 { DWORD a[2]; };
		struct Block16 { DWORD a[4]; };
		const UINT t = w < h ? w : h;
		if (!((w & (w - 1)) | (h & (h - 1))) && t <= 256 && !(((uintptr_t)pTo | (uintptr_t)pFrom) & 3))
		{
			if (nBytes == 8)
				return SwizzleBlocks((Block8*)pTo, (const Block8*)pFrom, w, h);
			if (nBytes == 16)
				return SwizzleBlocks((Block16*)pTo, (const Block16*)pFrom, w, h);
		}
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
	void Upload(const CmdTexture& t, const BYTE* pBits)
	{
		Native n;
		if (!FindNative(t.Format, n))
		{
			if (g_nErrors++ < 40)
				fprintf(g_pLog, "%u texture format %x not drawn\n", g_nFrame, (unsigned)t.Format);
			return;
		}
		if ((t.nWidth & (t.nWidth - 1)) | (t.nHeight & (t.nHeight - 1)))
			if (t.nLevels > 1 && g_nErrors++ < 40)
				fprintf(g_pLog, "%u texture %ux%u with levels\n", g_nFrame, t.nWidth, t.nHeight);
		struct { UINT w, h, nSize; const BYTE* pBits; } aLevels[16];
		for (UINT i = 0; i < t.nLevels; ++i)
		{
			const UINT w = t.nWidth >> i ? t.nWidth >> i : 1, h = t.nHeight >> i ? t.nHeight >> i : 1;
			aLevels[i] = { w, h, nolf2_fmt_pitch(t.Format, w) * nolf2_fmt_rows(t.Format, h), pBits };
			pBits += aLevels[i].nSize;
		}
		std::vector<BYTE> Temp;
		const UINT nBytes = t.Format == D3DFMT_V8U8 ? 4 : nolf2_fmt_bytes(t.Format);	// the GPU's
		if (!n.Type)
		{
			glCompressedTexImage2D(GL_TEXTURE_2D, 0, n.Internal, t.nWidth, t.nHeight, 0, aLevels[0].nSize, NULL);
			if (t.nLevels > 1)
			{
				const UINT i = t.nLevels - 1;
				glCompressedTexImage2D(GL_TEXTURE_2D, i, n.Internal, aLevels[i].w, aLevels[i].h, 0, aLevels[i].nSize, NULL);
			}
			if (BYTE* pTo = (BYTE*)vglGetTexDataPointer(GL_TEXTURE_2D))
				for (UINT i = 0; i < t.nLevels; ++i)
				{
					Swizzle(pTo, aLevels[i].pBits, (aLevels[i].w + 3) / 4, (aLevels[i].h + 3) / 4, nBytes);
					pTo += aLevels[i].nSize;
					g_Sum.nTexBytes += aLevels[i].nSize;
				}
		}
		else
		{
			// vitaGL counts the levels until one side is a pixel
			UINT nLevels = 1;
			while (nLevels < t.nLevels && (t.nWidth >> nLevels) && (t.nHeight >> nLevels))
				++nLevels;
			for (UINT i = 0; i < nLevels; ++i)
				glTexImage2D(GL_TEXTURE_2D, i, n.Internal, aLevels[i].w, aLevels[i].h, 0, n.Format, n.Type,
					NativeBits(t.Format, aLevels[i].w * aLevels[i].h, aLevels[i].nSize, aLevels[i].pBits, Temp));
			if (nLevels > 1)
			{
				sceGxmTransferFinish();	// its own levels
				BYTE* pTo = (BYTE*)vglGetTexDataPointer(GL_TEXTURE_2D);
				for (UINT i = 0; pTo && i < nLevels; ++i)
				{
					const UINT w = aLevels[i].w, h = aLevels[i].h, nPitch = (w < 8 ? 8 : w) * nBytes;
					if (i)
					{
						const BYTE* pFrom = NativeBits(t.Format, w * h, aLevels[i].nSize, aLevels[i].pBits, Temp);
						for (UINT y = 0; y < h; ++y)
							memcpy(pTo + y * nPitch, pFrom + y * w * nBytes, w * nBytes);
					}
					pTo += nPitch * h;
				}
			}
		}
		CheckError("texture upload");
	}

	// vitaGL has no mipmaps for cubes
	void UploadCube(const CmdTexture& t, const BYTE* pBits)
	{
		Native n;
		if (!FindNative(t.Format, n))
			return;
		std::vector<BYTE> Temp;
		std::vector<DWORD> Turned;
		const UINT nSize = t.nBytes / 6;
		for (int f = 0; f < 6; ++f, pBits += nSize)
		{
			const GLenum Target = GL_TEXTURE_CUBE_MAP_POSITIVE_X + f;
			const BYTE* p = NativeBits(t.Format, t.nWidth * t.nHeight, nSize, pBits, Temp);
			// ... nor blue first in theirs
			if (n.Format == GL_BGRA)
			{
				Turned.resize(t.nWidth * t.nHeight);
				for (UINT i = 0; i < t.nWidth * t.nHeight; ++i)
				{
					const DWORD c = ((const DWORD*)p)[i];
					Turned[i] = (c & 0xff00ff00) | (c >> 16 & 255) | (c & 255) << 16;
				}
				glTexImage2D(Target, 0, GL_RGBA, t.nWidth, t.nHeight, 0, GL_RGBA, GL_UNSIGNED_BYTE, &Turned[0]);
			}
			else if (!n.Type)
				glCompressedTexImage2D(Target, 0, n.Internal, t.nWidth, t.nHeight, 0, nSize, p);
			else
				glTexImage2D(Target, 0, n.Internal, t.nWidth, t.nHeight, 0, n.Format, n.Type, p);
		}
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

	void DoTexture(const CmdTexture& t)
	{
		if (!t.pObject->nName)
			glGenTextures(1, &t.pObject->nName);
		BindTexture(0, t.bCube ? GL_TEXTURE_CUBE_MAP : GL_TEXTURE_2D, t.pObject->nName);
		glActiveTexture(GL_TEXTURE0);
		if (t.bTarget)
		{
			glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, t.nWidth, t.nHeight, 0, GL_RGBA, GL_UNSIGNED_BYTE, NULL);
			glGenFramebuffers(1, &t.pObject->nFramebuffer);
			glNamedFramebufferTexture2D(t.pObject->nFramebuffer, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, t.pObject->nName, 0);
			CheckError("target");
			fprintf(g_pLog, "%u target %ux%u format %x\n", g_nFrame, t.nWidth, t.nHeight, (unsigned)t.Format);
			return;
		}
		if (t.bCube)
			UploadCube(t, t.pHeap);
		else
			Upload(t, t.pHeap);
		FreeHeap(t.pHeap, t.nBytes);
	}

	// A texture to draw to: its memory and its framebuffer. What Direct3D
	// keeps in main memory for it is never read.
	GLObject* SendTarget(IDirect3DTexture8* t)
	{
		if (!t->m_nGLName)
		{
			const D3DSURFACE_DESC& d = t->m_aLevels[0]->m_Desc;
			t->m_nGLName = (DWORD)(uintptr_t)new GLObject();
			CmdTexture* m = Push<CmdTexture>(CMD_TEXTURE);
			m->pObject = (GLObject*)(uintptr_t)t->m_nGLName;
			m->Format = d.Format;
			m->nWidth = d.Width;
			m->nHeight = d.Height;
			m->nLevels = 1;
			m->nBytes = 0;
			m->bCube = false;
			m->bTarget = true;
			m->pHeap = NULL;
		}
		return (GLObject*)(uintptr_t)t->m_nGLName;
	}

	// The game's side: sends the bits if they are new; false: no memory
	bool SendTexture(IDirect3DBaseTexture8* p)
	{
		if (!p->m_bNew)
			return true;
		const bool bCube = p->m_Type == D3DRTYPE_CUBETEXTURE;
		IDirect3DTexture8* t = (IDirect3DTexture8*)p;
		IDirect3DCubeTexture8* c = (IDirect3DCubeTexture8*)p;
		if (!bCube && (t->m_aLevels[0]->m_Desc.Usage & D3DUSAGE_RENDERTARGET))
			return SendTarget(t) != NULL;
		p->m_bNew = false;	// first: another thread may write meanwhile
		DWORD& nObject = bCube ? c->m_nGLName : t->m_nGLName;
		const UINT nSurfaces = bCube ? 6 : t->m_nLevels;
		bool bDirty = !nObject;
		UINT nBytes = 0;
		for (UINT i = 0; i < nSurfaces; ++i)
		{
			const IDirect3DSurface8* l = bCube ? c->m_aFaces[i][0] : t->m_aLevels[i];
			bDirty |= l->m_bDirty;
			nBytes += l->m_Desc.Size;
		}
		if (!bDirty)
			return true;
		BYTE* pBits = AllocHeap(nBytes);
		if (!pBits)
		{
			p->m_bNew = true;
			return false;
		}
		if (!nObject)
			nObject = (DWORD)(uintptr_t)new GLObject();
		const D3DSURFACE_DESC& d = (bCube ? c->m_aFaces[0][0] : t->m_aLevels[0])->m_Desc;
		CmdTexture* m = Push<CmdTexture>(CMD_TEXTURE);
		m->pObject = (GLObject*)(uintptr_t)nObject;
		m->Format = d.Format;
		m->nWidth = d.Width;
		m->nHeight = d.Height;
		m->nLevels = bCube ? 1 : t->m_nLevels;
		m->nBytes = nBytes;
		m->bCube = bCube;
		m->bTarget = false;
		m->pHeap = pBits;
		for (UINT i = 0; i < nSurfaces; ++i)
		{
			IDirect3DSurface8* l = bCube ? c->m_aFaces[i][0] : t->m_aLevels[i];
			l->m_bDirty = false;	// first: another thread may write meanwhile
			if (l->m_pBits)
				memcpy(pBits, l->m_pBits, l->m_Desc.Size);
			else
				memset(pBits, 0, l->m_Desc.Size);
			pBits += l->m_Desc.Size;
		}
		return true;
	}

	DWORD SamplerKey(const DWORD* t, UINT nLevels)
	{
		float fBias;
		memcpy(&fBias, &t[D3DTSS_MIPMAPLODBIAS], sizeof(fBias));
		int nBias = (int)floorf(fBias * 8.0f + 0.5f);	// sceGxm's step is an eighth
		nBias = nBias < -31 ? -31 : nBias > 32 ? 32 : nBias;
		const DWORD nMip = nLevels > 1 ? t[D3DTSS_MIPFILTER] : 0;
		const bool bMin = t[D3DTSS_MINFILTER] > D3DTEXF_POINT, bMag = t[D3DTSS_MAGFILTER] > D3DTEXF_POINT;
		return t[D3DTSS_ADDRESSU] | t[D3DTSS_ADDRESSV] << 4 | nMip << 8 | (DWORD)bMin << 12 | (DWORD)bMag << 13 | (DWORD)(nBias + 31) << 16;
	}

	void UseSampler(UINT nStage, DWORD k)
	{
		if (g_GL.aSamplers[nStage] != ~0u && g_GL.aSamplerKeys[nStage] == k)
			return;
		g_GL.aSamplerKeys[nStage] = k;
		GLuint& n = g_Samplers[k];
		if (!n)
		{
			const DWORD nMip = k >> 8 & 15;
			const bool bMin = k >> 12 & 1, bMag = k >> 13 & 1;
			const int nBias = (int)(k >> 16) - 31;
			static const GLenum k_aWrap[6] = { GL_REPEAT, GL_REPEAT, GL_MIRRORED_REPEAT, GL_CLAMP_TO_EDGE, GL_CLAMP_TO_EDGE, GL_MIRROR_CLAMP_EXT };
			glGenSamplers(1, &n);
			glSamplerParameteri(n, GL_TEXTURE_WRAP_S, k_aWrap[(k & 15) % 6]);
			glSamplerParameteri(n, GL_TEXTURE_WRAP_T, k_aWrap[(k >> 4 & 15) % 6]);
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

	template <class T> bool SendBytes(T* p, UINT nOffset, UINT nBytes, bool bPiece, bool bIndices)
	{
		BYTE* pHeap = nBytes > k_nInline ? AllocHeap(nBytes) : NULL;
		if (nBytes > k_nInline && !pHeap)
			return false;
		if (!p->m_nGLName)
			p->m_nGLName = (DWORD)(uintptr_t)new GLObject();
		CmdBuffer* m = Push<CmdBuffer>(CMD_BUFFER, pHeap ? 0 : nBytes);
		m->pObject = (GLObject*)(uintptr_t)p->m_nGLName;
		m->nOffset = nOffset;
		m->nBytes = nBytes;
		m->bPiece = bPiece;
		m->bIndices = bIndices;
		m->bDynamic = (p->m_Desc.Usage & D3DUSAGE_DYNAMIC) != 0;
		m->pHeap = pHeap;
		memcpy(pHeap ? pHeap : (BYTE*)(m + 1), p->m_pBits + nOffset, nBytes);
		return true;
	}

	// Sent whole when it has changed, but for the pieces that were written with
	// D3DLOCK_NOOVERWRITE: vitaGL gives the draws already made their old copy
	template <class T> GLObject* SendBuffer(T* p, bool bIndices)
	{
		const bool bNew = !p->m_nGLName;
		if (!bNew && p->m_nDirtyLo >= p->m_nDirtyHi)
			return (GLObject*)(uintptr_t)p->m_nGLName;
		Nolf2D3DPieces& P = p->m_Pieces;
		if (bNew || P.bWhole || (p->m_Desc.Usage & D3DUSAGE_DYNAMIC))
		{
			if (!SendBytes(p, 0, p->m_Desc.Size, false, bIndices))
				return NULL;
		}
		else
			for (UINT i = 0; i < P.n; ++i)
				if (!SendBytes(p, P.a[i].nLo, P.a[i].nHi - P.a[i].nLo, true, bIndices))
					return NULL;
		P.n = 0;
		P.bWhole = false;
		p->m_nDirtyLo = p->m_Desc.Size;
		p->m_nDirtyHi = 0;
		p->m_bDiscard = false;
		return (GLObject*)(uintptr_t)p->m_nGLName;
	}

	void DoBuffer(const CmdBuffer& m)
	{
		const BYTE* pBits = m.pHeap ? m.pHeap : (const BYTE*)(&m + 1);
		if (m.bPiece)	// where it is, even if the GPU reads it: D3DLOCK_NOOVERWRITE
		{
			// Not glMapNamedBuffer: vitaGL takes its GL_WRITE_ONLY for the bit that
			// asks for new memory
			if (BYTE* pTo = (BYTE*)glMapNamedBufferRange(m.pObject->nName, m.nOffset, m.nBytes, GL_MAP_WRITE_BIT))
				memcpy(pTo, pBits, m.nBytes);
			glUnmapNamedBuffer(m.pObject->nName);
		}
		else
		{
			if (!m.pObject->nName)
				glGenBuffers(1, &m.pObject->nName);
			const GLenum Target = m.bIndices ? GL_ELEMENT_ARRAY_BUFFER : GL_ARRAY_BUFFER;
			glBindBuffer(Target, m.pObject->nName);
			glBufferData(Target, m.nBytes, pBits, m.bDynamic ? GL_DYNAMIC_DRAW : GL_STATIC_DRAW);
		}
		g_Sum.nBufBytes += m.nBytes;
		FreeHeap(m.pHeap, m.nBytes);
		CheckError("buffer upload");
	}

	// --- Programs ----------------------------------------------------------

	// Compiled beforehand (d3d8_ready.bin, made by tools/shaders.py from the
	// files of vitaGL's cache): their number, then a Ready each by nHash, then
	// the files. Compiling one on the Vita takes 0.1 s and more
	struct Ready { uint32_t nHash[2], nAt, nBytes; };	// nHash: vitaGL's, of the text, low part first
	__asm__(".section .rodata.nolf2_ready, \"a\", %progbits\n.balign 16\n.global nolf2_ready\nnolf2_ready:\n.incbin \"" NOLF2_READY_FILE "\"\n.balign 4\n.previous\n");
	UINT g_nReady, g_nCompiled;	// shaders taken from there, and not

	const Ready* FindReady(uint64_t nHash)
	{
		const Ready* a = (const Ready*)(nolf2_ready + 4);
		UINT nLow = 0, nHigh = nolf2_ready[0];
		while (nLow < nHigh)
		{
			const UINT n = (nLow + nHigh) / 2;
			const uint64_t nThis = (uint64_t)a[n].nHash[1] << 32 | a[n].nHash[0];
			if (nThis == nHash)
				return &a[n];
			if (nThis < nHash)
				nLow = n + 1;
			else
				nHigh = n;
		}
		return NULL;
	}

	// One GL shader for each text: many states share theirs, and vitaGL holds
	// no more than 2048
	GLuint Compile(GLenum Type, const std::string& sText)
	{
		static std::unordered_map<uint64_t, GLuint> s_Made;
		const uint64_t nHash = XXH3_64bits(sText.data(), sText.size());
		const auto it = s_Made.find(nHash);
		if (it != s_Made.end())
			return it->second;
		GLuint n = glCreateShader(Type);
		if (const Ready* pReady = FindReady(nHash))
		{
			++g_nReady;
			glShaderBinary(1, &n, 0, (const BYTE*)nolf2_ready + pReady->nAt, pReady->nBytes);
			return s_Made[nHash] = n;
		}
		++g_nCompiled;
		const char* p = sText.c_str();
		glShaderSource(n, 1, &p, NULL);
		glCompileShader(n);
		GLint bOK = GL_FALSE;
		glGetShaderiv(n, GL_COMPILE_STATUS, &bOK);
		if (bOK)
			return s_Made[nHash] = n;
		char a[2048] = "";
		glGetShaderInfoLog(n, sizeof(a) - 1, NULL, a);
		fprintf(g_pLog, "%u did not compile:\n%s\n%s\n", g_nFrame, sText.c_str(), a);
		return 0;
	}

	GLShader* FindShader(const IDirect3DDevice8* pDevice)
	{
		GLShader*& p = g_Shaders[nolf2_shader_hash(pDevice)];
		if (p)
			return p;
		p = new GLShader();
		nolf2_shader_make(pDevice, p->Desc);
		p->sKey = nolf2_shader_key(pDevice) + " | " + nolf2_pipeline_key(pDevice);
		return p;
	}

	void MakeShader(GLShader* p)
	{
		static UINT s_nShaders;
		const uint64_t nStart = Now();
		p->bMade = true;
		p->nVS = Compile(GL_CG_VERTEX_SHADER_EXT, p->Desc.sVertex);
		p->nFS = Compile(GL_CG_FRAGMENT_SHADER_EXT, p->Desc.sFragment);
		p->bOK = p->nVS && p->nFS && p->Desc.nVC <= NOLF2_MAX_VC;
		const uint64_t nTime = Now() - nStart;
		g_Sum.nCompile += nTime;
		fprintf(g_pLog, "%u new shader %u: %s | %.1f ms%s%s%s\n", g_nFrame, ++s_nShaders, p->sKey.c_str(), nTime / 1000.0f,
			p->bOK ? "" : " FAILED", p->Desc.sProblem.empty() ? "" : " NOT DONE: ", p->Desc.sProblem.c_str());
		p->Desc.sVertex.clear();
		p->Desc.sFragment.clear();	// no flush of the log: the card takes longer than a frame
	}

	DWORD BlendState(const DWORD* rs)
	{
		return (rs[D3DRS_ALPHABLENDENABLE] ? 1 | rs[D3DRS_SRCBLEND] << 4 | rs[D3DRS_DESTBLEND] << 8 | rs[D3DRS_BLENDOP] << 12 : 0)
			| (rs[D3DRS_COLORWRITEENABLE] & 15) << 16;
	}

	// --- The shaders known beforehand ---------------------------------------
	//
	// Reading a shader from the card and making its program takes 5-70 ms, a
	// late frame at each effect's first use. So the state that each came from
	// is saved (shaders.txt, a line each after the level's name), and all those
	// known for a level are made as it loads, those of the menus at the start:
	// the file's, and those that came with the game (d3d8_known.inc, which
	// tools/shaders.py makes from such files). All at once would be more than
	// vitaGL holds.

	const D3DRENDERSTATETYPE k_aShaderRS[] = { D3DRS_LIGHTING, D3DRS_DIFFUSEMATERIALSOURCE, D3DRS_AMBIENTMATERIALSOURCE, D3DRS_SPECULARMATERIALSOURCE,
		D3DRS_EMISSIVEMATERIALSOURCE, D3DRS_COLORVERTEX, D3DRS_NORMALIZENORMALS, D3DRS_VERTEXBLEND, D3DRS_INDEXEDVERTEXBLENDENABLE,
		D3DRS_SPECULARENABLE, D3DRS_ALPHATESTENABLE, D3DRS_ALPHAFUNC, D3DRS_FOGENABLE, D3DRS_FOGTABLEMODE, D3DRS_FOGVERTEXMODE, D3DRS_RANGEFOGENABLE };
	const D3DTEXTURESTAGESTATETYPE k_aShaderTSS[] = { D3DTSS_COLOROP, D3DTSS_COLORARG1, D3DTSS_COLORARG2, D3DTSS_COLORARG0, D3DTSS_ALPHAOP,
		D3DTSS_ALPHAARG1, D3DTSS_ALPHAARG2, D3DTSS_ALPHAARG0, D3DTSS_RESULTARG, D3DTSS_TEXCOORDINDEX, D3DTSS_TEXTURETRANSFORMFLAGS };
	// k_aKnown, a state each; k_aKnownLevels, a level's name and its states'
	// places among those
	struct KnownLevel { const char *pName, *pStates; };
#include "d3d8_known.inc"
	const char* const k_pKnownFile = "shaders.txt";
	bool g_bKnowing;	// while those are read
	const UINT k_nMenus = 1;
	const UINT k_nMaxPrograms = 800;	// the rest for those not known beforehand
	UINT g_nLevel = k_nMenus;	// counts levels loaded; changed with the other threads idle
	std::string g_sLevel = "-";
	std::string g_sNewStates;	// the drawing thread's: not yet in the file

	// The checksum first, to tell a line of another version
	std::string Describe(const IDirect3DDevice8* p, DWORD nBlend)
	{
		const Nolf2D3DState& s = p->m_State;
		std::string r;
		const auto Put = [&](DWORD n) { char a[12]; snprintf(a, sizeof(a), r.empty() ? "%lx" : " %lx", (unsigned long)n); r += a; };
		Put(nolf2_shader_hash(p));
		Put(nBlend);
		Put(s.nVertexShader);
		Put(s.nPixelShader);
		for (D3DRENDERSTATETYPE n : k_aShaderRS)
			Put(s.aRS[n]);
		UINT aLights[4] = {};
		for (UINT i = 0; i < NOLF2_D3D_LIGHTS; ++i)
			if (p->m_aLightOn[i])
				++aLights[p->m_aLights[i].Type & 3];
		for (UINT i = 1; i < 4; ++i)
			Put(aLights[i]);
		for (UINT i = 0; i < NOLF2_D3D_STAGES && (s.nPixelShader ? i < NOLF2_PS_STAGES : s.aTSS[i][D3DTSS_COLOROP] != D3DTOP_DISABLE); ++i)
		{
			Put(s.aTexKind[i]);
			for (D3DTEXTURESTAGESTATETYPE n : k_aShaderTSS)
				Put(s.aTSS[i][n]);
		}
		return r;
	}

	// Into p, whose state is anything; false if the line isn't one
	bool SetDescribed(IDirect3DDevice8* p, const char* pLine, DWORD& nBlend)
	{
		Nolf2D3DState& s = p->m_State;
		bool bOK = true;
		const auto Get = [&]() -> DWORD { char* pEnd; const DWORD n = strtoul(pLine, &pEnd, 16); bOK = bOK && pEnd != pLine; pLine = pEnd; return n; };
		const DWORD nHash = Get();
		nBlend = Get();
		s.nVertexShader = Get();
		s.nPixelShader = Get();
		for (D3DRENDERSTATETYPE n : k_aShaderRS)
			s.aRS[n] = Get();
		UINT nLight = 0;
		for (UINT i = 0; i < NOLF2_D3D_LIGHTS; ++i)
			p->m_aLightOn[i] = false;
		for (DWORD i = 1; i < 4; ++i)
			for (DWORD n = Get(); n && nLight < NOLF2_D3D_LIGHTS; --n, ++nLight)
			{
				p->m_aLightOn[nLight] = true;
				p->m_aLights[nLight].Type = (D3DLIGHTTYPE)i;
			}
		for (UINT i = 0; i < NOLF2_D3D_STAGES; ++i)
		{
			while (*pLine == ' ')
				++pLine;
			s.aTSS[i][D3DTSS_COLOROP] = D3DTOP_DISABLE;
			s.aTexKind[i] = 0;
			if (*pLine < '0')	// the end
				continue;
			s.aTexKind[i] = Get();
			for (D3DTEXTURESTAGESTATETYPE n : k_aShaderTSS)
				s.aTSS[i][n] = Get();
		}
		return bOK && nHash == nolf2_shader_hash(p);
	}

	void SaveStates()
	{
		if (g_sNewStates.empty())
			return;
		if (FILE* f = fopen(k_pKnownFile, "a"))
		{
			fwrite(g_sNewStates.data(), 1, g_sNewStates.size(), f);
			fclose(f);
		}
		g_sNewStates.clear();
	}

	Program* FindProgram(const IDirect3DDevice8* pDevice, DWORD nBlend)
	{
		GLShader* pShader = FindShader(pDevice);
		Program*& p = g_Programs[(uint64_t)(uintptr_t)pShader << 32 | nBlend];
		if (!p)
		{
			p = new Program();
			p->pShader = pShader;
			p->aVC.resize(pShader->Desc.nVC * 4);
		}
		if (p->nLevel != g_nLevel)
		{
			p->nLevel = g_nLevel;
			if (!g_bKnowing)
				p->sState = Describe(pDevice, nBlend);
		}
		return p;
	}

	void MakeProgram(Program* p)
	{
		p->bMade = true;
		GLShader* pShader = p->pShader;
		if (!pShader->bMade)
			MakeShader(pShader);
		if (!pShader->bOK)
			return;
		const Nolf2Shader& d = pShader->Desc;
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
			fprintf(g_pLog, "%u did not link: %s\n", g_nFrame, pShader->sKey.c_str());
			return;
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
	}

	// --- The preparing thread ----------------------------------------------

	void PackFixed(const DWORD* rs, CmdDraw& d);

	const UINT k_nConst = 1024 * 1024;	// a power of two
	BYTE* g_pConst;		// the constants, a ring like the other
	UINT g_nConstWrite;
	std::atomic<UINT> g_nConstRead(0);
	IDirect3DDevice8* g_pState;	// the device's state as of the draw prepared

	// nAt: this thread's place in the command ring, for the drawing thread to
	// get there and make room
	float* AllocConst(UINT nBytes, UINT nAt)
	{
		const UINT n = g_nConstWrite & (k_nConst - 1);
		if (n + nBytes > k_nConst)
			g_nConstWrite += k_nConst - n;
		if (g_nConstWrite + nBytes - g_nConstRead.load() > k_nConst)
		{
			g_ToDraw.Open(nAt);
			while (g_nConstWrite + nBytes - g_nConstRead.load() > k_nConst)
				sceKernelDelayThread(100);
		}
		float* p = (float*)(g_pConst + (g_nConstWrite & (k_nConst - 1)));
		g_nConstWrite += nBytes;
		return p;
	}

	D3DMATRIX& StateMatrix(IDirect3DDevice8* p, DWORD n)
	{
		return n >= 256 ? p->m_aWorld[n - 256] : n == D3DTS_VIEW ? p->m_State.mView : n == D3DTS_PROJECTION ? p->m_State.mProj
			: p->m_State.aTex[n - D3DTS_TEXTURE0];
	}

	// Diagnostics: with a checkstate.txt in the data folder every draw brings a
	// checksum of the device's state, and the copy's must be the same
	bool g_bCheckState;

	DWORD StateCheck(const IDirect3DDevice8* p)
	{
		DWORD h = 2166136261u;
		const auto Add = [&](const void* pData, UINT n)
		{
			for (const DWORD* w = (const DWORD*)pData; n; n -= 4)
				h = (h ^ *w++) * 16777619u;
		};
		const Nolf2D3DState& s = p->m_State;
		Add(s.aRS, sizeof(s.aRS));
		Add(s.aTSS, sizeof(s.aTSS));
		Add(&s.mView, 64);
		Add(&s.mProj, 64);
		Add(s.aTex, sizeof(s.aTex));
		Add(&s.Viewport, sizeof(s.Viewport));
		Add(&s.Material, sizeof(s.Material));
		Add(&s.nVertexShader, 4);
		Add(&s.nPixelShader, 4);
		Add(s.aTexKind, sizeof(s.aTexKind));
		Add(p->m_aWorld, 4 * 64);
		if (s.aRS[D3DRS_LIGHTING])
			for (UINT i = 0; i < NOLF2_D3D_LIGHTS; ++i)
				if (p->m_aLightOn[i])
				{
					Add(&i, 4);
					Add(&p->m_aLights[i], sizeof(D3DLIGHT8));
				}
		return h ? h : 1;
	}

	UINT g_nStateErrors;	// the preparing thread's

	// For NOLF2_D3D_CHECK_STATE: whether what the ages say is still right is
	bool AreConstants(const IDirect3DDevice8* pState, const Program* p, UINT nVCAge, UINT nFCAge)
	{
		const Nolf2Shader& S = p->pShader->Desc;
		float a[NOLF2_MAX_VC > NOLF2_MAX_FC ? NOLF2_MAX_VC : NOLF2_MAX_FC][4];
		if (p->nVCAge == nVCAge)
		{
			nolf2_shader_vertex_constants(pState, S, a);
			if (S.nVC && memcmp(&p->aVC[0], a, S.nVC * 16))
				return false;
		}
		if (p->nFCAge == nFCAge)
		{
			nolf2_shader_fragment_constants(pState, S, a);
			if (memcmp(p->aFC, a, S.nFC * 16))
				return false;
		}
		return true;
	}

	// What a state is part of: the shader's or the pipeline's key, the vertex
	// constants, the fragment constants (d3d8_key.cpp, d3d8_shader.cpp)
	enum { OF_KEY = 1, OF_VC = 2, OF_FC = 4 };
	BYTE g_aRSOf[NOLF2_D3D_RS], g_aTSSOf[NOLF2_D3D_TSS];

	void SortStates()
	{
		static const BYTE k_aKey[] = { D3DRS_LIGHTING, D3DRS_DIFFUSEMATERIALSOURCE, D3DRS_AMBIENTMATERIALSOURCE, D3DRS_SPECULARMATERIALSOURCE,
			D3DRS_EMISSIVEMATERIALSOURCE, D3DRS_COLORVERTEX, D3DRS_NORMALIZENORMALS, D3DRS_VERTEXBLEND, D3DRS_INDEXEDVERTEXBLENDENABLE,
			D3DRS_SPECULARENABLE, D3DRS_ALPHATESTENABLE, D3DRS_ALPHAFUNC, D3DRS_FOGENABLE, D3DRS_FOGTABLEMODE, D3DRS_FOGVERTEXMODE,
			D3DRS_RANGEFOGENABLE, D3DRS_ALPHABLENDENABLE, D3DRS_SRCBLEND, D3DRS_DESTBLEND, D3DRS_BLENDOP, D3DRS_COLORWRITEENABLE };
		static const BYTE k_aTSSKey[] = { D3DTSS_COLOROP, D3DTSS_COLORARG0, D3DTSS_COLORARG1, D3DTSS_COLORARG2, D3DTSS_ALPHAOP, D3DTSS_ALPHAARG0,
			D3DTSS_ALPHAARG1, D3DTSS_ALPHAARG2, D3DTSS_RESULTARG, D3DTSS_TEXCOORDINDEX, D3DTSS_TEXTURETRANSFORMFLAGS };
		static const BYTE k_aBump[] = { D3DTSS_BUMPENVMAT00, D3DTSS_BUMPENVMAT01, D3DTSS_BUMPENVMAT10, D3DTSS_BUMPENVMAT11,
			D3DTSS_BUMPENVLSCALE, D3DTSS_BUMPENVLOFFSET };
		for (BYTE n : k_aKey)
			g_aRSOf[n] = OF_KEY;
		for (BYTE n : k_aTSSKey)
			g_aTSSOf[n] = OF_KEY;
		for (BYTE n : k_aBump)
			g_aTSSOf[n] = OF_FC;
		g_aRSOf[D3DRS_AMBIENT] = OF_VC;
		g_aRSOf[D3DRS_FOGSTART] = g_aRSOf[D3DRS_FOGEND] = g_aRSOf[D3DRS_FOGDENSITY] = OF_VC | OF_FC;
		g_aRSOf[D3DRS_TEXTUREFACTOR] = g_aRSOf[D3DRS_FOGCOLOR] = g_aRSOf[D3DRS_ALPHAREF] = OF_FC;
	}

	void Prepare(CmdDraw& d, UINT nAt)
	{
		IDirect3DDevice8* pState = g_pState;
		Nolf2D3DState& s = pState->m_State;
		static DWORD s_aLightOn[NOLF2_D3D_LIGHTS / 32];
		static Program* s_pLast;
		// Whether another program may be needed
		bool bKey = !s_pLast || d.nLights || s.nVertexShader != d.nFVF || s.nPixelShader != d.nPixelShader
			|| memcmp(s.aTexKind, d.aTexKind, sizeof(s.aTexKind)) || memcmp(s_aLightOn, d.aLightOn, sizeof(s_aLightOn));

		// The constants' ages: a program's are asked for again only if one of
		// the states they come from has changed since
		static UINT s_nVCAge = 1, s_nFCAge = 1;
		static DWORD s_aSamplers[NOLF2_D3D_STAGES];
		static BYTE s_aLevels[NOLF2_D3D_STAGES];
		static UINT s_nSamplers;	// a bit a stage: s_aSamplers holds
		UINT nOf = 0;
		if (d.nMatrices || d.nLights || d.bMaterial || memcmp(&s.Viewport, &d.Viewport, sizeof(s.Viewport)) || memcmp(s_aLightOn, d.aLightOn, sizeof(s_aLightOn)))
			nOf |= OF_VC;
		if (d.nPixelShader || s.nPixelShader)
			nOf |= OF_FC;

		const DWORD* p = (const DWORD*)((const BYTE*)(&d + 1) + d.nState);
		for (UINT i = 0; i < d.nRS; ++i, p += 2)
		{
			s.aRS[p[0]] = p[1];
			nOf |= g_aRSOf[p[0]];
		}
		for (UINT i = 0; i < d.nTSS; ++i, p += 2)
		{
			s.aTSS[p[0] >> 8][p[0] & 255] = p[1];
			nOf |= g_aTSSOf[p[0] & 255];
			s_nSamplers &= ~(1u << (p[0] >> 8));
		}
		bKey |= (nOf & OF_KEY) != 0;
		s_nVCAge += (nOf & OF_VC) != 0;
		s_nFCAge += (nOf & OF_FC) != 0;
		for (UINT i = 0; i < d.nMatrices; ++i, p += 17)
			memcpy(&StateMatrix(pState, p[0]), p + 1, 64);
		for (UINT i = 0; i < d.nLights; ++i, p += 1 + sizeof(D3DLIGHT8) / 4)
			memcpy(&pState->m_aLights[p[0]], p + 1, sizeof(D3DLIGHT8));
		if (d.bMaterial)
		{
			memcpy(&s.Material, p, sizeof(s.Material));
			p += sizeof(s.Material) / 4;
		}
		if (d.nPixelShader)
			memcpy(s.aPSConst, p, 4 * 16);
		s.nVertexShader = d.nFVF;
		s.nPixelShader = d.nPixelShader;
		s.Viewport = d.Viewport;
		memcpy(s.aTexKind, d.aTexKind, sizeof(s.aTexKind));
		if (memcmp(s_aLightOn, d.aLightOn, sizeof(s_aLightOn)))
		{
			memcpy(s_aLightOn, d.aLightOn, sizeof(s_aLightOn));
			for (UINT i = 0; i < NOLF2_D3D_LIGHTS; ++i)
				pState->m_aLightOn[i] = d.aLightOn[i >> 5] >> (i & 31) & 1;
		}

		if (d.nCheck && d.nCheck != StateCheck(pState))
			++g_nStateErrors;

		d.nBlend = BlendState(s.aRS);
		if (d.bOpaque)
			d.nBlend &= ~(D3DCOLORWRITEENABLE_ALPHA << 16);
		static bool s_bOpaque;
		const bool bTarget = s_bOpaque != d.bOpaque;	// ... and so another program
		s_bOpaque = d.bOpaque;
		Program* pProgram = bKey || bTarget ? FindProgram(pState, d.nBlend) : s_pLast;
		s_pLast = pProgram;
		const Nolf2Shader& S = pProgram->pShader->Desc;
		d.pProgram = NULL;
		d.bVC = d.bFC = false;
		d.nConstantsEnd = g_nConstWrite;
		if (S.nVC > NOLF2_MAX_VC)
			return;
		d.pProgram = pProgram;
		PackFixed(s.aRS, d);
		for (UINT i = 0; i < NOLF2_D3D_STAGES; ++i)
			if (S.aStages[i].bSampled)
			{
				if (!(s_nSamplers >> i & 1) || s_aLevels[i] != d.aLevels[i])
				{
					s_aSamplers[i] = SamplerKey(s.aTSS[i], d.aLevels[i]);
					s_aLevels[i] = d.aLevels[i];
					s_nSamplers |= 1u << i;
				}
				d.aStages[i].nSampler = s_aSamplers[i];
			}

		if (d.nCheck && (pProgram != FindProgram(pState, d.nBlend) || !AreConstants(pState, pProgram, s_nVCAge, s_nFCAge)))
			++g_nStateErrors;

		float aVC[NOLF2_MAX_VC][4], aFC[NOLF2_MAX_FC][4];
		const bool bVC = pProgram->nVCAge != s_nVCAge, bFC = pProgram->nFCAge != s_nFCAge;
		if (!bVC && !bFC)
			return;
		pProgram->nVCAge = s_nVCAge;
		pProgram->nFCAge = s_nFCAge;
		if (bVC)
			nolf2_shader_vertex_constants(pState, S, aVC);
		if (bFC)
			nolf2_shader_fragment_constants(pState, S, aFC);
		const UINT nFC = S.nFC * 16;
		const UINT nVC = S.nVC * 16;
		d.bVC = bVC && nVC && (!pProgram->bSet || memcmp(&pProgram->aVC[0], aVC, nVC));
		d.bFC = bFC && (!pProgram->bSet || memcmp(pProgram->aFC, aFC, nFC));
		pProgram->bSet = true;
		const UINT nBytes = (d.bVC ? nVC : 0) + (d.bFC ? nFC : 0);
		if (!nBytes)
			return;
		float* pTo = AllocConst(nBytes, nAt);
		d.pConstants = pTo;
		d.nConstantsEnd = g_nConstWrite;
		if (d.bVC)
		{
			memcpy(&pProgram->aVC[0], aVC, nVC);
			memcpy(pTo, aVC, nVC);
			pTo += S.nVC * 4;
		}
		if (d.bFC)
		{
			memcpy(pProgram->aFC, aFC, nFC);
			memcpy(pTo, aFC, nFC);
		}
	}

	int PrepareThread(SceSize, void*)
	{
		UINT nRead = 0, nReady = 0;
		uint64_t nTime = 0;
		for (;;)
		{
			const UINT nTo = g_ToPrepare.nTo.load();
			if (nRead == nTo)
			{
				g_ToDraw.Open(nRead);
				nReady = 0;
				g_ToPrepare.Wait(nRead);
				continue;
			}
			const uint64_t nStart = Now();
			while (nRead != nTo)
			{
				Cmd* c = (Cmd*)(g_pRing + (nRead & (k_nRing - 1)));
				if (c->nType == CMD_DRAW)
					Prepare(*(CmdDraw*)c, nRead);
				else if (c->nType == CMD_MORE)
				{
					const DWORD nCheck = ((const CmdMore*)c)->nCheck;
					if (nCheck && nCheck != StateCheck(g_pState))
						++g_nStateErrors;
				}
				else if (c->nType == CMD_PRESENT)
				{
					CmdPresent* pPresent = (CmdPresent*)c;
					pPresent->nPrograms = (UINT)g_Programs.size();
					pPresent->nPrepare = nTime;
					pPresent->nStateErrors = g_nStateErrors;
					if (pPresent->bReport)
						nTime = 0;
				}
				const UINT nSize = c->nSize;
				nRead += nSize;	// past here the command is the drawing thread's
				if (++nReady >= 16)
				{
					nReady = 0;
					g_ToDraw.Open(nRead);
				}
			}
			nTime += Now() - nStart;
		}
		return 0;
	}

	// --- The fixed state ---------------------------------------------------

	void SetArea(const D3DVIEWPORT8& v, LONG h, bool bRHW)
	{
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

	short g_aRegion[4] = { 0, 0, -1, -1 };	// nolf2_r_region
	GLuint g_nScreen;	// the framebuffer that stands for the back buffer
	bool g_bKeepDepth, g_bKept;	// nolf2_r_keep_depth; and as last set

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

	// Each state in a word, whole: the drawing thread has only these
	void PackFixed(const DWORD* rs, CmdDraw& d)
	{
		d.nDepth = rs[D3DRS_ZENABLE] && !d.bNoDepth ? 1 | (rs[D3DRS_ZWRITEENABLE] ? 2 : 0) | rs[D3DRS_ZFUNC] << 4 : 0;
		d.nBias = rs[D3DRS_ZBIAS];
		d.nStencil = rs[D3DRS_STENCILENABLE] && !d.bNoDepth ? 1 | rs[D3DRS_STENCILFUNC] << 4 | rs[D3DRS_STENCILFAIL] << 8
			| rs[D3DRS_STENCILZFAIL] << 12 | rs[D3DRS_STENCILPASS] << 16 | (rs[D3DRS_STENCILREF] & 255) << 20 : 0;
		d.nStencilMask = (rs[D3DRS_STENCILMASK] & 255) | (rs[D3DRS_STENCILWRITEMASK] & 255) << 8;
		d.nCull = rs[D3DRS_CULLMODE];
	}

	void SetFixed(const CmdDraw& d)
	{
		if (g_GL.nBlend != d.nBlend)
		{
			const DWORD n = g_GL.nBlend = d.nBlend;
			Enable(GL_BLEND, n & 1);
			if (n & 1)
			{
				static const GLenum k_aOp[6] = { GL_FUNC_ADD, GL_FUNC_ADD, GL_FUNC_SUBTRACT, GL_FUNC_REVERSE_SUBTRACT, GL_MIN, GL_MAX };
				DWORD nSrc = n >> 4 & 15, nDst = n >> 8 & 15;
				if (nSrc == D3DBLEND_BOTHSRCALPHA) { nSrc = D3DBLEND_SRCALPHA; nDst = D3DBLEND_INVSRCALPHA; }
				if (nSrc == D3DBLEND_BOTHINVSRCALPHA) { nSrc = D3DBLEND_INVSRCALPHA; nDst = D3DBLEND_SRCALPHA; }
				glBlendFunc(BlendFactor(nSrc), BlendFactor(nDst));
				glBlendEquation(k_aOp[(n >> 12 & 15) % 6]);
			}
			const DWORD m = n >> 16;
			glColorMask(m & 1 ? GL_TRUE : GL_FALSE, m & 2 ? GL_TRUE : GL_FALSE, m & 4 ? GL_TRUE : GL_FALSE, m & 8 ? GL_TRUE : GL_FALSE);
		}
		if (g_GL.nDepth != d.nDepth)
		{
			const DWORD n = g_GL.nDepth = d.nDepth;
			Enable(GL_DEPTH_TEST, n & 1);
			glDepthMask(n & 2 ? GL_TRUE : GL_FALSE);
			if (n)
				glDepthFunc(GL_NEVER + (n >> 4) - 1);	// the same order
		}
		if (g_GL.nBias != d.nBias)
		{
			g_GL.nBias = d.nBias;
			Enable(GL_POLYGON_OFFSET_FILL, g_GL.nBias != 0);
			glPolygonOffset(-(float)g_GL.nBias, -(float)g_GL.nBias);
		}
		if (g_GL.nStencil != d.nStencil || (d.nStencil && g_GL.nStencilMask != d.nStencilMask))
		{
			const DWORD n = g_GL.nStencil = d.nStencil, nMask = g_GL.nStencilMask = d.nStencilMask;
			Enable(GL_STENCIL_TEST, n != 0);
			if (n)
			{
				glStencilFunc(GL_NEVER + (n >> 4 & 15) - 1, n >> 20 & 255, nMask & 255);
				glStencilOp(StencilOp(n >> 8 & 15), StencilOp(n >> 12 & 15), StencilOp(n >> 16 & 15));
				glStencilMask(nMask >> 8);
			}
		}
		if (g_GL.nCull != d.nCull)
		{
			g_GL.nCull = d.nCull;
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
	// - a one pixel white frame around the screen's edge;
	// - from (500,350), 128x64, a texture drawn to: yellow, with a triangle in
	//   its top left corner red at the top left, green at the top right and
	//   blue at the bottom, and no trace of a cyan one wound the other way;
	//   from (660,350) the same through the game's blurring pixel shader;
	// - from (820,350), 64x64, the first texture moved by half its width by a
	//   bump map: green, red / white, blue.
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
		IDirect3DTexture8* pDrawn = NULL;
		IDirect3DSurface8 *pTo = NULL, *pBack = NULL, *pDepth = NULL;
		d->GetRenderTarget(&pBack);
		d->GetDepthStencilSurface(&pDepth);
		if (d->CreateTexture(128, 64, 1, D3DUSAGE_RENDERTARGET, D3DFMT_X8R8G8B8, D3DPOOL_DEFAULT, &pDrawn) == D3D_OK
			&& pDrawn->GetSurfaceLevel(0, &pTo) == D3D_OK)
		{
			d->SetRenderTarget(pTo, NULL);
			d->Clear(0, NULL, D3DCLEAR_TARGET, 0x00ffff00, 1.0f, 0);
			d->SetRenderState(D3DRS_ALPHABLENDENABLE, FALSE);
			d->SetTextureStageState(0, D3DTSS_COLOROP, D3DTOP_SELECTARG2);
			V p[3] = { { 0, 0, z, 1, 0xffff0000, 0, 0 }, { 60, 0, z, 1, 0xff00ff00, 0, 0 }, { 0, 40, z, 1, 0xff0000ff, 0, 0 } };
			d->DrawPrimitiveUP(D3DPT_TRIANGLELIST, 1, p, sizeof(V));
			V m[3] = { { 120, 60, z, 1, 0xff00ffff, 0, 0 }, { 120, 30, z, 1, 0xff00ffff, 0, 0 }, { 80, 60, z, 1, 0xff00ffff, 0, 0 } };
			d->DrawPrimitiveUP(D3DPT_TRIANGLELIST, 1, m, sizeof(V));
			d->SetRenderTarget(pBack, pDepth);
			d->SetTextureStageState(0, D3DTSS_COLOROP, D3DTOP_SELECTARG1);
			struct V4 { float x, y, z, w; float t[4][2]; };
			for (int nPass = 0; nPass < 2; ++nPass)
			{
				const float x = 499.5f + nPass * 160, y = 349.5f;
				V4 q[4] = { { x, y, z, 1, {} }, { x + 128, y, z, 1, {} }, { x + 128, y + 64, z, 1, {} }, { x, y + 64, z, 1, {} } };
				for (int i = 0; i < 4; ++i)
					for (int c = 0; c < 4; ++c)
					{
						q[i].t[c][0] = i == 1 || i == 2;
						q[i].t[c][1] = i >= 2;
					}
				for (int c = 0; c < 4; ++c)
					d->SetTexture(c, nPass || !c ? pDrawn : NULL);
				d->SetVertexShader(D3DFVF_XYZRHW | D3DFVF_TEX4);
				d->SetPixelShader(nPass ? 0xc0644e77 : 0);
				d->DrawPrimitiveUP(D3DPT_TRIANGLEFAN, 2, q, sizeof(V4));
			}
			d->SetPixelShader(0);
			for (int c = 0; c < 4; ++c)
				d->SetTexture(c, NULL);
		}
		IDirect3DTexture8 *pBump = NULL, *pBase = NULL;
		if (d->CreateTexture(2, 2, 1, 0, D3DFMT_V8U8, D3DPOOL_MANAGED, &pBump) == D3D_OK && pBump->LockRect(0, &r, NULL, 0) == D3D_OK)
		{
			const WORD c[2] = { 0x0040, 0x0040 };	// u = 64 / 127
			memcpy(r.pBits, c, 4);
			memcpy((BYTE*)r.pBits + r.Pitch, c, 4);
			pBump->UnlockRect(0);
			if (d->CreateTexture(2, 2, 1, 0, D3DFMT_A4R4G4B4, D3DPOOL_MANAGED, &pBase) == D3D_OK && pBase->LockRect(0, &r, NULL, 0) == D3D_OK)
			{
				const WORD b[4] = { 0xff00, 0xf0f0, 0xf00f, 0xffff };
				memcpy(r.pBits, b, 4);
				memcpy((BYTE*)r.pBits + r.Pitch, b + 2, 4);
				pBase->UnlockRect(0);
				const float fOne = 1.0f;
				DWORD nOne;
				memcpy(&nOne, &fOne, 4);
				d->SetTexture(0, pBump);
				d->SetTexture(1, pBase);
				d->SetVertexShader(FVF);
				d->SetTextureStageState(0, D3DTSS_COLOROP, D3DTOP_BUMPENVMAP);
				d->SetTextureStageState(0, D3DTSS_BUMPENVMAT00, nOne);
				d->SetTextureStageState(0, D3DTSS_BUMPENVMAT11, nOne);
				d->SetTextureStageState(1, D3DTSS_COLOROP, D3DTOP_SELECTARG1);
				d->SetTextureStageState(1, D3DTSS_COLORARG1, D3DTA_TEXTURE);
				d->SetTextureStageState(1, D3DTSS_TEXCOORDINDEX, 0);
				V q[4] = { { 820, 350, z, 1, ~0u, 0, 0 }, { 884, 350, z, 1, ~0u, 1, 0 }, { 884, 414, z, 1, ~0u, 1, 1 }, { 820, 414, z, 1, ~0u, 0, 1 } };
				d->DrawPrimitiveUP(D3DPT_TRIANGLEFAN, 2, q, sizeof(V));
				d->SetTexture(0, NULL);
				d->SetTexture(1, NULL);
			}
		}
		Run([](void*) { Capture(0); vglSwapBuffers(GL_FALSE); }, NULL);
		if (pBase) pBase->Release();
		if (pBump) pBump->Release();
		if (pTo) pTo->Release();
		if (pDrawn) pDrawn->Release();
		if (pBack) pBack->Release();
		if (pDepth) pDepth->Release();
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

	// --- The drawing thread ------------------------------------------------

	// Whether a thread really runs on the fourth core: vitaGL does not look at
	// what creating its collector returns, and without one it stops for good
	// after a few frames. A thread that took a thousandth of a second to run
	// is noted: the system uses that core too.
	bool TryFourthCore()
	{
		if (!g_bNolf2FourthCore)
			return false;
		static int s_nMask;
		static SceUID s_Ran;
		s_Ran = sceKernelCreateSema("nolf2 core 3", 0, 0, 1, NULL);
		const SceUID n = sceKernelCreateThread("nolf2_core3", [](SceSize, void*) -> int
		{
			s_nMask = sceKernelGetThreadCpuAffinityMask(sceKernelGetThreadId());
			sceKernelSignalSema(s_Ran, 1);
			return sceKernelExitDeleteThread(0);
		}, 0x10000100, 0x4000, 0, SCE_KERNEL_CPU_MASK_SYSTEM, NULL);
		SceUInt nTimeout = 500000;
		const uint64_t nStart = Now();
		const bool bRan = n >= 0 && sceKernelStartThread(n, 0, NULL) >= 0 && sceKernelWaitSema(s_Ran, 1, &nTimeout) >= 0
			&& s_nMask == SCE_KERNEL_CPU_MASK_SYSTEM;
		nolf2_log("d3d8: a thread on core 3: 0x%08x, mask 0x%x, %u us: %s", (unsigned)n, (unsigned)s_nMask, (unsigned)(Now() - nStart),
			bRan ? "it runs" : "NOT USED, vitaGL's collector goes on core 2");
		return bRan;
	}

	// pSamples: the screen's samples a pixel. vitaGL takes them once in a
	// process: a change in the menu is seen at the next start
	void StartGL(void* pSamples)
	{
		const UINT nSamples = *(const UINT*)pSamples;
		LogMemory("before vitaGL");
		vglSetShaderCachePath("ux0:data/nolf2/shader_cache");
		// The core with nothing else to do; without a fourth, the preparing thread's
		vglSetupGarbageCollector(0x10000100, TryFourthCore() ? SCE_KERNEL_CPU_MASK_SYSTEM : SCE_KERNEL_CPU_MASK_USER_2);
		// The game draws to a texture more than once a frame, and comes back to
		// the screen each time: scenes for each
		vglSetupRenderTargetScenesNum(8, 8);
		// 24 MB of main memory stay out of vitaGL's pools, for threads and the
		// system's libraries; with movies, all the contiguous memory too, which
		// the decoder needs (platform/video/bink_vita.cpp)
		const GLboolean bOK = vglInitWithCustomThreshold(0, 960, 544, 24 * 1024 * 1024, 0, nolf2_movies_planned() ? INT_MAX : 0, 0,
			nSamples >= 4 ? SCE_GXM_MULTISAMPLE_4X : nSamples >= 2 ? SCE_GXM_MULTISAMPLE_2X : SCE_GXM_MULTISAMPLE_NONE);
		LogMemory("after vitaGL");
		// GL_TRUE means that it fell back to a smaller size
		nolf2_log("d3d8: vitaGL started (%d), %u samples a pixel, vendor %s", (int)bOK, nSamples, (const char*)glGetString(GL_VENDOR));
		vglWaitVblankStart(GL_TRUE);
		ForgetState();
		glEnable(GL_SCISSOR_TEST);
		CheckError("start");
		const uint64_t nClock = Now();
		for (UINT i = 0; i < 1000; ++i)
			Now();
		nolf2_log("d3d8: reading the clock takes %u ns", (unsigned)(Now() - nClock));
	}

	// g_sLevel's. With the other threads idle: the state is the preparing one's
	void MakeKnown()
	{
		const uint64_t nStart = Now();
		IDirect3DDevice8* p = g_pState;
		std::vector<std::string> aLines;
		for (const KnownLevel& l : k_aKnownLevels)
			if (g_sLevel == l.pName)
				for (const char* pAt = l.pStates; *pAt;)
				{
					char* pEnd;
					aLines.push_back(k_aKnown[strtoul(pAt, &pEnd, 10)]);
					pAt = pEnd;
				}
		if (FILE* f = fopen(k_pKnownFile, "r"))
		{
			char a[1200];
			const size_t n = g_sLevel.size();
			while (fgets(a, sizeof(a), f))
				if (!strncmp(a, g_sLevel.c_str(), n) && a[n] == ' ')
					aLines.push_back(std::string(a + n + 1, strcspn(a + n + 1, "\r\n")));
			fclose(f);
		}
		const Nolf2D3DState State = p->m_State;
		D3DLIGHT8 aLights[NOLF2_D3D_LIGHTS];
		bool aLightOn[NOLF2_D3D_LIGHTS];
		memcpy(aLights, p->m_aLights, sizeof(aLights));
		for (UINT i = 0; i < NOLF2_D3D_LIGHTS; ++i)
			aLightOn[i] = p->m_aLightOn[i];
		UINT nBad = 0;
		g_bKnowing = true;
		for (const std::string& s : aLines)
		{
			DWORD nBlend;
			if (SetDescribed(p, s.c_str(), nBlend))
				FindProgram(p, nBlend);
			else
				++nBad;
		}
		g_bKnowing = false;
		p->m_State = State;
		memcpy(p->m_aLights, aLights, sizeof(aLights));
		for (UINT i = 0; i < NOLF2_D3D_LIGHTS; ++i)
			p->m_aLightOn[i] = aLightOn[i];
		static UINT s_nMade, s_nFreed;
		s_nMade = s_nFreed = 0;
		Run([](void*)
		{
			// vitaGL holds no more than 1024 programs. Those of the levels before
			// go when there would be few left; asked for again, one is made again
			// from its shaders, which stay
			UINT nAll = 0;
			for (auto& it : g_Programs)
				nAll += it.second->nName || it.second->nLevel == g_nLevel;
			if (nAll > k_nMaxPrograms)
				for (auto& it : g_Programs)
				{
					Program* p = it.second;
					if (!p->nName || p->nLevel == g_nLevel)
						continue;
					glDeleteProgram(p->nName);
					p->nName = 0;
					p->bMade = p->bSet = false;
					p->nVCAge = p->nFCAge = 0;
					++s_nFreed;
				}
			for (auto& it : g_Programs)
				// (not those just freed: all of them again would pass the 1024)
				if (!it.second->bMade && it.second->nLevel == g_nLevel)
				{
					MakeProgram(it.second);
					++s_nMade;
				}
			ForgetState();
		}, NULL);
		const struct mallinfo mi = mallinfo();	// what a level leaves behind shows here
		nolf2_log("d3d8: level %s: heap %u KB taken, %u KB in use", g_sLevel.c_str(), (unsigned)mi.arena >> 10, (unsigned)mi.uordblks >> 10);
		nolf2_log("d3d8: level %s: %u programs known, %u of them made now, %u lines not understood, in %.0f ms; %u in all, %u freed; shaders: %u ready, %u compiled", g_sLevel.c_str(),
			(unsigned)aLines.size(), s_nMade, nBad, (Now() - nStart) / 1000.0, (unsigned)g_Programs.size(), s_nFreed, g_nReady, g_nCompiled);
	}

	// For NOLF2_D3D_CHECK_STATE: whether vitaGL has the pointers not set again
	void CheckPointers(const Nolf2Shader& S, const CmdDraw& d)
	{
		++g_nKept;
		for (UINT i = 0; i < S.nAttrs; ++i)
		{
			const Nolf2Attr& a = S.aAttrs[i];
			GLint nVB = 0, nSize = 0, nStride = 0, nType = 0, bOn = 0;
			void* pAt = NULL;
			glGetVertexAttribiv(i, GL_VERTEX_ATTRIB_ARRAY_BUFFER_BINDING, &nVB);
			glGetVertexAttribiv(i, GL_VERTEX_ATTRIB_ARRAY_SIZE, &nSize);
			glGetVertexAttribiv(i, GL_VERTEX_ATTRIB_ARRAY_STRIDE, &nStride);
			glGetVertexAttribiv(i, GL_VERTEX_ATTRIB_ARRAY_TYPE, &nType);
			glGetVertexAttribiv(i, GL_VERTEX_ATTRIB_ARRAY_ENABLED, &bOn);
			glGetVertexAttribPointerv(i, GL_VERTEX_ATTRIB_ARRAY_POINTER, &pAt);
			if ((GLuint)nVB != d.pVB->nName || nSize != (GLint)a.nSize || nStride != (GLint)d.nStride || !bOn
				|| nType != (a.bColor ? GL_UNSIGNED_BYTE : GL_FLOAT) || (UINT)(uintptr_t)pAt != a.nOffset)
			{
				if (!g_nKeptWrong++)
					fprintf(g_pLog, "%u kept pointer %u wrong: buffer %x for %x, size %d for %u, stride %d for %u, type %x, on %d, at %x for %x\n", g_nFrame, i,
						(unsigned)nVB, (unsigned)d.pVB->nName, nSize, a.nSize, nStride, d.nStride, (unsigned)nType, bOn, (unsigned)(uintptr_t)pAt, a.nOffset);
				return;
			}
		}
	}

	// What a CMD_MORE needs of the draw before it
	struct { bool bDrawn; const WORD* pIndices; UINT nBase; SceGxmPrimitiveType Type; short aRegion[4]; D3DVIEWPORT8 Viewport; } g_Last;

	void SetRegion(const short* pRegion)
	{
		sceGxmSetRegionClip(gxm_context, SCE_GXM_REGION_CLIP_OUTSIDE, pRegion[0], pRegion[1], pRegion[2], pRegion[3]);
	}

	void EndRegion(const D3DVIEWPORT8& v)
	{
		sceGxmSetRegionClip(gxm_context, SCE_GXM_REGION_CLIP_OUTSIDE, v.X, v.Y, v.X + v.Width - 1, v.Y + v.Height - 1);
	}

	// Program, constants, textures and vertices are still the GPU context's:
	// what vitaGL would do again is left out
	void DoMore(const CmdMore& m)
	{
		if (!g_Last.bDrawn)
		{
			++g_Sum.nSkipped;
			return;
		}
		if (g_Last.aRegion[2] >= 0)
			SetRegion(g_Last.aRegion);
		sceGxmDraw(gxm_context, g_Last.Type, (SceGxmIndexFormat)(SCE_GXM_INDEX_FORMAT_U16 + g_Last.nBase), g_Last.pIndices + m.nStart, m.nCount);
		if (g_Last.aRegion[2] >= 0)
			EndRegion(g_Last.Viewport);
	}

	void DoDraw(const CmdDraw& d)
	{
		g_Last.bDrawn = false;
		Program* p = d.pProgram;
		if (p && !p->sState.empty())
		{
			g_sNewStates += g_sLevel + " " + p->sState + "\n";
			p->sState.clear();
		}
		if (p && !p->bMade)
			MakeProgram(p);
		if (!p || !p->nName)
			++g_Sum.nSkipped;
		else
		{
			const Nolf2Shader& S = p->pShader->Desc;
			const float* pConstants = d.pConstants;
			const BYTE* pData = d.pHeap ? d.pHeap : (const BYTE*)(&d + 1);
			SetArea(d.Viewport, (LONG)d.nTargetHeight, S.bRHW);
			SetFixed(d);
			if (g_GL.pProgram != p)
			{
				g_GL.pProgram = p;
				glUseProgram(p->nName);
			}
			if (d.bVC)
			{
				glUniform4fv(p->nVC, S.nVC, pConstants);
				pConstants += S.nVC * 4;
			}
			if (d.bFC)
				glUniform4fv(p->nFC, S.nFC, pConstants);
			for (UINT i = 0; i < NOLF2_D3D_STAGES; ++i)
				if (S.aStages[i].bSampled)
				{
					BindTexture(i, S.aStages[i].bCube ? GL_TEXTURE_CUBE_MAP : GL_TEXTURE_2D, d.aStages[i].pObject->nName);
					UseSampler(i, d.aStages[i].nSampler);
				}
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
			// vitaGL finds the buffer's memory at the draw: a pointer into a buffer
			// is good until the buffer, its stride or the attributes change
			if (d.bVerts || !HasPointers(S, d.pVB->nName, d.nStride))
			{
				glBindBuffer(GL_ARRAY_BUFFER, d.bVerts ? 0 : d.pVB->nName);
				const BYTE* pVerts = d.bVerts ? pData : NULL;
				for (UINT i = 0; i < S.nAttrs; ++i)
				{
					const Nolf2Attr& a = S.aAttrs[i];
					g_GL.aPointers[i] = AttrKey(a);
					glVertexAttribPointer(i, a.nSize, a.bColor ? GL_UNSIGNED_BYTE : GL_FLOAT, a.bColor ? GL_TRUE : GL_FALSE, d.nStride, pVerts + a.nOffset);
				}
				g_GL.nPointers = d.bVerts ? 0 : S.nAttrs;
				g_GL.nVB = d.bVerts ? 0 : d.pVB->nName;
				g_GL.nStride = d.nStride;
			}
			else if (d.nCheck)
				CheckPointers(S, d);
			// The GPU leaves out the tiles outside the region. vitaGL's own
			// region is the scissor's, so it is put back after the draw
			if (d.aRegion[2] >= 0)
				SetRegion(d.aRegion);
			if (!d.bIndexed)
				glDrawArrays(d.Mode, d.nStart, d.nCount);
			else
			{
				// The index of a vertex past the last one an indexed draw reaches is
				// what vitaGL sizes its copy of given vertices by
				glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, d.bIndices ? 0 : d.pIB->nName);
				const BYTE* pIndices = d.bIndices ? pData + d.nVertBytes : (const BYTE*)(uintptr_t)(d.nStart * 2);
				glDrawRangeElementsBaseVertex(d.Mode, d.nMin, d.nMin + d.nVerts - 1, d.nCount, GL_UNSIGNED_SHORT, (void*)pIndices, d.nBase);
			}
			if (d.aRegion[2] >= 0)
				EndRegion(d.Viewport);
			CheckError("draw");
			if (d.bIndexed && !d.bIndices && !d.bVerts)
			{
				g_Last.bDrawn = true;
				g_Last.pIndices = *(const WORD* const*)(uintptr_t)d.pIB->nName;	// vitaGL's vbo starts with its memory
				g_Last.nBase = d.nBase;
				g_Last.Type = d.Mode == GL_TRIANGLES ? SCE_GXM_PRIMITIVE_TRIANGLES : d.Mode == GL_TRIANGLE_STRIP ? SCE_GXM_PRIMITIVE_TRIANGLE_STRIP : SCE_GXM_PRIMITIVE_TRIANGLE_FAN;
				memcpy(g_Last.aRegion, d.aRegion, sizeof(g_Last.aRegion));
				g_Last.Viewport = d.Viewport;
			}
		}
		if (d.pHeap)
			FreeHeap(d.pHeap, d.nVertBytes + (d.bIndices ? d.nCount * 2 : 0));
		g_nConstRead.store(d.nConstantsEnd);
	}

	void DoClear(const CmdClear& c)
	{
		const D3DRECT* pRects = (const D3DRECT*)(&c + 1);
		GLbitfield n = 0;
		if (c.nFlags & D3DCLEAR_TARGET)
		{
			n |= GL_COLOR_BUFFER_BIT;
			glClearColor(((c.Color >> 16) & 255) / 255.0f, ((c.Color >> 8) & 255) / 255.0f, (c.Color & 255) / 255.0f, (c.Color >> 24) / 255.0f);
		}
		if (c.nFlags & D3DCLEAR_ZBUFFER)
		{
			n |= GL_DEPTH_BUFFER_BIT;
			glClearDepthf(c.fZ);
			glDepthMask(GL_TRUE);
			g_GL.nDepth = ~0u;
		}
		if (c.nFlags & D3DCLEAR_STENCIL)
		{
			n |= GL_STENCIL_BUFFER_BIT;
			glClearStencil(c.nStencil & 255);
			glStencilMask(255);
			g_GL.nStencil = ~0u;
		}
		const LONG h = (LONG)c.nTargetHeight;
		SetArea(c.Viewport, h, false);
		if (!c.nRects)
			glClear(n);
		else
		{
			const RECT v = g_GL.Scissor;
			for (DWORD i = 0; i < c.nRects; ++i)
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

	// nolf2_r_verts. The drawing thread makes the blocks, all it is asked for at
	// once, and frees them when nobody has asked for long; a block changes
	// hands by its state
	struct Block
	{
		enum { NONE, MAKING, FREE, TAKEN, DRAWN };
		std::atomic<int> nState;
		GLObject Object;
		BYTE* pBits;
		UINT nBytes, nFrame;	// nFrame: DRAWN: the last that reads it
	};
	enum { k_nBlocks = 7 };	// recorded, in the backend, drawn, and the GPU's
	Block g_aBlocks[k_nBlocks];
	std::atomic<UINT> g_nWantBytes(0), g_nWantAge(0);

	void DoBlocks()
	{
		const UINT nWant = ++g_nWantAge > 600 ? 0 : g_nWantBytes.load();
		if (!nWant)
			g_nWantBytes.store(0);
		bool bMade = false;	// one a frame
		for (Block& b : g_aBlocks)
		{
			int n = b.nState.load();
			if (n == Block::DRAWN && g_nFrame - b.nFrame >= 4)
				b.nState.store(n = Block::FREE);
			if (n == Block::FREE && (!nWant || b.nBytes < nWant) && b.nState.compare_exchange_strong(n, Block::MAKING))
			{
				glDeleteBuffers(1, &b.Object.nName);
				b.Object.nName = 0;
				b.pBits = NULL;
				b.nState.store(n = Block::NONE);
			}
			if (n != Block::NONE || !nWant || bMade)
				continue;
			bMade = true;
			glGenBuffers(1, &b.Object.nName);
			glBindBuffer(GL_ARRAY_BUFFER, b.Object.nName);
			glBufferData(GL_ARRAY_BUFFER, nWant, NULL, GL_STATIC_DRAW);
			b.pBits = (BYTE*)glMapBuffer(GL_ARRAY_BUFFER, GL_WRITE_ONLY);
			glUnmapBuffer(GL_ARRAY_BUFFER);
			if (glGetError() != GL_NO_ERROR || !b.pBits)
			{
				glDeleteBuffers(1, &b.Object.nName);
				b.Object.nName = 0;
				g_nWantBytes.store(0);
				continue;
			}
			b.nBytes = nWant;
			b.nState.store(Block::FREE);
		}
	}

	// The screen's clears wait for its first draw: the frame's textures are
	// drawn in between, and clearing at once would make a scene of its own
	bool g_bOnScreen = true, g_bScreenDrawn;
	std::vector<BYTE> g_aClears;

	void FlushClears()
	{
		g_bScreenDrawn = true;
		for (size_t i = 0; i < g_aClears.size(); i += ((const Cmd*)&g_aClears[i])->nSize)
			DoClear(*(const CmdClear*)&g_aClears[i]);
		g_aClears.clear();
	}

	void DoTarget(const CmdTarget& c)
	{
		g_bOnScreen = !c.pObject;
		glBindFramebuffer(GL_FRAMEBUFFER, c.pObject ? c.pObject->nFramebuffer : g_nScreen);
		memset(&g_GL.Viewport, 0xff, sizeof(g_GL.Viewport));
		memset(&g_GL.Scissor, 0xff, sizeof(g_GL.Scissor));
		CheckError("set target");
	}

	// --- The gamma ramp ----------------------------------------------------

	// The game's ramps are powers (d3d_SetGamma): the exponents, all 1 for none
	float g_aGamma[4] = { 1.0f, 1.0f, 1.0f, 1.0f };

	// The Vita's screen has no ramp of its own to set. With one, the frame is
	// drawn to a texture instead (g_nScreen, what stands for the back buffer),
	// and a last triangle takes it to the screen through the exponents.
	GLuint g_nGammaTexture, g_nGammaFB, g_nGammaProgram;

	void MakeGamma()
	{
		static const char k_aVS[] = "void main(float2 p, out float2 t : TEXCOORD0, out float4 o : POSITION)\n"
			"{ o = float4(p, 0.5, 1.0); t = float2(p.x * 0.5 + 0.5, 0.5 - p.y * 0.5); }";
		static const char k_aFS[] = "uniform sampler2D s0;\nuniform float4 g;\n"
			"float4 main(float2 t : TEXCOORD0) : COLOR { return float4(pow(tex2D(s0, t).rgb, g.rgb), 1.0); }";
		static bool s_bTried;
		if (s_bTried)
			return;
		s_bTried = true;
		const GLuint nVS = Compile(GL_CG_VERTEX_SHADER_EXT, k_aVS), nFS = Compile(GL_CG_FRAGMENT_SHADER_EXT, k_aFS);
		GLint bOK = GL_FALSE;
		if (nVS && nFS)
		{
			g_nGammaProgram = glCreateProgram();
			glAttachShader(g_nGammaProgram, nVS);
			glAttachShader(g_nGammaProgram, nFS);
			glBindAttribLocation(g_nGammaProgram, 0, "p");
			glLinkProgram(g_nGammaProgram);
			glGetProgramiv(g_nGammaProgram, GL_LINK_STATUS, &bOK);
		}
		if (bOK)
		{
			glUseProgram(g_nGammaProgram);
			glUniform1i(glGetUniformLocation(g_nGammaProgram, "s0"), 0);
			glGenTextures(1, &g_nGammaTexture);
			glActiveTexture(GL_TEXTURE0);
			glBindTexture(GL_TEXTURE_2D, g_nGammaTexture);
			glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, 960, 544, 0, GL_RGBA, GL_UNSIGNED_BYTE, NULL);
			glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
			glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
			glGenFramebuffers(1, &g_nGammaFB);
			glNamedFramebufferTexture2D(g_nGammaFB, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, g_nGammaTexture, 0);
		}
		CheckError("making gamma");
		fprintf(g_pLog, "%u gamma: exponents %.2f %.2f %.2f%s\n", g_nFrame, g_aGamma[0], g_aGamma[1], g_aGamma[2], bOK ? "" : ": FAILED");
	}

	void ApplyGamma()
	{
		static const float k_aAt[6] = { -1, -1, 3, -1, -1, 3 };
		glBindFramebuffer(GL_FRAMEBUFFER, 0);
		ForgetState();
		glDisable(GL_BLEND);
		glColorMask(GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE);
		glDisable(GL_DEPTH_TEST);
		glDepthMask(GL_FALSE);
		glDisable(GL_STENCIL_TEST);
		glDisable(GL_POLYGON_OFFSET_FILL);
		glDisable(GL_CULL_FACE);
		glViewport(0, 0, 960, 544);
		glDepthRangef(0.0f, 1.0f);
		glScissor(0, 0, 960, 544);
		glUseProgram(g_nGammaProgram);
		glUniform4fv(glGetUniformLocation(g_nGammaProgram, "g"), 1, g_aGamma);
		glActiveTexture(GL_TEXTURE0);
		glBindTexture(GL_TEXTURE_2D, g_nGammaTexture);
		glBindSampler(0, 0);
		glBindBuffer(GL_ARRAY_BUFFER, 0);
		glEnableVertexAttribArray(0);
		glVertexAttribPointer(0, 2, GL_FLOAT, GL_FALSE, 8, k_aAt);
		glDrawArrays(GL_TRIANGLES, 0, 3);
		ForgetState();
		CheckError("gamma");
	}

	// Between two frames: where the next is drawn
	void ChooseScreen()
	{
		const bool bGamma = g_aGamma[0] != 1.0f || g_aGamma[1] != 1.0f || g_aGamma[2] != 1.0f;
		if (bGamma)
			MakeGamma();
		const GLuint n = bGamma ? g_nGammaFB : 0;
		if (n != g_nScreen || g_bKeepDepth != g_bKept)
			vglSetFramebufferStoreLoadMode(n, g_bKeepDepth, g_bKeepDepth);
		g_bKept = g_bKeepDepth;
		if (n || n != g_nScreen)
		{
			glBindFramebuffer(GL_FRAMEBUFFER, n);
			ForgetState();
		}
		g_nScreen = n;
	}

	void DoPresent(const CmdPresent& c)
	{
		g_nFrame = c.nFrame;
		if (!g_bScreenDrawn)
			FlushClears();
		g_bScreenDrawn = false;
		if (g_nScreen)
			ApplyGamma();
		if (c.bCapture)
			Capture(g_nFrame);
		const uint64_t nStart = Now();
		vglSwapBuffers(GL_FALSE);
		const uint64_t nSwapped = Now();
		ChooseScreen();
		const size_t nFreed = g_FreeTextures.size() + g_FreeBuffers.size();
		for (size_t i = 0; i < g_FreeTextures.size(); ++i)
		{
			if (g_FreeTextures[i]->nFramebuffer)
				glDeleteFramebuffers(1, &g_FreeTextures[i]->nFramebuffer);
			if (g_FreeTextures[i]->nName)
				glDeleteTextures(1, &g_FreeTextures[i]->nName);
			delete g_FreeTextures[i];
		}
		if (!g_FreeTextures.empty())	// a name may come back for another texture
			memset(g_GL.aTextures, 0xff, sizeof(g_GL.aTextures));
		g_FreeTextures.clear();
		for (size_t i = 0; i < g_FreeBuffers.size(); ++i)
		{
			if (g_FreeBuffers[i]->nName)
				glDeleteBuffers(1, &g_FreeBuffers[i]->nName);
			delete g_FreeBuffers[i];
			g_GL.nPointers = 0;	// a name may come back
		}
		g_FreeBuffers.clear();
		DoBlocks();
		CheckError("present");
		const uint64_t nEnd = Now();
		g_Sum.nPresent += nEnd - nStart;
		// What a hitch is made of: this thread's last frame, from a present to the next
		static uint64_t s_nLast;
		static Counts s_Then;
		if (s_nLast && nEnd - s_nLast > 40000)
			nolf2_log("d3d8: frame %u took the drawing thread %.1f ms: waiting for the game %.1f, uploads %.1f (%u KB), compiling %.1f, swap %.1f, after it %.1f (%u freed)",
				g_nFrame, (nEnd - s_nLast) / 1000.0f, (g_Sum.nIdle - s_Then.nIdle) / 1000.0f, (g_Sum.nUpload - s_Then.nUpload) / 1000.0f,
				(g_Sum.nTexBytes + g_Sum.nBufBytes - s_Then.nTexBytes - s_Then.nBufBytes) >> 10,
				(g_Sum.nCompile - s_Then.nCompile) / 1000.0f, (nSwapped - nStart) / 1000.0f, (nEnd - nSwapped) / 1000.0f, (unsigned)nFreed);
		s_nLast = nEnd;
		s_Then = g_Sum;
		if (c.bReport)
		{
			SaveStates();
			const float f = 1.0f / k_nReport;
			const GameCounts& g = c.Game;
			fprintf(g_pLog, "%u per frame: draws %.0f (repeated %.0f, dropped %.0f, skipped %.0f, pixel shaders %.1f), targets %.1f; game: recording %.2f ms, waiting %.2f ms;"
				" preparing %.2f ms; thread: draws %.2f ms, uploads %.2f ms, compiling %.2f ms, present %.2f ms; KB: tex %.1f buffers %.1f |"
				" programs %u, samplers %u, free KB: video %u, main %u, contiguous %u\n",
				g_nFrame, g.nDraws * f, g.nMore * f, g.nDropped * f, (g.nSkipped + g_Sum.nSkipped) * f, g.nPS * f, g.nTargets * f, g.nRecord * f / 1000, g.nWait * f / 1000, c.nPrepare * f / 1000,
				g_Sum.nDraw * f / 1000, g_Sum.nUpload * f / 1000, g_Sum.nCompile * f / 1000, g_Sum.nPresent * f / 1000,
				g_Sum.nTexBytes * f / 1024, g_Sum.nBufBytes * f / 1024, c.nPrograms, (unsigned)g_Samplers.size(),
				(unsigned)(vglMemFree(VGL_MEM_VRAM) >> 10), (unsigned)(vglMemFree(VGL_MEM_RAM) >> 10), (unsigned)(vglMemFree(VGL_MEM_PHYCONT) >> 10));
			static const char* const k_aNames[NOLF2_PROF_COUNT] = {
#define NAME(n, s) s,
				NOLF2_PROF_PARTS(NAME)
#undef NAME
			};
			fprintf(g_pLog, "%u game thread, ms:", g_nFrame);
			for (UINT i = 0; i < NOLF2_PROF_COUNT; ++i)
				fprintf(g_pLog, "%s %s %.2f", i ? "," : "", k_aNames[i], c.aProf[i] * f / 1000);
			fprintf(g_pLog, "\n");
			fprintf(g_pLog, "%u core 3: %u jobs, %u done by the game thread; special fx by type, ms:", g_nFrame, c.nJobs, c.nStolen);
			for (UINT i = 0; i < NOLF2_PROF_FXTYPES; ++i)
				if (c.aFx[i] * f >= 20)
					fprintf(g_pLog, " %u: %.2f", i, c.aFx[i] * f / 1000);
			fprintf(g_pLog, "\n");
			if (g_nFrame % (5 * k_nReport) == 0)	// it walks the free blocks
			{
				const struct mallinfo mi = mallinfo();
				fprintf(g_pLog, "%u heap: %u KB taken, %u in use\n", g_nFrame, (unsigned)mi.arena >> 10, (unsigned)mi.uordblks >> 10);
			}
			if (g_bCheckState)
				fprintf(g_pLog, "%u state check: %u draws differ since the start; pointers kept %u, wrong %u\n", g_nFrame, c.nStateErrors, g_nKept, g_nKeptWrong);
			memset(&g_Sum, 0, sizeof(g_Sum));	// no flush: the card takes longer than a frame
			s_Then = g_Sum;
		}
		sceKernelSignalSema(g_Frames, 1);
	}

	std::atomic<bool> g_bStop(false);
	SceUID g_Stopped = -1;

	// From the watchdog, before it ends the process. The thread may be waiting
	// for commands: it is woken. A hung thread must not keep the process alive.
	void StopDrawing()
	{
		g_bStop.store(true);
		sceKernelSignalSema(g_ToDraw.Wake, 1);
		SceUInt nTimeout = 1000000;
		if (sceKernelWaitSema(g_Stopped, 1, &nTimeout) < 0)
			nolf2_log("d3d8: the drawing thread did not stop");
	}

	int RenderThread(SceSize, void*)
	{
		UINT nRead = 0;
		// The clock is a system call, as dear as some draws: read when the work
		// starts and ends, not at each draw. What is not a draw is taken away
		const auto Others = []() { return g_Sum.nUpload + g_Sum.nCompile + g_Sum.nPresent; };
		uint64_t nStart = Now(), nOthers = 0;
		for (;;)
		{
			if (g_bStop.load())
			{
				glFinish();
				sceKernelSignalSema(g_Stopped, 1);
				sceKernelExitThread(0);
			}
			if (nRead == g_ToDraw.nTo.load())
			{
				g_Sum.nDraw += Now() - nStart - (Others() - nOthers);
				const uint64_t nIdle = Now();
				g_ToDraw.Wait(nRead);
				nStart = Now();
				g_Sum.nIdle += nStart - nIdle;
				nOthers = Others();
				continue;
			}
			const Cmd* c = (const Cmd*)(g_pRing + (nRead & (k_nRing - 1)));
			switch (c->nType)
			{
			case CMD_CALL: ((const CmdCall*)c)->pfn(((const CmdCall*)c)->pArg); break;
			case CMD_TEXTURE: case CMD_BUFFER:
			{
				const uint64_t nStart = Now();
				if (c->nType == CMD_TEXTURE)
					DoTexture(*(const CmdTexture*)c);
				else
					DoBuffer(*(const CmdBuffer*)c);
				g_Sum.nUpload += Now() - nStart;
				break;
			}
			case CMD_DRAW:
				if (g_bOnScreen && !g_bScreenDrawn)
					FlushClears();
				DoDraw(*(const CmdDraw*)c);
				break;
			case CMD_MORE: DoMore(*(const CmdMore*)c); break;
			case CMD_CLEAR:
				if (g_bOnScreen && !g_bScreenDrawn)
					g_aClears.insert(g_aClears.end(), (const BYTE*)c, (const BYTE*)c + c->nSize);
				else
					DoClear(*(const CmdClear*)c);
				break;
			case CMD_TARGET: DoTarget(*(const CmdTarget*)c); break;
			case CMD_PRESENT:	// which starts the sums again
				g_Sum.nDraw += Now() - nStart - (Others() - nOthers);
				DoPresent(*(const CmdPresent*)c);
				nStart = Now();
				nOthers = Others();
				break;
			case CMD_FREE_TEXTURE: g_FreeTextures.push_back(((const CmdFree*)c)->pObject); break;
			case CMD_FREE_BUFFER: g_FreeBuffers.push_back(((const CmdFree*)c)->pObject); break;
			default: break;
			}
			nRead += c->nSize;
			g_nRead.store(nRead);
		}
		return 0;
	}
}

extern void (*g_pfnNolf2StopDrawing)();	// vita_main.cpp

#ifndef NOLF2_MEASURE
static int LogErrors(void*, const char* p, int n)
{
	const std::string s(p, n);
	static int s_nLeft = 200;	// one that comes every frame must not fill the card
	for (const char* pWord : { "error", "did not", "not drawn", "FAIL", "wrong" })
		if (s.find(pWord) != std::string::npos && s_nLeft > 0)
		{
			--s_nLeft;
			nolf2_log("d3d8: %.*s", (int)s.find_last_not_of('\n') + 1, s.c_str());
			break;
		}
	return n;
}
#endif

bool nolf2_r_init(IDirect3DDevice8* pDevice)
{
	if (g_bInit)	// vitaGL starts once in a process
	{
		Lock l;
		Run([](void*) { ForgetState(); }, NULL);
		return true;
	}
#ifdef NOLF2_MEASURE
	g_pLog = fopen("d3d8.log", "w");
	if (g_pLog)
		setvbuf(g_pLog, NULL, _IOFBF, 64 * 1024);	// a write to the card can take a frame
#else	// a write to the card can stop the game for 0.4 s: only what went wrong, in log.txt
	g_pLog = funopen(NULL, NULL, LogErrors, NULL, NULL);
	if (g_pLog)
		setvbuf(g_pLog, NULL, _IOLBF, 1024);
#endif
	g_pRing = (BYTE*)memalign(16, k_nRing);
	if (!g_pLog || !g_pRing)
		return false;
	sceKernelCreateLwMutex(&g_Mutex, "d3d8", SCE_KERNEL_MUTEX_ATTR_RECURSIVE, 0, NULL);
	g_pConst = (BYTE*)memalign(16, k_nConst);
	if (!g_pConst)
		return false;
	g_pState = new IDirect3DDevice8(pDevice->m_pD3D, pDevice->m_PP);
	g_ToPrepare.Wake = sceKernelCreateSema("d3d8 prepare", 0, 0, 1, NULL);
	g_ToDraw.Wake = sceKernelCreateSema("d3d8 draw", 0, 0, 1, NULL);
	g_Done = sceKernelCreateSema("d3d8 done", 0, 0, 1, NULL);
	g_Frames = sceKernelCreateSema("d3d8 frames", 0, 1, 2, NULL);
	// The game has core 0, the scene's backend (nolf2_frame.cpp) core 2; these
	// two are the lightest, and share core 1
	const SceUID nThread = sceKernelCreateThread("nolf2_draw", RenderThread, 0x10000100, 1024 * 1024, 0,
		SCE_KERNEL_CPU_MASK_USER_1, NULL);
	SortStates();
	const SceUID nPrepare = sceKernelCreateThread("nolf2_prepare", PrepareThread, 0x10000100, 256 * 1024, 0,
		SCE_KERNEL_CPU_MASK_USER_1, NULL);
	if (g_ToPrepare.Wake < 0 || g_ToDraw.Wake < 0 || g_Done < 0 || g_Frames < 0 || nThread < 0 || nPrepare < 0
		|| sceKernelStartThread(nThread, 0, NULL) < 0 || sceKernelStartThread(nPrepare, 0, NULL) < 0)
	{
		nolf2_log("d3d8: no drawing threads (0x%08x, 0x%08x)", (unsigned)nThread, (unsigned)nPrepare);
		return false;
	}
	const int nMask = sceKernelChangeThreadCpuAffinityMask(sceKernelGetThreadId(), SCE_KERNEL_CPU_MASK_USER_0);
	nolf2_log("d3d8: the game on core 0, drawing on 1, preparing on 2 (0x%08x)", (unsigned)nMask);
	Lock l;
	UINT nSamples = (UINT)pDevice->m_PP.MultiSampleType;
	Run(StartGL, &nSamples);
	MakeKnown();
	g_bInit = true;
	atexit(AtExit);
	g_Stopped = sceKernelCreateSema("nolf2_stopped", 0, 0, 1, NULL);
	if (g_Stopped >= 0)
		g_pfnNolf2StopDrawing = StopDrawing;
	if (FILE* f = fopen("checkstate.txt", "r"))
	{
		fclose(f);
		g_bCheckState = true;
		nolf2_log("d3d8: checking the state's copy: timings are not to be used");
	}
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

static UINT CountBits(const DWORD* p, UINT nBits)
{
	UINT n = 0;
	for (; nBits >= 32; nBits -= 32)
		n += __builtin_popcount(*p++);
	return nBits ? n + __builtin_popcount(*p & ((1u << nBits) - 1)) : n;
}

template <class F> static void EachBit(const DWORD* p, UINT nBits, F f)
{
	for (UINT nAt = 0; nAt < nBits; nAt += 32)
	{
		DWORD n = *p++;
		if (nBits - nAt < 32)
			n &= (1u << (nBits - nAt)) - 1;
		for (; n; n &= n - 1)
			f(nAt + __builtin_ctz(n));
	}
}

namespace
{
	// The state that has no mark of its having changed, as of the last draw
	struct LastDraw
	{
		UINT nEnd;	// where the ring was after it
		const IDirect3DDevice8* pDevice;
		GLObject *pVB, *pIB;
		D3DPRIMITIVETYPE Type;
		UINT nStride, nBase;
		DWORD nFVF;
		D3DVIEWPORT8 Viewport;
		IDirect3DBaseTexture8* aTextures[NOLF2_D3D_STAGES];
		IDirect3DSurface8 *pTarget, *pDepth;
		short aRegion[4];
		bool aLightOn[NOLF2_D3D_LIGHTS];

		void Set(const IDirect3DDevice8* p, const Nolf2D3DDraw& d, GLObject* pV, GLObject* pI)
		{
			const Nolf2D3DState& s = p->m_State;
			nEnd = g_nWrite;
			pDevice = p;
			pVB = pV;
			pIB = pI;
			Type = d.Type;
			nStride = d.nStride;
			nBase = s.nBaseVertex;
			nFVF = s.nVertexShader;
			Viewport = s.Viewport;
			memcpy(aTextures, s.aTextures, sizeof(aTextures));
			pTarget = p->m_pTarget;
			pDepth = p->m_pDepth;
			memcpy(aRegion, g_aRegion, sizeof(aRegion));
			if (s.aRS[D3DRS_LIGHTING])
				memcpy(aLightOn, p->m_aLightOn, sizeof(aLightOn));
		}
		// The render states are known to be the same: so is D3DRS_LIGHTING
		bool IsSame(const IDirect3DDevice8* p, const Nolf2D3DDraw& d, GLObject* pV, GLObject* pI) const
		{
			const Nolf2D3DState& s = p->m_State;
			return pVB == pV && pIB == pI && pDevice == p && Type == d.Type && nStride == d.nStride && nBase == s.nBaseVertex && nFVF == s.nVertexShader
				&& !memcmp(&Viewport, &s.Viewport, sizeof(Viewport)) && !memcmp(aTextures, s.aTextures, sizeof(aTextures))
				&& pTarget == p->m_pTarget && pDepth == p->m_pDepth && !memcmp(aRegion, g_aRegion, sizeof(aRegion))
				&& (!s.aRS[D3DRS_LIGHTING] || !memcmp(aLightOn, p->m_aLightOn, sizeof(aLightOn)));
		}
	};
}

void nolf2_r_draw(IDirect3DDevice8* pDevice, const Nolf2D3DDraw& Draw)
{
	Nolf2D3DDraw d = Draw;
	Lock l;
	// Reading the clock is a system call: one draw in eight stands for the rest
	static UINT s_nDraw;
	const bool bTime = !(++s_nDraw & 7);
	const uint64_t nStart = bTime ? Now() : 0, nWaited = g_Game.nWait;
	++g_Game.nDraws;
	if (g_bDrop)
	{
		++g_Game.nDropped;
		return;
	}
	Nolf2D3DState& s = pDevice->m_State;
	if (!s.Viewport.Width || !s.Viewport.Height)
	{
		++g_Game.nSkipped;
		return;
	}
	// What the draw reads goes before it. The textures the shader may sample
	bool bOK = true;
	UINT nStages = s.nPixelShader ? NOLF2_PS_STAGES : 0;
	if (s.nPixelShader)
		++g_Game.nPS;
	else
		while (nStages < NOLF2_D3D_STAGES && s.aTSS[nStages][D3DTSS_COLOROP] != D3DTOP_DISABLE)
			++nStages;
	for (UINT i = 0; bOK && i < nStages; ++i)
		if (s.aTextures[i])
			bOK = SendTexture(s.aTextures[i]);
	// The shadows and the moving lights append a few indices to a large buffer
	// before each draw: those the draw reads go with it, not all the buffer
	if (d.bIndexed && !d.pIndices && s.pIndices && s.pIndices->m_pBits && (s.pIndices->m_Desc.Usage & D3DUSAGE_DYNAMIC)
		&& (d.nStart + nolf2_prim_verts(d.Type, d.nPrims)) * 2 <= s.pIndices->m_Desc.Size)
	{
		d.pIndices = (const WORD*)s.pIndices->m_pBits + d.nStart;
		d.nStart = 0;
	}
	// ... and so do the particles with vertices, a few quads at a time: a draw
	// that reaches a small part of a buffer written since takes that part
	UINT nFirst = 0;	// what its indices count from
	IDirect3DVertexBuffer8* pStream = s.aStreams[0].p;
	if (!d.pVerts && pStream && pStream->m_pBits && (pStream->m_Desc.Usage & D3DUSAGE_DYNAMIC) && pStream->m_nDirtyLo < pStream->m_nDirtyHi
		&& (!d.bIndexed || d.pIndices || (s.pIndices && s.pIndices->m_pBits)))
	{
		const UINT nIndices = nolf2_prim_verts(d.Type, d.nPrims);
		const UINT nAt = (d.bIndexed ? s.nBaseVertex + d.nMin : d.nStart) * d.nStride;
		const UINT nBytes = (d.bIndexed ? d.nVerts : nIndices) * d.nStride;
		if (nBytes <= pStream->m_Desc.Size / 2 && nAt + nBytes <= pStream->m_Desc.Size
			&& (!d.bIndexed || d.pIndices || (d.nStart + nIndices) * 2 <= s.pIndices->m_Desc.Size))
		{
			d.pVerts = pStream->m_pBits + nAt;
			if (d.bIndexed)
			{
				if (!d.pIndices)
					d.pIndices = (const WORD*)s.pIndices->m_pBits + d.nStart;
				nFirst = d.nMin;
				d.nMin = 0;
			}
			d.nStart = 0;
		}
	}
	GLObject *pVB = NULL, *pIB = NULL;
	if (d.pVerts && !d.bIndexed)
		for (Block& b : g_aBlocks)
			if (b.nState.load() == Block::TAKEN && (const BYTE*)d.pVerts >= b.pBits && (const BYTE*)d.pVerts < b.pBits + b.nBytes)
			{
				d.nStart += ((const BYTE*)d.pVerts - b.pBits) / d.nStride;
				d.pVerts = NULL;
				pVB = &b.Object;
				break;
			}
	if (bOK && !d.pVerts && !pVB)
		bOK = (pVB = SendBuffer(s.aStreams[0].p, false)) != NULL;
	if (bOK && d.bIndexed && !d.pIndices)
		bOK = (pIB = SendBuffer(s.pIndices, true)) != NULL;
	const UINT nCount = nolf2_prim_verts(d.Type, d.nPrims);
	const UINT nVertBytes = d.pVerts ? ((d.bIndexed ? d.nMin + d.nVerts : d.nStart + nCount) * d.nStride + 15) & ~15u : 0;
	const UINT nGiven = nVertBytes + (d.pIndices ? nCount * 2 : 0);
	BYTE* pHeap = NULL;
	if (bOK && nGiven > k_nInline)
		bOK = (pHeap = AllocHeap(nGiven)) != NULL;
	if (!bOK)
	{
		++g_Game.nSkipped;
		return;
	}

	Nolf2D3DDirty& D = pDevice->m_Dirty;
	const UINT nRS = CountBits(D.aRS, NOLF2_D3D_RS), nLights = CountBits(D.aLights, NOLF2_D3D_LIGHTS);
	const UINT nMatrices = CountBits(D.aWorld, NOLF2_D3D_WORLDS) + __builtin_popcount(D.nOther & 0x3ff);
	UINT nTSS = 0;
	for (UINT i = 0; i < NOLF2_D3D_STAGES; ++i)
		nTSS += CountBits(&D.aTSS[i], NOLF2_D3D_TSS);
	const bool bMaterial = (D.nOther & NOLF2_DIRTY_MATERIAL) != 0;

	// Nothing recorded since the last draw and nothing changed but the indices
	// it takes: a word about them does
	const bool bPlain = pVB && pIB && !s.nPixelShader && (UINT)d.Type >= D3DPT_TRIANGLELIST && nCount >= 3;
	static LastDraw s_Last;
	if (bPlain && s_Last.nEnd == g_nWrite && !(nRS | nLights | nMatrices | nTSS | D.nOther) && s_Last.IsSame(pDevice, d, pVB, pIB))
	{
		CmdMore* c = Push<CmdMore>(CMD_MORE);
		c->nStart = d.nStart;
		c->nCount = nCount;
		c->nCheck = g_bCheckState ? StateCheck(pDevice) : 0;
		s_Last.nEnd = g_nWrite;
		++g_Game.nMore;
		if (++g_nUnpublished >= 32)
			Publish();
		if (bTime)
			g_Game.nRecord += 8 * (Now() - nStart - (g_Game.nWait - nWaited));
		return;
	}
	const UINT nState = pHeap ? 0 : (nGiven + 3) & ~3u;

	static const GLenum k_aMode[7] = { GL_POINTS, GL_POINTS, GL_LINES, GL_LINE_STRIP, GL_TRIANGLES, GL_TRIANGLE_STRIP, GL_TRIANGLE_FAN };
	CmdDraw* c = Push<CmdDraw>(CMD_DRAW, nState + (nRS + nTSS) * 8 + nMatrices * 68 + nLights * (4 + sizeof(D3DLIGHT8))
		+ (bMaterial ? sizeof(D3DMATERIAL8) : 0) + (s.nPixelShader ? 4 * 16 : 0));
	c->nFVF = s.nVertexShader;
	c->nPixelShader = s.nPixelShader;
	c->nCheck = g_bCheckState ? StateCheck(pDevice) : 0;
	memcpy(c->aTexKind, s.aTexKind, sizeof(c->aTexKind));
	memset(c->aLightOn, 0, sizeof(c->aLightOn));
	if (s.aRS[D3DRS_LIGHTING])	// without, they change nothing
		for (UINT i = 0; i < NOLF2_D3D_LIGHTS; i += 4)
		{
			DWORD n;	// four flags, a byte each: most are off
			memcpy(&n, &pDevice->m_aLightOn[i], 4);
			if (n)
				c->aLightOn[i >> 5] |= (n * 0x10204080u >> 28) << (i & 31);
		}
	c->nState = nState;
	c->nRS = nRS;
	c->nTSS = nTSS;
	c->nMatrices = nMatrices;
	c->nLights = nLights;
	c->bMaterial = bMaterial;
	c->bOpaque = pDevice->m_pTarget != pDevice->m_pBack && pDevice->m_pTarget->m_Desc.Format != D3DFMT_A8R8G8B8;
	c->bNoDepth = !pDevice->m_pDepth;
	DWORD* w = (DWORD*)((BYTE*)(c + 1) + nState);
	EachBit(D.aRS, NOLF2_D3D_RS, [&](UINT i) { *w++ = i; *w++ = s.aRS[i]; });
	for (UINT n = 0; n < NOLF2_D3D_STAGES; ++n)
		EachBit(&D.aTSS[n], NOLF2_D3D_TSS, [&](UINT i) { *w++ = n << 8 | i; *w++ = s.aTSS[n][i]; });
	const auto Matrix = [&](DWORD n) { *w++ = n; memcpy(w, &StateMatrix(pDevice, n), 64); w += 16; };
	EachBit(&D.nOther, 10, [&](UINT i) { Matrix(i < 8 ? D3DTS_TEXTURE0 + i : i == 8 ? D3DTS_VIEW : D3DTS_PROJECTION); });
	EachBit(D.aWorld, NOLF2_D3D_WORLDS, [&](UINT i) { Matrix(256 + i); });
	EachBit(D.aLights, NOLF2_D3D_LIGHTS, [&](UINT i) { *w++ = i; memcpy(w, &pDevice->m_aLights[i], sizeof(D3DLIGHT8)); w += sizeof(D3DLIGHT8) / 4; });
	if (bMaterial)
	{
		memcpy(w, &s.Material, sizeof(D3DMATERIAL8));
		w += sizeof(D3DMATERIAL8) / 4;
	}
	if (s.nPixelShader)
		memcpy(w, s.aPSConst, 4 * 16);
	memset(&D, 0, sizeof(D));
	c->Viewport = s.Viewport;
	c->nTargetHeight = pDevice->m_pTarget->m_Desc.Height;
	memcpy(c->aRegion, g_aRegion, sizeof(c->aRegion));
	if (pDevice->m_pTarget != pDevice->m_pBack)
		c->aRegion[2] = -1;
	for (UINT i = 0; i < nStages; ++i)
		if (IDirect3DBaseTexture8* t = s.aTextures[i])
		{
			const bool bCube = t->m_Type == D3DRTYPE_CUBETEXTURE;
			c->aStages[i].pObject = (GLObject*)(uintptr_t)(bCube ? ((IDirect3DCubeTexture8*)t)->m_nGLName : ((IDirect3DTexture8*)t)->m_nGLName);
			c->aLevels[i] = (BYTE)(bCube ? 1 : t->m_nLevels);
		}
	c->pVB = pVB;
	c->pIB = pIB;
	c->Mode = k_aMode[(UINT)d.Type % 7];
	c->nStart = d.nStart;
	c->nCount = nCount;
	c->nMin = d.nMin;
	c->nVerts = d.nVerts;
	c->nBase = d.pVerts ? 0 : s.nBaseVertex;
	c->nStride = d.nStride;
	c->nVertBytes = nVertBytes;
	c->bIndexed = d.bIndexed;
	c->bVerts = d.pVerts != NULL;
	c->bIndices = d.pIndices != NULL;
	c->pHeap = pHeap;
	BYTE* pTo = pHeap ? pHeap : (BYTE*)(c + 1);
	if (d.pVerts)
		memcpy(pTo, d.pVerts, (d.bIndexed ? d.nMin + d.nVerts : d.nStart + nCount) * d.nStride);
	if (d.pIndices && !nFirst)
		memcpy(pTo + nVertBytes, d.pIndices, nCount * 2);
	else if (d.pIndices)
		for (UINT i = 0; i < nCount; ++i)
			((WORD*)(pTo + nVertBytes))[i] = (WORD)(((const WORD*)d.pIndices)[i] - nFirst);
	if (bPlain)
		s_Last.Set(pDevice, d, pVB, pIB);
	else
		s_Last.pVB = NULL;
	if (++g_nUnpublished >= 32)
		Publish();
	if (bTime)
		g_Game.nRecord += 8 * (Now() - nStart - (g_Game.nWait - nWaited));
}

void nolf2_r_clear(IDirect3DDevice8* pDevice, DWORD nRects, const D3DRECT* pRects, DWORD Flags, D3DCOLOR Color, float Z, DWORD Stencil)
{
	Lock l;
	if (g_bDrop)
		return;
	const D3DSURFACE_DESC& Target = pDevice->m_pTarget->m_Desc;
	if (pDevice->m_pTarget != pDevice->m_pBack && Target.Format != D3DFMT_A8R8G8B8)
		Color |= 0xff000000;	// what reading a texture without alpha gives
	if (!pDevice->m_pDepth)
		Flags &= ~(D3DCLEAR_ZBUFFER | D3DCLEAR_STENCIL);
	if (!Flags)
		return;
	if (!pRects)
		nRects = 0;
	CmdClear* c = Push<CmdClear>(CMD_CLEAR, nRects * sizeof(D3DRECT));
	c->nRects = nRects;
	c->nFlags = Flags;
	c->Color = Color;
	c->fZ = Z;
	c->nStencil = Stencil;
	c->Viewport = pDevice->m_State.Viewport;
	c->nTargetHeight = pDevice->m_pTarget->m_Desc.Height;
	if (nRects)
		memcpy(c + 1, pRects, nRects * sizeof(D3DRECT));
}

void nolf2_r_set_target(IDirect3DDevice8* pDevice)
{
	Lock l;
	static bool s_bBack = true;	// where the commands so far leave it
	const bool bBack = pDevice->m_pTarget == pDevice->m_pBack;
	IDirect3DBaseTexture8* pOwner = pDevice->m_pTarget->m_pOwner;
	g_bDrop = !bBack && (!pOwner || pOwner->m_Type != D3DRTYPE_TEXTURE);
	if (g_bDrop || (bBack && s_bBack))
		return;
	GLObject* pObject = bBack ? NULL : SendTarget((IDirect3DTexture8*)pOwner);
	Push<CmdTarget>(CMD_TARGET)->pObject = pObject;
	s_bBack = bBack;
	g_Game.nTargets += !bBack;
}

void nolf2_r_level(const char* pName)
{
	if (!g_bInit)
		return;
	Lock l;
	Run([](void*) { SaveStates(); }, NULL);
	g_sLevel = *pName ? pName : "-";
	++g_nLevel;
	MakeKnown();
}

namespace
{
	// What the game may still ask for. The video memory alone isn't enough for
	// some levels: vitaGL goes on in the others, there as at the first draw
	const UINT k_nLeave = 16 * 1024 * 1024, k_nStep = 2 * 1024 * 1024;

	struct Sent
	{
		UINT nTextures, nBytes, nStep, nBuffers, nBufBytes;
		size_t nFree;
		static void Free(void* p) { ((Sent*)p)->nFree = vglMemFree(VGL_MEM_VRAM) + vglMemFree(VGL_MEM_RAM) + vglMemFree(VGL_MEM_PHYCONT); }
		bool Room(UINT n) const { return nFree >= nStep + n + k_nLeave; }
		void Add(UINT n)
		{
			if ((nStep += n) >= k_nStep)
			{
				Run(Free, this);
				nStep = 0;
			}
		}
	};

	template <class T> bool SendFixed(T* p, bool bIndices, Sent& s)
	{
		if ((p->m_Desc.Usage & D3DUSAGE_DYNAMIC) || p->m_nDirtyLo >= p->m_nDirtyHi)
			return true;
		if (!s.Room(p->m_Desc.Size) || !SendBuffer(p, bIndices))
			return false;
		++s.nBuffers;
		s.nBufBytes += p->m_Desc.Size;
		s.Add(p->m_Desc.Size);
		return true;
	}
}

void nolf2_r_textures()
{
	if (!g_bInit)
		return;
	Lock l;
	const uint64_t nStart = Now();
	Sent s = {};
	Run(Sent::Free, &s);
	// The world's and the models' vertices first: few bytes, but where the view
	// changes all that it shows would go at once
	nolf2_each_buffer([](IDirect3DResource8* p, void* pArg)
	{
		return p->m_Type == D3DRTYPE_VERTEXBUFFER ? SendFixed((IDirect3DVertexBuffer8*)p, false, *(Sent*)pArg)
			: SendFixed((IDirect3DIndexBuffer8*)p, true, *(Sent*)pArg);
	}, &s);
	// The last made go first: the lightmaps, then the level's, then the menu's
	Run(Sent::Free, &s);
	s.nStep = 0;
	nolf2_each_texture([](IDirect3DBaseTexture8* p, void* pArg)
	{
		Sent& s = *(Sent*)pArg;
		if (!p->m_bNew)
			return true;
		const bool bCube = p->m_Type == D3DRTYPE_CUBETEXTURE;
		UINT nBytes = 0;
		bool bBits = false;
		for (UINT i = 0; i < (bCube ? 6 : p->m_nLevels); ++i)
		{
			const IDirect3DSurface8* f = bCube ? ((IDirect3DCubeTexture8*)p)->m_aFaces[i][0] : ((IDirect3DTexture8*)p)->m_aLevels[i];
			if (f->m_Desc.Pool == D3DPOOL_SYSTEMMEM || (f->m_Desc.Usage & D3DUSAGE_RENDERTARGET))
				return true;
			nBytes += f->m_Desc.Size;
			bBits |= f->m_bDirty;
		}
		if (!bBits)
			return true;
		if (!s.Room(nBytes) || !SendTexture(p))
			return false;
		++s.nTextures;
		s.nBytes += nBytes;
		s.Add(nBytes);
		return true;
	}, &s);
	Run(Sent::Free, &s);
	nolf2_log("d3d8: %u textures of the level sent, %u KB, and %u buffers, %u KB, in %.0f ms; %u KB of the GPU's memory left",
		s.nTextures, s.nBytes >> 10, s.nBuffers, s.nBufBytes >> 10, (Now() - nStart) / 1000.0f, (unsigned)(s.nFree >> 10));
}

// vitaGL makes the render target and the depth buffer as the first scene
// begins, and a clear begins one
void nolf2_r_warm_target(IDirect3DTexture8* p)
{
	if (!p || !g_bInit)
		return;
	Lock l;
	GLObject* pObject = SendTarget(p);
	CmdCall* c = Push<CmdCall>(CMD_CALL);
	c->pArg = pObject;
	c->pfn = [](void* pArg)
	{
		const uint64_t nStart = Now();
		glBindFramebuffer(GL_FRAMEBUFFER, ((GLObject*)pArg)->nFramebuffer);
		glDisable(GL_SCISSOR_TEST);
		glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT | GL_STENCIL_BUFFER_BIT);
		glEnable(GL_SCISSOR_TEST);
		glBindFramebuffer(GL_FRAMEBUFFER, g_nScreen);
		ForgetState();
		CheckError("warm target");
		fprintf(g_pLog, "%u target ready in %.1f ms\n", g_nFrame, (Now() - nStart) / 1000.0f);
	};
	Publish();
}

void nolf2_r_keep_depth(bool bKeep)
{
	static bool s_bKeep;
	if (bKeep == s_bKeep || !g_bInit)
		return;
	Lock l;
	s_bKeep = bKeep;
	CmdCall* c = Push<CmdCall>(CMD_CALL);
	c->pArg = (void*)(uintptr_t)bKeep;
	c->pfn = [](void* p) { g_bKeepDepth = p != NULL; };	// from the next frame
}

BYTE* nolf2_r_verts(UINT nBytes)
{
	const UINT nWant = (nBytes + nBytes / 4 + 0x3ffff) & ~0x3ffff;
	if (g_nWantBytes.load() < nBytes)
		g_nWantBytes.store(nWant);
	g_nWantAge.store(0);
	for (Block& b : g_aBlocks)
	{
		int n = Block::FREE;
		if (!b.nState.compare_exchange_strong(n, Block::TAKEN))
			continue;
		if (b.nBytes >= nBytes)
			return b.pBits;
		b.nState.store(Block::FREE);
	}
	return NULL;
}

void nolf2_r_verts_done(BYTE* pBlock)
{
	for (Block& b : g_aBlocks)
		if (b.nState.load() == Block::TAKEN && b.pBits == pBlock)
		{
			Lock l;
			CmdCall* c = Push<CmdCall>(CMD_CALL);
			c->pArg = &b;
			c->pfn = [](void* p)
			{
				((Block*)p)->nFrame = g_nFrame + 1;	// g_nFrame: the last presented
				((Block*)p)->nState.store(Block::DRAWN);
			};
			return;
		}
}

void nolf2_r_region(const RECT* p)
{
	if (p)
	{
		g_aRegion[0] = (short)p->left;
		g_aRegion[1] = (short)p->top;
		g_aRegion[2] = (short)(p->right - 1);
		g_aRegion[3] = (short)(p->bottom - 1);
	}
	else
		g_aRegion[2] = -1;
}

void nolf2_r_gamma(const D3DGAMMARAMP* p)
{
	static float s_aGamma[4] = { 1.0f, 1.0f, 1.0f, 1.0f };
	if (!g_bInit)
		return;
	const WORD* aRamps[3] = { p->red, p->green, p->blue };
	float a[4] = { 1.0f, 1.0f, 1.0f, 1.0f };
	for (int i = 0; i < 3; ++i)
		if (const WORD n = aRamps[i][128])
		{
			a[i] = logf(n / 65535.0f) / logf(128.0f / 255.0f);
			if (fabsf(a[i] - 1.0f) < 0.005f)
				a[i] = 1.0f;
		}
	Lock l;
	memcpy(s_aGamma, a, sizeof(a));
	Run([](void* p) { memcpy(g_aGamma, p, sizeof(g_aGamma)); }, s_aGamma);
}

void nolf2_r_present(IDirect3DDevice8* pDevice)
{
	Lock l;
	// The next frame sends its state whole: a change that two threads made at
	// once, and so was not marked, lasts a frame at most
	Nolf2D3DDirty& D = pDevice->m_Dirty;
	memset(D.aRS, 0xff, sizeof(D.aRS));
	memset(D.aTSS, 0xff, sizeof(D.aTSS));
	D.nOther = ~0u;
	D.aWorld[0] |= 15;	// all a draw blends without a palette
	++g_nGameFrame;
	CmdPresent* c = Push<CmdPresent>(CMD_PRESENT);
	c->nFrame = g_nGameFrame;
	static int s_nLastShot = 0;
	if (g_nNolf2Shot != s_nLastShot)
	{
		s_nLastShot = g_nNolf2Shot;
		g_Captures.insert(g_nGameFrame);
	}
	c->bCapture = g_Captures.count(g_nGameFrame) != 0;
	c->bReport = g_nGameFrame % k_nReport == 0;
	c->Game = g_Game;
	if (c->bReport)
	{
		memset(&g_Game, 0, sizeof(g_Game));
		for (UINT i = 0; i < NOLF2_PROF_COUNT; ++i)
			c->aProf[i] = (UINT)g_aNolf2Prof[i];
		memset(g_aNolf2Prof, 0, sizeof(g_aNolf2Prof));
		for (UINT i = 0; i < NOLF2_PROF_FXTYPES; ++i)
			c->aFx[i] = (UINT)g_aNolf2ProfFx[i];
		memset(g_aNolf2ProfFx, 0, sizeof(g_aNolf2ProfFx));
		nolf2_job_stats(&c->nStolen, &c->nJobs);
	}
	Publish();
	// Until the frame before this one is done
	const uint64_t nStart = Now();
	sceKernelWaitSema(g_Frames, 1, NULL);
	g_Game.nWait += Now() - nStart;
}

void nolf2_r_locked(D3DRESOURCETYPE, UINT) {}

static void FreeObject(CmdType Type, DWORD n)
{
	if (!n)
		return;
	Lock l;
	Push<CmdFree>(Type)->pObject = (GLObject*)(uintptr_t)n;
}

void nolf2_r_free_texture(IDirect3DBaseTexture8* p)
{
	FreeObject(CMD_FREE_TEXTURE, p->m_Type == D3DRTYPE_CUBETEXTURE ? ((IDirect3DCubeTexture8*)p)->m_nGLName : ((IDirect3DTexture8*)p)->m_nGLName);
}

void nolf2_r_free_buffer(D3DRESOURCETYPE, DWORD nGLName) { FreeObject(CMD_FREE_BUFFER, nGLName); }
