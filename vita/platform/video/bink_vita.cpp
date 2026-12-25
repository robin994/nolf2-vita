// Binkw32.dll on the Vita: the twelve functions the engine looks up in it
// (binkvideomgrimpl.cpp, unchanged), over the system's own decoder.
//
// The Vita decodes H.264 in hardware and has no Bink decoder. So the game's
// movies are converted once on the user's computer (tools/movies.py), and
// where the game names Movies\X.bik this plays Movies\X.mp4 with
// SceAvPlayer. A movie that is not there does not open, as on the PC: the
// game goes on to its menu.
//
// Two threads for each movie. The first makes the player's calls, holds each
// picture until its time and turns it from NV12 into the 32-bit pixels of
// the engine's texture; the second plays the sound. The engine's thread waits
// in BinkWait and copies the latest picture.
//
// The way of driving the player (the pictures' memory, enabling the streams
// when it is ready) is that of tekken-tag-native (port/vita/movie_vita.c),
// measured there on the console.

#include <windows.h>

#include <arm_neon.h>
#include <malloc.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <psp2/audioout.h>
#include <psp2/avplayer.h>
#include <psp2/gxm.h>
#include <psp2/io/fcntl.h>
#include <psp2/io/stat.h>
#include <psp2/kernel/processmgr.h>
#include <psp2/kernel/sysmem.h>
#include <psp2/kernel/threadmgr.h>
#include <psp2/sysmodule.h>

#include "nolf2_job.h"
#include "vita_path.h"
#include "../win32/win32_internal.h"
#include "bink_vita.h"

extern "C" {
// In the library's stub, not in VitaSDK's header
int sceAvPlayerStreamCount(SceAvPlayerHandle handle);
int sceAvPlayerEnableStream(SceAvPlayerHandle handle, uint32_t stream);
}

namespace
{
	const unsigned MAX_W = 1280, MAX_H = 720;	// the decoder's, level 3.1
	const uint64_t NO_PICTURE = 5000000;		// us without a picture: give up
	const int MAX_BLOCKS = 16;
	const int GRAIN = 1024;						// frames in a block of AAC

	struct Movie
	{
		// What the engine reads (binkvideomgrimpl.h, struct BINK)
		uint32_t Width, Height, Frames, FrameNum;

		char szPath[256];
		SceAvPlayerHandle hPlayer;
		SceUID hThread, hSound, hLock;
		SceUID aBlock[MAX_BLOCKS];	// the decoder's pictures
		int nReady, nStopped;		// the player's events; atomic, as the next three
		int nEnd;					// no more pictures
		int nClose;					// the engine is done with it
		int nFresh;					// a picture the engine has not copied
		uint32_t* pPicture;			// under hLock
		uint32_t* pNext;
		int nPictures, nSoundBlocks;
		uint64_t nLate, nConvert;
	};

	int Get(const int& n) { return __atomic_load_n(&n, __ATOMIC_ACQUIRE); }
	void Set(int& n, int nValue) { __atomic_store_n(&n, nValue, __ATOMIC_RELEASE); }
	uint64_t Now() { return sceKernelGetProcessTimeWide(); }

	// --- The player's callbacks ---------------------------------------------

	void* Allocate(void*, uint32_t nAlign, uint32_t nSize)
	{
		return memalign(nAlign < 8 ? 8 : nAlign, nSize);
	}

	void Free(void*, void* p)
	{
		free(p);
	}

	void FreeBlock(SceUID nBlock)
	{
		void* p = NULL;
		if (sceKernelGetMemBlockBase(nBlock, &p) >= 0)
			sceGxmUnmapMemory(p);
		sceKernelFreeMemBlock(nBlock);
	}

	// A picture: physically contiguous, mapped for the GPU, a block of its own
	// (nolf2_movies_planned keeps vitaGL off that memory)
	void* AllocatePicture(void* pObject, uint32_t nAlign, uint32_t nSize)
	{
		Movie* m = (Movie*)pObject;
		const uint32_t MB = 0x100000;
		int i = 0;
		while (i < MAX_BLOCKS && m->aBlock[i] >= 0)
			++i;
		if (i == MAX_BLOCKS || !nSize || nAlign > MB || nSize > 16 * MB)
			return NULL;
		nSize = (nSize + MB - 1) & ~(MB - 1);
		void* p = NULL;
		const SceUID n = sceKernelAllocMemBlock("nolf2_movie", SCE_KERNEL_MEMBLOCK_TYPE_USER_MAIN_PHYCONT_NC_RW, nSize, NULL);
		int nError = n;
		if (n >= 0 && (nError = sceKernelGetMemBlockBase(n, &p)) >= 0)
			nError = sceGxmMapMemory(p, nSize, SCE_GXM_MEMORY_ATTRIB_RW);
		if (nError < 0)
		{
			nolf2_log("movie: no memory for a picture: %u bytes, 0x%08x", (unsigned)nSize, (unsigned)nError);
			if (n >= 0)
				sceKernelFreeMemBlock(n);
			return NULL;
		}
		m->aBlock[i] = n;
		return p;
	}

	void FreePicture(void* pObject, void* p)
	{
		Movie* m = (Movie*)pObject;
		const SceUID n = p ? sceKernelFindMemBlockByAddr(p, 0) : -1;
		for (int i = 0; n >= 0 && i < MAX_BLOCKS; ++i)
			if (m->aBlock[i] == n)
			{
				FreeBlock(n);
				m->aBlock[i] = -1;
				return;
			}
	}

	void OnEvent(void* pObject, int32_t nEvent, int32_t, void*)
	{
		Movie* m = (Movie*)pObject;
		// 1 stopped (at the end too), 2 ready, 3 playing, 4 paused, 5 buffering
		if (nEvent == 2)
			Set(m->nReady, 1);
		else if (nEvent == 1)
			Set(m->nStopped, 1);
	}

	// --- The pictures -------------------------------------------------------

	// NV12, BT.601, 16-235 to B, G, R, 255. The picture's memory is not
	// cached: a row at a time is copied out of it, then 16 pixels together.
	// The width is a multiple of 16 (TakePicture).
	inline void Pixels(uint8_t* pOut, uint8x8_t Y, int16x8_t R, int16x8_t G, int16x8_t B)
	{
		// 7 bits of fraction; white, 219 * 149, just fits
		const int16x8_t L = vreinterpretq_s16_u16(vmulq_n_u16(vmovl_u8(vmin_u8(vqsub_u8(Y, vdup_n_u8(16)), vdup_n_u8(219))), 149));
		uint8x8x4_t P;
		P.val[0] = vqrshrun_n_s16(vqaddq_s16(L, B), 7);
		P.val[1] = vqrshrun_n_s16(vqaddq_s16(L, G), 7);
		P.val[2] = vqrshrun_n_s16(vqaddq_s16(L, R), 7);
		P.val[3] = vdup_n_u8(255);
		vst4_u8(pOut, P);
	}

	void Convert(uint32_t* pOut, const uint8_t* pIn, unsigned nWidth, unsigned nHeight)
	{
		uint8_t aY[MAX_W] __attribute__((aligned(32))), aUV[MAX_W] __attribute__((aligned(32)));
		for (unsigned y = 0; y < nHeight; ++y)
		{
			memcpy(aY, pIn + y * nWidth, nWidth);
			if (!(y & 1))
				memcpy(aUV, pIn + (nHeight + y / 2) * nWidth, nWidth);
			for (unsigned x = 0; x < nWidth; x += 16, pOut += 16)
			{
				const uint8x8x2_t C = vld2_u8(aUV + x);
				const int16x8_t U = vreinterpretq_s16_u16(vsubl_u8(C.val[0], vdup_n_u8(128)));
				const int16x8_t V = vreinterpretq_s16_u16(vsubl_u8(C.val[1], vdup_n_u8(128)));
				const int16x8_t R = vmulq_n_s16(V, 204);
				const int16x8_t G = vmlaq_n_s16(vmulq_n_s16(U, -50), V, -104);
				const int16x8_t B = vqshlq_n_s16(vmulq_n_s16(U, 129), 1);
				const int16x8x2_t R2 = vzipq_s16(R, R), G2 = vzipq_s16(G, G), B2 = vzipq_s16(B, B);
				Pixels((uint8_t*)pOut, vld1_u8(aY + x), R2.val[0], G2.val[0], B2.val[0]);
				Pixels((uint8_t*)(pOut + 8), vld1_u8(aY + x + 8), R2.val[1], G2.val[1], B2.val[1]);
			}
		}
	}

	bool TakePicture(Movie* m, const SceAvPlayerFrameInfo& Frame)
	{
		const unsigned w = Frame.details.video.width, h = Frame.details.video.height;
		if (!m->pPicture)
		{
			if (!w || !h || w > MAX_W || h > MAX_H || (w & 15) || (h & 15))
			{
				nolf2_log("movie: a picture of %u x %u: convert it with tools/movies.py", w, h);
				return false;
			}
			m->pPicture = (uint32_t*)malloc(w * h * 4);
			m->pNext = (uint32_t*)malloc(w * h * 4);
			if (!m->pPicture || !m->pNext)
				return false;
			m->Width = w;
			m->Height = h;
		}
		if (w != m->Width || h != m->Height || !Frame.pData)
			return false;
		const uint64_t nStart = Now();
		Convert(m->pNext, Frame.pData, w, h);
		m->nConvert += Now() - nStart;
		sceKernelWaitSema(m->hLock, 1, NULL);
		uint32_t* p = m->pPicture;
		m->pPicture = m->pNext;
		m->pNext = p;
		Set(m->nFresh, 1);
		sceKernelSignalSema(m->hLock, 1);
		++m->nPictures;
		return true;
	}

	int SoundThread(SceSize, void* pArgs)
	{
		Movie* m = *(Movie**)pArgs;
		int nPort = -1;
		bool bTried = false;
		SceAvPlayerFrameInfo Frame;
		while (!Get(m->nClose) && !Get(m->nEnd))
		{
			memset(&Frame, 0, sizeof(Frame));
			if (!sceAvPlayerGetAudioData(m->hPlayer, &Frame))
			{
				sceKernelDelayThread(2000);
				continue;
			}
			const SceAvPlayerAudio& A = Frame.details.audio;
			if (!bTried)
			{
				bTried = true;
				if (A.sampleRate != 48000 || A.channelCount != 2 || A.size != GRAIN * 4)
					nolf2_log("movie: sound of %u Hz, %u channels, %u bytes", (unsigned)A.sampleRate, A.channelCount, (unsigned)A.size);
				nPort = sceAudioOutOpenPort(SCE_AUDIO_OUT_PORT_TYPE_BGM, GRAIN, A.sampleRate,
					A.channelCount == 1 ? SCE_AUDIO_OUT_MODE_MONO : SCE_AUDIO_OUT_MODE_STEREO);
				if (nPort < 0)
					nolf2_log("movie: sceAudioOutOpenPort: 0x%08x", (unsigned)nPort);
			}
			// The player's clock is the sound it hands out: with nowhere to play
			// it, it is still taken at its own pace, or the pictures stop
			if (nPort < 0 || sceAudioOutOutput(nPort, Frame.pData) < 0)
				sceKernelDelayThread(A.sampleRate ? GRAIN * 1000000u / A.sampleRate : 21333);
			++m->nSoundBlocks;
		}
		if (nPort >= 0)
		{
			sceAudioOutOutput(nPort, NULL);	// the last block, to its end
			sceAudioOutReleasePort(nPort);
		}
		return 0;
	}

	SceUID StartThread(Movie* m, const char* pName, SceKernelThreadEntry pfn, int nMask)
	{
		const SceUID n = sceKernelCreateThread(pName, pfn, 0xA0, 64 * 1024, 0, nMask, NULL);
		if (n < 0 || sceKernelStartThread(n, sizeof(m), &m) < 0)
		{
			nolf2_log("movie: no thread %s: 0x%08x", pName, (unsigned)n);
			if (n >= 0)
				sceKernelDeleteThread(n);
			return -1;
		}
		return n;
	}

	void EndThread(SceUID n)
	{
		if (n >= 0)
		{
			sceKernelWaitThreadEnd(n, NULL, NULL);
			sceKernelDeleteThread(n);
		}
	}

	void EnableStreams(Movie* m)
	{
		const int nStreams = sceAvPlayerStreamCount(m->hPlayer);
		for (int i = 0; i < nStreams; ++i)
		{
			SceAvPlayerStreamInfo Info;
			memset(&Info, 0, sizeof(Info));
			if (sceAvPlayerGetStreamInfo(m->hPlayer, (uint32_t)i, &Info) < 0
				|| (Info.type != SCE_AVPLAYER_VIDEO && Info.type != SCE_AVPLAYER_AUDIO))
				continue;
			const int nError = sceAvPlayerEnableStream(m->hPlayer, (uint32_t)i);
			if (nError < 0)
				nolf2_log("movie: stream %d (type %u) not enabled: 0x%08x", i, (unsigned)Info.type, (unsigned)nError);
		}
	}

	int MovieThread(SceSize, void* pArgs)
	{
		Movie* m = *(Movie**)pArgs;
		SceAvPlayerInitData Init;
		memset(&Init, 0, sizeof(Init));
		Init.memoryReplacement.objectPointer = m;
		Init.memoryReplacement.allocate = Allocate;
		Init.memoryReplacement.deallocate = Free;
		Init.memoryReplacement.allocateTexture = AllocatePicture;
		Init.memoryReplacement.deallocateTexture = FreePicture;
		Init.eventReplacement.objectPointer = m;
		Init.eventReplacement.eventCallback = OnEvent;
		Init.basePriority = 0xA0;
		Init.numOutputVideoFrameBuffers = 5;
		m->hPlayer = sceAvPlayerInit(&Init);
		int nError = m->hPlayer;
		// (a handle is an address: only zero means none)
		if (!m->hPlayer || (nError = sceAvPlayerAddSource(m->hPlayer, m->szPath)) < 0)
			nolf2_log("movie: the player refused %s: 0x%08x", m->szPath, (unsigned)nError);
		else
		{
			const uint64_t nOpened = Now();
			uint64_t nZero = 0, nLast = nOpened;
			bool bStarted = false, bPending = false;
			SceAvPlayerFrameInfo Frame;
			memset(&Frame, 0, sizeof(Frame));
			while (!Get(m->nClose))
			{
				// Vita3K sends no "ready"
				if (!bStarted && (Get(m->nReady) || Now() - nOpened > 1000000))
				{
					EnableStreams(m);
					nError = sceAvPlayerStart(m->hPlayer);
					if (nError < 0)
						nolf2_log("movie: not started: 0x%08x", (unsigned)nError);
					Set(m->nStopped, 0);
					bStarted = true;
					m->hSound = StartThread(m, "nolf2_movie_snd", SoundThread, nolf2_spare_core());
				}
				if (bStarted && !bPending && sceAvPlayerGetVideoData(m->hPlayer, &Frame))
				{
					bPending = true;
					if (!m->nPictures)
						nZero = Now() - Frame.timeStamp * 1000;
				}
				if (bPending && Now() >= nZero + Frame.timeStamp * 1000)
				{
					const uint64_t nLate = Now() - (nZero + Frame.timeStamp * 1000);
					if (nLate > m->nLate)
						m->nLate = nLate;
					bPending = false;
					nLast = Now();
					// Nobody touches the controls during a film: the screen stays on
					if (m->nPictures % 30 == 0)
						sceKernelPowerTick(SCE_KERNEL_POWER_TICK_DEFAULT);
					if (!TakePicture(m, Frame))
						break;
					continue;
				}
				if (bStarted && !bPending && m->nPictures && (Get(m->nStopped) || !sceAvPlayerIsActive(m->hPlayer)))
					break;
				if (Now() - nLast > NO_PICTURE)
				{
					nolf2_log("movie: no picture for %u s, given up", (unsigned)(NO_PICTURE / 1000000));
					break;
				}
				sceKernelDelayThread(1000);
			}
		}
		const bool bCut = Get(m->nClose) != 0;
		Set(m->nEnd, 1);
		EndThread(m->hSound);
		if (m->hPlayer)
		{
			sceAvPlayerStop(m->hPlayer);
			sceAvPlayerClose(m->hPlayer);
		}
		// The player does not always give back the picture it was using
		for (int i = 0; i < MAX_BLOCKS; ++i)
			if (m->aBlock[i] >= 0)
				FreeBlock(m->aBlock[i]);
		nolf2_log("movie: %s: %ux%u, %d pictures, %d blocks of sound, latest %u us late, %u us to convert one%s", m->szPath, (unsigned)m->Width,
			(unsigned)m->Height, m->nPictures, m->nSoundBlocks, (unsigned)m->nLate,
			(unsigned)(m->nPictures ? m->nConvert / m->nPictures : 0), bCut ? ", closed by the game" : "");
		return 0;
	}

	void Delete(Movie* m)
	{
		Set(m->nClose, 1);
		EndThread(m->hThread);
		if (m->hLock >= 0)
			sceKernelDeleteSema(m->hLock);
		free(m->pPicture);
		free(m->pNext);
		free(m);
	}

	// --- Binkw32.dll --------------------------------------------------------

	Movie* WINAPI BinkOpen(const char* pName, uint32_t nFlags)
	{
		const uint32_t NOT_A_NAME = 0x00800000 | 0x04000000;	// a handle, memory: the game never does
		const char* pDot = pName ? strrchr(pName, '.') : NULL;
		if (!pDot || (nFlags & NOT_A_NAME) || stricmp(pDot, ".bik"))
			return NULL;
		char szName[256], szPath[256];
		snprintf(szName, sizeof(szName), "%.*s.mp4", (int)(pDot - pName), pName);
		SceIoStat Stat;
		if (!nolf2_path(szName, szPath, sizeof(szPath)) || sceIoGetstat(szPath, &Stat) < 0)
			return NULL;
		static bool s_bModule;
		if (!s_bModule)
		{
			const int nError = sceSysmoduleLoadModule(SCE_SYSMODULE_AVPLAYER);
			if (nError < 0)
			{
				nolf2_log("movie: no SceAvPlayer: 0x%08x", (unsigned)nError);
				return NULL;
			}
			s_bModule = true;
		}

		Movie* m = (Movie*)calloc(1, sizeof(Movie));
		if (!m)
			return NULL;
		snprintf(m->szPath, sizeof(m->szPath), "%s", szPath);
		m->hThread = m->hSound = -1;
		for (int i = 0; i < MAX_BLOCKS; ++i)
			m->aBlock[i] = -1;
		m->Frames = 0x7FFFFFFF;	// not known until the end
		m->FrameNum = 1;
		m->hLock = sceKernelCreateSema("nolf2_movie", 0, 1, 1, NULL);
		if (m->hLock >= 0)
			m->hThread = StartThread(m, "nolf2_movie", MovieThread, SCE_KERNEL_CPU_MASK_USER_1 | SCE_KERNEL_CPU_MASK_USER_2);
		// The engine reads the size at once: it comes with the first picture
		while (m->hThread >= 0 && !Get(m->nFresh) && !Get(m->nEnd))
			sceKernelDelayThread(1000);
		if (!Get(m->nFresh))
		{
			Delete(m);
			return NULL;
		}
		return m;
	}

	void WINAPI BinkClose(Movie* m)
	{
		if (m)
			Delete(m);
	}

	// Nonzero: the next picture's time has not come
	uint32_t WINAPI BinkWait(Movie* m)
	{
		if (!m || Get(m->nFresh) || Get(m->nEnd))
			return 0;
		sceKernelDelayThread(500);
		return 1;
	}

	// (the engine's order of the arguments, binkvideomgrimpl.cpp)
	void WINAPI BinkCopyToBuffer(Movie* m, void* pOut, uint32_t nPitch, uint32_t nHeight, uint32_t nLeft, uint32_t nTop, uint32_t)
	{
		if (!m || !pOut)
			return;
		if (nHeight > m->Height)
			nHeight = m->Height;
		sceKernelWaitSema(m->hLock, 1, NULL);
		for (uint32_t y = 0; y < nHeight; ++y)
			memcpy((uint8_t*)pOut + (y + nTop) * nPitch + nLeft * 4, m->pPicture + y * m->Width, m->Width * 4);
		Set(m->nFresh, 0);
		sceKernelSignalSema(m->hLock, 1);
	}

	uint32_t WINAPI BinkDoFrame(Movie*)
	{
		return 0;	// the movie's thread decodes
	}

	// The engine's end of a movie is FrameNum at Frames - 1
	void WINAPI BinkNextFrame(Movie* m)
	{
		if (!m)
			return;
		if (Get(m->nEnd) && !Get(m->nFresh))
			m->FrameNum = m->Frames - 1;
		else if (m->FrameNum < m->Frames - 2)
			++m->FrameNum;
	}

	// The sound goes to the system's own port, not to DirectSound; there is no
	// cursor to hide; the texture is 32-bit
	uint8_t WINAPI BinkSetSoundSystem(void*, uint32_t) { return 1; }
	void* WINAPI BinkOpenDirectSound(uint32_t) { return NULL; }
	int32_t WINAPI BinkIsSoftwareCursor(void*, HCURSOR) { return 0; }
	int32_t WINAPI BinkCheckCursor(HWND, int32_t, int32_t, int32_t, int32_t) { return 0; }
	int32_t WINAPI BinkRestoreCursor(int32_t) { return 0; }
	int32_t WINAPI BinkDX8SurfaceType(void*) { return 3; }	// BINKSURFACE32
}

const BuiltinExport g_BinkExports[] = {
	{ "_BinkSetSoundSystem@8", (void (*)())BinkSetSoundSystem },
	{ "_BinkOpenDirectSound@4", (void (*)())BinkOpenDirectSound },
	{ "_BinkOpen@8", (void (*)())BinkOpen },
	{ "_BinkClose@4", (void (*)())BinkClose },
	{ "_BinkWait@4", (void (*)())BinkWait },
	{ "_BinkCopyToBuffer@28", (void (*)())BinkCopyToBuffer },
	{ "_BinkDoFrame@4", (void (*)())BinkDoFrame },
	{ "_BinkNextFrame@4", (void (*)())BinkNextFrame },
	{ "_BinkIsSoftwareCursor@8", (void (*)())BinkIsSoftwareCursor },
	{ "_BinkCheckCursor@20", (void (*)())BinkCheckCursor },
	{ "_BinkRestoreCursor@4", (void (*)())BinkRestoreCursor },
	{ "_BinkDX8SurfaceType@4", (void (*)())BinkDX8SurfaceType },
	{ NULL, NULL },
};

// Whether there is a movie to play: vitaGL then leaves the physically
// contiguous memory to the decoder
extern "C" bool nolf2_movies_planned(void)
{
	static const char* const s_aNames[] = { "sierralogo", "foxlogo", "lithlogo", "ltlogo" };
	for (unsigned i = 0; i < sizeof(s_aNames) / sizeof(s_aNames[0]); ++i)
	{
		char szPath[256];
		SceIoStat Stat;
		snprintf(szPath, sizeof(szPath), "%s/Movies/%s.mp4", NOLF2_DATA_DIR, s_aNames[i]);
		if (sceIoGetstat(szPath, &Stat) >= 0)
			return true;
	}
	return false;
}
