// The Audio Compression Manager's part that the sound driver uses (msacm.h):
// IMA ADPCM, and MPEG Layer 3 by minimp3 (third_party/minimp3, CC0).
//
// A stream takes all the input it is given, as Windows' MP3 codec does (the
// driver never looks at cbSrcLengthUsed): what doesn't make a whole frame
// yet, or doesn't fit in the output, waits in the stream.

#include <msacm.h>

#include <stdlib.h>
#include <string.h>
#include <vector>

#define MINIMP3_IMPLEMENTATION
#define MINIMP3_ONLY_MP3
#include "minimp3.h"

#include "nolf2_job.h"
#include "nolf2_late.h"
#include "nolf2_prof.h"

#include <psp2/kernel/threadmgr.h>

#include <atomic>

extern "C" void nolf2_log(const char* fmt, ...) __attribute__((format(printf, 1, 2)));

enum { DRIVER_PCM = 1, DRIVER_IMA, DRIVER_MP3, DRIVER_END };

struct nolf2_acm_stream
{
	int nDriver;
	WAVEFORMATEX Src;
	std::vector<BYTE> aPending;
	mp3dec_t Mp3;
};

namespace
{
	int DriverOf(WORD nTag)
	{
		return nTag == WAVE_FORMAT_PCM ? DRIVER_PCM : nTag == WAVE_FORMAT_IMA_ADPCM ? DRIVER_IMA
			: nTag == WAVE_FORMAT_MPEGLAYER3 ? DRIVER_MP3 : 0;
	}
	WORD TagOf(int nDriver)
	{
		return nDriver == DRIVER_PCM ? WAVE_FORMAT_PCM : nDriver == DRIVER_IMA ? WAVE_FORMAT_IMA_ADPCM : WAVE_FORMAT_MPEGLAYER3;
	}

	// --- MPEG Layer 3

	struct Frame { int nBytes, nSamples, nChannels; DWORD nRate; };

	// Reads a Layer 3 header; false if these 4 bytes aren't one
	bool ReadHeader(const BYTE* p, Frame& f)
	{
		static const WORD s_aRate1[15] = { 0, 32, 40, 48, 56, 64, 80, 96, 112, 128, 160, 192, 224, 256, 320 };
		static const WORD s_aRate2[15] = { 0, 8, 16, 24, 32, 40, 48, 56, 64, 80, 96, 112, 128, 144, 160 };
		static const WORD s_aHz[3] = { 44100, 48000, 32000 };
		if (p[0] != 0xFF || (p[1] & 0xE0) != 0xE0)
			return false;
		const int nVersion = (p[1] >> 3) & 3;	// 0: 2.5, 2: 2, 3: 1
		const int nBit = p[2] >> 4, nHz = (p[2] >> 2) & 3;
		if (nVersion == 1 || ((p[1] >> 1) & 3) != 1 || nBit == 0 || nBit == 15 || nHz == 3)
			return false;
		const bool b1 = nVersion == 3;
		f.nRate = s_aHz[nHz] >> (b1 ? 0 : nVersion == 2 ? 1 : 2);
		f.nSamples = b1 ? 1152 : 576;
		f.nChannels = (p[3] >> 6) == 3 ? 1 : 2;
		f.nBytes = f.nSamples / 8 * (b1 ? s_aRate1[nBit] : s_aRate2[nBit]) * 1000 / f.nRate + ((p[2] >> 1) & 1);
		return true;
	}

	// Decodes whole frames while they fit, or with no pDst only counts them.
	// Returns the input used
	size_t DecodeMp3(HACMSTREAM h, const BYTE* p, size_t n, BYTE* pDst, size_t nDst, size_t& nOut)
	{
		size_t i = 0;
		nOut = 0;
		mp3d_sample_t aPcm[MINIMP3_MAX_SAMPLES_PER_FRAME];
		while (n - i >= 4)
		{
			Frame f;
			if (!ReadHeader(p + i, f) || f.nRate != h->Src.nSamplesPerSec)
			{
				++i;
				continue;
			}
			if (n - i < (size_t)f.nBytes)
				break;
			const size_t nBytes = f.nSamples * h->Src.nChannels * 2;
			if (nDst - nOut < nBytes)
				break;
			if (!pDst)
			{
				i += f.nBytes;
				nOut += nBytes;
				continue;
			}
			mp3dec_frame_info_t Info;
			const int nSamples = mp3dec_decode_frame(&h->Mp3, p + i, f.nBytes, aPcm, &Info);
			i += f.nBytes;
			// A first frame that needs bits of one before the cut gives no
			// samples: silence keeps the time, as in Windows' codec
			short* pOut = (short*)(pDst + nOut);
			if (nSamples <= 0)
				memset(pOut, 0, nBytes);
			else if (Info.channels == h->Src.nChannels)
				memcpy(pOut, aPcm, nBytes);
			else if (Info.channels == 1)
				for (int k = 0; k < nSamples; ++k)
					pOut[k * 2] = pOut[k * 2 + 1] = aPcm[k];
			else
				for (int k = 0; k < nSamples; ++k)
					pOut[k] = (short)((aPcm[k * 2] + aPcm[k * 2 + 1]) / 2);
			nOut += nBytes;
		}
		return i;
	}

	// --- IMA ADPCM, as in .wav files: blocks of a header and nibbles for each
	// channel, 8 samples a turn

	const short s_aStep[89] = {
		7, 8, 9, 10, 11, 12, 13, 14, 16, 17, 19, 21, 23, 25, 28, 31, 34, 37, 41, 45, 50, 55, 60, 66, 73, 80, 88, 97, 107,
		118, 130, 143, 157, 173, 190, 209, 230, 253, 279, 307, 337, 371, 408, 449, 494, 544, 598, 658, 724, 796, 876, 963,
		1060, 1166, 1282, 1411, 1552, 1707, 1878, 2066, 2272, 2499, 2749, 3024, 3327, 3660, 4026, 4428, 4871, 5358, 5894,
		6484, 7132, 7845, 8630, 9493, 10442, 11487, 12635, 13899, 15289, 16818, 18500, 20350, 22385, 24623, 27086, 29794, 32767 };
	const signed char s_aIndex[8] = { -1, -1, -1, -1, 2, 4, 6, 8 };

	size_t DecodeIma(HACMSTREAM h, const BYTE* p, size_t n, BYTE* pDst, size_t nDst, size_t& nOut)
	{
		const size_t nCh = h->Src.nChannels, nHead = 4 * nCh;
		size_t i = 0;
		nOut = 0;
		while (n - i > nHead)
		{
			const size_t nBlock = n - i < h->Src.nBlockAlign ? n - i : h->Src.nBlockAlign;
			const size_t nGroups = (nBlock - nHead) / nHead;
			const size_t nSamples = 1 + nGroups * 8;
			if (nDst - nOut < nSamples * nCh * 2)
				break;
			short* pOut = (short*)(pDst + nOut);
			for (size_t c = 0; c < nCh; ++c)
			{
				const BYTE* pHead = p + i + c * 4;
				int nValue = (short)(pHead[0] | pHead[1] << 8), nIndex = pHead[2] > 88 ? 88 : pHead[2];
				short* q = pOut + c;
				*q = (short)nValue;
				q += nCh;
				for (size_t g = 0; g < nGroups; ++g)
				{
					const BYTE* s = p + i + nHead + (g * nCh + c) * 4;
					for (int k = 0; k < 8; ++k, q += nCh)
					{
						const int nCode = (k & 1) ? s[k >> 1] >> 4 : s[k >> 1] & 15;
						const int nStep = s_aStep[nIndex];
						int d = nStep >> 3;
						if (nCode & 4) d += nStep;
						if (nCode & 2) d += nStep >> 1;
						if (nCode & 1) d += nStep >> 2;
						nValue += (nCode & 8) ? -d : d;
						nValue = nValue < -32768 ? -32768 : nValue > 32767 ? 32767 : nValue;
						nIndex += s_aIndex[nCode & 7];
						nIndex = nIndex < 0 ? 0 : nIndex > 88 ? 88 : nIndex;
						*q = (short)nValue;
					}
				}
			}
			nOut += nSamples * nCh * 2;
			i += nBlock;
		}
		return i;
	}
}

extern "C" {

MMRESULT acmDriverEnum(ACMDRIVERENUMCB pfn, DWORD_PTR dwInstance, DWORD)
{
	for (int i = DRIVER_PCM; i < DRIVER_END; ++i)
		if (!pfn((HACMDRIVERID)(intptr_t)i, dwInstance, 1))
			break;
	return MMSYSERR_NOERROR;
}

MMRESULT acmDriverDetails(HACMDRIVERID, ACMDRIVERDETAILS*, DWORD)
{
	return MMSYSERR_ERROR;	// asked only to choose between two for one format
}

MMRESULT acmDriverAdd(HACMDRIVERID*, HMODULE, LPARAM, DWORD, DWORD)
{
	return MMSYSERR_NODRIVER;	// a .acm file's code can't run here
}

MMRESULT acmDriverOpen(HACMDRIVER* ph, HACMDRIVERID hId, DWORD)
{
	*ph = (HACMDRIVER)hId;
	return MMSYSERR_NOERROR;
}

MMRESULT acmDriverClose(HACMDRIVER, DWORD)
{
	return MMSYSERR_NOERROR;
}

MMRESULT acmMetrics(HANDLE, UINT, LPVOID pMetric)
{
	*(DWORD*)pMetric = sizeof(WAVEFORMATEX) + 32;	// an MPEGLAYER3WAVEFORMAT and more
	return MMSYSERR_NOERROR;
}

// One format: the one the driver asks the conversion of (22 kHz stereo)
MMRESULT acmFormatEnum(HACMDRIVER h, LPACMFORMATDETAILS p, ACMFORMATENUMCB pfn, DWORD_PTR dwInstance, DWORD)
{
	if (p->dwFormatTag != TagOf((int)(intptr_t)h))
		return ACMERR_NOTPOSSIBLE;
	p->pwfx->wFormatTag = (WORD)p->dwFormatTag;
	p->pwfx->nChannels = 2;
	p->pwfx->nSamplesPerSec = 22050;
	p->pwfx->nBlockAlign = 4;
	p->pwfx->wBitsPerSample = 16;
	pfn((HACMDRIVERID)h, p, dwInstance, 1);
	return MMSYSERR_NOERROR;
}

MMRESULT acmFormatSuggest(HACMDRIVER h, LPWAVEFORMATEX pSrc, LPWAVEFORMATEX pDst, DWORD, DWORD)
{
	if (DriverOf(pSrc->wFormatTag) != (int)(intptr_t)h)
		return ACMERR_NOTPOSSIBLE;
	pDst->wFormatTag = WAVE_FORMAT_PCM;
	pDst->nChannels = pSrc->nChannels;
	pDst->nSamplesPerSec = pSrc->nSamplesPerSec;
	pDst->wBitsPerSample = 16;
	pDst->nBlockAlign = (WORD)(pDst->nChannels * 2);
	pDst->nAvgBytesPerSec = pDst->nSamplesPerSec * pDst->nBlockAlign;
	pDst->cbSize = 0;
	return MMSYSERR_NOERROR;
}

MMRESULT acmStreamOpen(HACMSTREAM* ph, HACMDRIVER hDriver, LPWAVEFORMATEX pSrc, LPWAVEFORMATEX pDst,
	LPVOID, DWORD_PTR, DWORD_PTR, DWORD fdwOpen)
{
	if (DriverOf(pSrc->wFormatTag) != (int)(intptr_t)hDriver || pDst->wFormatTag != WAVE_FORMAT_PCM
		|| pDst->nChannels != pSrc->nChannels || pDst->nSamplesPerSec != pSrc->nSamplesPerSec || pDst->wBitsPerSample != 16)
		return ACMERR_NOTPOSSIBLE;
	if (fdwOpen & ACM_STREAMOPENF_QUERY)
		return MMSYSERR_NOERROR;
	if ((int)(intptr_t)hDriver == DRIVER_PCM)
		return ACMERR_NOTPOSSIBLE;	// nobody converts PCM to PCM
	HACMSTREAM h = new nolf2_acm_stream;
	h->nDriver = (int)(intptr_t)hDriver;
	memcpy(&h->Src, pSrc, sizeof(WAVEFORMATEX));
	mp3dec_init(&h->Mp3);
	*ph = h;
	return MMSYSERR_NOERROR;
}

MMRESULT acmStreamClose(HACMSTREAM h, DWORD)
{
	delete h;
	return MMSYSERR_NOERROR;
}

// The input for that much output: whole MP3 frames at the average rate, or
// whole IMA blocks
MMRESULT acmStreamSize(HACMSTREAM h, DWORD cbInput, LPDWORD pdwOutput, DWORD)
{
	const WAVEFORMATEX& f = h->Src;
	if (h->nDriver == DRIVER_MP3)
	{
		const DWORD nSamples = f.nSamplesPerSec >= 32000 ? 1152 : 576;
		*pdwOutput = cbInput / (nSamples * f.nChannels * 2) * (nSamples * f.nAvgBytesPerSec / f.nSamplesPerSec);
	}
	else
	{
		const DWORD nHead = 4 * f.nChannels;
		const DWORD nSamples = f.nBlockAlign > nHead ? 1 + (f.nBlockAlign - nHead) / nHead * 8 : 1;
		*pdwOutput = cbInput / (nSamples * f.nChannels * 2) * f.nBlockAlign;
	}
	return *pdwOutput ? MMSYSERR_NOERROR : ACMERR_NOTPOSSIBLE;
}

MMRESULT acmStreamPrepareHeader(HACMSTREAM, LPACMSTREAMHEADER, DWORD)
{
	return MMSYSERR_NOERROR;
}

MMRESULT acmStreamUnprepareHeader(HACMSTREAM, LPACMSTREAMHEADER, DWORD)
{
	return MMSYSERR_NOERROR;
}

MMRESULT acmStreamConvert(HACMSTREAM h, LPACMSTREAMHEADER p, DWORD)
{
	Nolf2Prof cProf(NOLF2_PROF_DECODE);
	const BYTE* pSrc = p->pbSrc;
	size_t nSrc = p->cbSrcLength, nOut = 0;
	const bool bPending = !h->aPending.empty();
	if (bPending)
	{
		h->aPending.insert(h->aPending.end(), pSrc, pSrc + nSrc);
		pSrc = &h->aPending[0];
		nSrc = h->aPending.size();
	}
	const size_t nUsed = h->nDriver == DRIVER_MP3
		? DecodeMp3(h, pSrc, nSrc, p->pbDst, p->cbDstLength, nOut)
		: DecodeIma(h, pSrc, nSrc, p->pbDst, p->cbDstLength, nOut);
	if (bPending)
		h->aPending.erase(h->aPending.begin(), h->aPending.begin() + nUsed);
	else
		h->aPending.assign(pSrc + nUsed, pSrc + nSrc);
	p->cbSrcLengthUsed = p->cbSrcLength;
	p->cbDstLengthUsed = (DWORD)nOut;
	return MMSYSERR_NOERROR;
}

}

// --- Decoding late (nolf2_late.h)

namespace
{
	struct Late
	{
		SceKernelLwMutexWork Mutex;		// one frame's decoding
		std::atomic<const void*> pOwner;	// NULL: free
		std::atomic<size_t> nReady;
		nolf2_acm_stream* pStream;
		std::vector<BYTE> aSrc;
		size_t nUsed, nDst, nFrame;
		BYTE* pDst;
		// A second place for the same samples (nolf2_late_share), or NULL, and
		// how many it has: whoever holds the lock brings it up to date
		const void* pCopyOwner;
		std::atomic<BYTE*> pCopy;
		std::atomic<size_t> nCopied;

		bool Left() { return nReady < nDst || (pCopy.load() && nCopied < nDst); }

		// With the lock held
		void Step()
		{
			Nolf2Prof cProf(NOLF2_PROF_DECODE);
			const size_t nAt = nReady, nLeft = nDst - nAt;
			size_t nOut = 0;
			nUsed += DecodeMp3(pStream, aSrc.data() + nUsed, aSrc.size() - nUsed, pDst + nAt, nLeft < nFrame ? nLeft : nFrame, nOut);
			nReady = nOut ? nAt + nOut : nDst;	// it can't end early: the count was the same loop's
			Copy();
		}
		void Copy()
		{
			BYTE* const p = pCopy.load();
			const size_t nFrom = nCopied, nTo = nReady;
			if (!p || nFrom >= nTo)
				return;
			memcpy(p + nFrom, pDst + nFrom, nTo - nFrom);
			nCopied = nTo;
		}
	};
	enum { MAX_LATE = 32 };
	Late g_aLate[MAX_LATE];
	SceUID g_LateWake = -1;

	struct LateLock
	{
		explicit LateLock(Late& l) : m_l(l) { sceKernelLockLwMutex(&m_l.Mutex, 1, NULL); }
		~LateLock() { sceKernelUnlockLwMutex(&m_l.Mutex, 1); }
		Late& m_l;
	};

	// A frame of each sound in turn
	int LateThread(SceSize, void*)
	{
		for (;;)
		{
			sceKernelWaitSema(g_LateWake, 1, NULL);
			for (bool bMore = true; bMore;)
			{
				bMore = false;
				for (Late& l : g_aLate)
					if (l.pOwner && l.Left())
					{
						LateLock cLock(l);
						if (l.pOwner && l.Left())
						{
							if (l.nReady < l.nDst)
								l.Step();
							else
								l.Copy();
							bMore = true;
						}
					}
			}
		}
		return 0;
	}

	bool g_bLate;
}

void nolf2_late_init()
{
	if (g_bLate)
		return;
	for (Late& l : g_aLate)
		sceKernelCreateLwMutex(&l.Mutex, "nolf2 late", 0, 0, NULL);
	g_LateWake = sceKernelCreateSema("nolf2 late", 0, 0, 0x7fff, NULL);
	// Below the jobs a frame waits for
	const SceUID n = sceKernelCreateThread("nolf2_late", LateThread, 0xA8, 64 * 1024, 0, nolf2_spare_core(), NULL);
	g_bLate = g_LateWake >= 0 && n >= 0 && sceKernelStartThread(n, 0, NULL) >= 0;
	if (!g_bLate)
		nolf2_log("sound: no thread to decode with (0x%08x)", (unsigned)n);
}

size_t nolf2_mp3_size(const WAVEFORMATEX* pFormat, const void* pSrc, size_t nSrc, size_t nMost)
{
	nolf2_acm_stream s;
	memcpy(&s.Src, pFormat, sizeof(WAVEFORMATEX));
	size_t nOut = 0;
	DecodeMp3(&s, (const BYTE*)pSrc, nSrc, NULL, nMost, nOut);
	return nOut;
}

int nolf2_late_start(const void* pOwner, const WAVEFORMATEX* pFormat, const void* pSrc, size_t nSrc, void* pDst, size_t nDst)
{
	if (!nDst || !g_bLate)
		return -1;
	for (int i = 0; i < MAX_LATE; ++i)
	{
		Late& l = g_aLate[i];
		if (l.pOwner)
			continue;
		LateLock cLock(l);
		if (l.pOwner)
			continue;
		l.pStream = new nolf2_acm_stream;
		l.pStream->nDriver = DRIVER_MP3;
		memcpy(&l.pStream->Src, pFormat, sizeof(WAVEFORMATEX));
		mp3dec_init(&l.pStream->Mp3);
		l.aSrc.assign((const BYTE*)pSrc, (const BYTE*)pSrc + nSrc);
		l.nUsed = 0;
		l.pDst = (BYTE*)pDst;
		l.nDst = nDst;
		l.nFrame = (pFormat->nSamplesPerSec >= 32000 ? 1152 : 576) * pFormat->nChannels * 2;
		l.nReady = 0;
		l.pCopyOwner = NULL;
		l.pCopy = NULL;
		// Nothing here: who plays it waits for it, who reads it asks first
		l.pOwner = pOwner;
		sceKernelSignalSema(g_LateWake, 1);
		return i;
	}
	return -1;
}

int nolf2_late_share(const void* pOwner, const void* pSrc, size_t n, void* pDst)
{
	for (int i = 0; i < MAX_LATE; ++i)
	{
		Late& l = g_aLate[i];
		if (!l.pOwner || l.pDst != pSrc)
			continue;
		// Without the lock: its holder may have been put aside in the middle of
		// a frame, on a core with more urgent things to do
		if (l.nDst != n || l.nReady >= n || l.pCopy.load())
			return -1;
		l.pCopyOwner = pOwner;
		l.nCopied = 0;
		l.pCopy = (BYTE*)pDst;
		sceKernelSignalSema(g_LateWake, 1);
		return i;
	}
	return -1;
}

size_t nolf2_late_ready(int n, const void* pOwner)
{
	Late& l = g_aLate[n];
	return l.pCopy.load() && l.pCopyOwner == pOwner ? l.nCopied : l.nReady;
}

void nolf2_late_need(const void* p, size_t nBytes)
{
	for (Late& l : g_aLate)
	{
		if (!l.pOwner || (const BYTE*)p < l.pDst || (const BYTE*)p >= l.pDst + l.nDst)
			continue;
		size_t n = (const BYTE*)p - l.pDst;
		n = nBytes < l.nDst - n ? n + nBytes : l.nDst;
		while (l.nReady < n)
		{
			LateLock cLock(l);
			if (l.nReady < n)
				l.Step();
		}
		return;
	}
}

void nolf2_late_end(const void* pOwner)
{
	if (!pOwner)
		return;
	for (Late& l : g_aLate)
		if (l.pOwner && l.pCopy && (l.pOwner == pOwner || l.pCopyOwner == pOwner))
		{
			// The other goes on
			LateLock cLock(l);
			if (l.pOwner == pOwner)
			{
				l.Copy();
				l.pDst = l.pCopy;
				l.pOwner = l.pCopyOwner;
			}
			l.pCopy = NULL;
			l.pCopyOwner = NULL;
			return;
		}
		else if (l.pOwner == pOwner)
		{
			LateLock cLock(l);
			delete l.pStream;
			l.pStream = NULL;
			std::vector<BYTE>().swap(l.aSrc);
			l.pOwner = NULL;
			return;
		}
}
