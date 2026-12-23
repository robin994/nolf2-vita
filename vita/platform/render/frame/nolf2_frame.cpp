// nolf2_frame.h

#include "nolf2_frame.h"
#include "nolf2_prof.h"

#include <psp2/kernel/processmgr.h>
#include <psp2/kernel/threadmgr.h>

#include <atomic>
#include <malloc.h>
#include <stdlib.h>
#include <vector>

extern "C" { SceUID g_nNolf2BackendThread = -1; }	// for the sampler
extern "C" void nolf2_log(const char* fmt, ...) __attribute__((format(printf, 1, 2)));

const void* g_pNolf2Backend = NULL;

namespace
{
	const unsigned k_nChunk = 256 * 1024, k_nReport = 600;

	struct Command
	{
		void (*pfn)(void*);
		void* pArg;
	};

	struct Packet
	{
		std::vector<Command> aCommands;
		std::vector<unsigned char*> aChunks;	// kept from frame to frame
		std::vector<unsigned char*> aBig;		// larger than a chunk; freed with the frame
		unsigned nChunk, nUsed, nBytes;
		bool bEndsFrame;

		void Clear()
		{
			aCommands.clear();
			for (size_t i = 0; i < aBig.size(); ++i)
				free(aBig[i]);
			aBig.clear();
			nChunk = nUsed = nBytes = 0;
			bEndsFrame = false;
		}

		void* Alloc(unsigned n)
		{
			n = (n + 15) & ~15u;
			nBytes += n;
			if (n > k_nChunk)
			{
				aBig.push_back(Take(n));
				return aBig.back();
			}
			if (nChunk < aChunks.size() && nUsed + n > k_nChunk)
			{
				++nChunk;
				nUsed = 0;
			}
			if (nChunk == aChunks.size())
				aChunks.push_back(Take(k_nChunk));
			void* p = aChunks[nChunk] + nUsed;
			nUsed += n;
			return p;
		}

		static unsigned char* Take(unsigned n)
		{
			unsigned char* p = (unsigned char*)memalign(16, n);
			if (!p)
			{
				nolf2_log("frame: no memory for %u bytes of a packet", n);
				abort();
			}
			return p;
		}
	};

	Packet g_aPackets[2];
	unsigned g_nRecord;				// the game's: the packet it records
	std::atomic<unsigned> g_nSubmitted(0), g_nDone(0);
	SceUID g_Work = -1, g_Free = -1;	// signalled at each submission, each completion
	unsigned g_nFPSCR;

	const void* g_pGame;			// the thread that records
	bool g_bReady, g_bOff;
	int g_nSync;					// depth of the game's Nolf2FrameSync
	// Another thread draws (the loading screen's): nothing is recorded until
	// the game ends a frame of its own
	std::atomic<bool> g_bOther(false);

	struct Why { const char* p; unsigned n; };
	Why g_aWhy[32];
	unsigned g_nFrames, g_nCommands, g_nBytes, g_nMaxBytes;

	int Backend(SceSize, void*)
	{
		g_pNolf2Backend = nolf2_thread();
		sceKernelSignalSema(g_Free, 1);
		for (;;)
		{
			sceKernelWaitSema(g_Work, 1, NULL);
			Packet& P = g_aPackets[g_nDone.load() & 1];
			{
				Nolf2Prof cProf(NOLF2_PROF_BACKEND);
				__asm__ volatile("vmsr fpscr, %0" : : "r"(g_nFPSCR));
				for (size_t i = 0; i < P.aCommands.size(); ++i)
					P.aCommands[i].pfn(P.aCommands[i].pArg);
			}
			P.Clear();
			g_nDone.store(g_nDone.load() + 1);
			sceKernelSignalSema(g_Free, 1);
		}
		return 0;
	}

	// Until at most nLeft packets are not done. The semaphore only wakes; the
	// counts say
	void WaitFor(unsigned nLeft)
	{
		if (g_nSubmitted.load() - g_nDone.load() <= nLeft)
			return;
		Nolf2Prof cProf(NOLF2_PROF_BACKENDWAIT);
		while (g_nSubmitted.load() - g_nDone.load() > nLeft)
			sceKernelWaitSema(g_Free, 1, NULL);
	}

	void Submit()
	{
		Packet& P = g_aPackets[g_nRecord];
		if (P.aCommands.empty())
			return;
		g_nCommands += P.aCommands.size();
		g_nBytes += P.nBytes;
		if (P.nBytes > g_nMaxBytes)
			g_nMaxBytes = P.nBytes;
		__asm__ volatile("vmrs %0, fpscr" : "=r"(g_nFPSCR));
		g_nSubmitted.store(g_nSubmitted.load() + 1);
		sceKernelSignalSema(g_Work, 1);
		WaitFor(1);		// the other one is empty
		g_nRecord = g_nSubmitted.load() & 1;
	}

	void Report()
	{
		if (++g_nFrames < k_nReport)
			return;
		const float f = 1.0f / g_nFrames;
		char sWhy[512];
		unsigned n = 0;
		sWhy[0] = 0;
		for (Why& w : g_aWhy)
		{
			if (w.n && n < sizeof(sWhy) - 64)
				n += snprintf(sWhy + n, sizeof(sWhy) - n, " %s %.2f", w.p, w.n * f);
			w.n = 0;
		}
		nolf2_log("frame: %.0f calls, %.0f KB (most %u) a frame; synchronous:%s", g_nCommands * f, g_nBytes * f / 1024, g_nMaxBytes >> 10, n ? sWhy : " none");
		g_nFrames = g_nCommands = g_nBytes = g_nMaxBytes = 0;
	}
}

bool nolf2_frame_init()
{
	g_pGame = nolf2_thread();
	if (g_Work >= 0)
		return true;
	g_Work = sceKernelCreateSema("nolf2 frame work", 0, 0, 2, NULL);
	g_Free = sceKernelCreateSema("nolf2 frame free", 0, 0, 2, NULL);
	const SceUID n = g_nNolf2BackendThread = sceKernelCreateThread("nolf2_scene", Backend, 0x10000100, 1024 * 1024, 0, SCE_KERNEL_CPU_MASK_USER_2, NULL);
	if (g_Work < 0 || g_Free < 0 || n < 0 || sceKernelStartThread(n, 0, NULL) < 0)
	{
		nolf2_log("frame: no backend (0x%08x), the game thread draws", (unsigned)n);
		g_pGame = NULL;
		return false;
	}
	sceKernelWaitSema(g_Free, 1, NULL);		// g_pNolf2Backend is set
	return true;
}

void nolf2_frame_ready(bool bReady) { g_bReady = bReady; }

bool nolf2_frame_recording()
{
	return nolf2_thread() == g_pGame && g_bReady && !g_nSync && !g_bOff && !g_bOther.load();
}

void nolf2_frame_off() { g_bOff = true; }

void* nolf2_frame_alloc(unsigned nBytes) { return g_aPackets[g_nRecord].Alloc(nBytes); }

void nolf2_frame_push(void (*pfn)(void*), void* pArg)
{
	const Command c = { pfn, pArg };
	g_aPackets[g_nRecord].aCommands.push_back(c);
}

void nolf2_frame_end()
{
	if (nolf2_thread() != g_pGame)
		return;
	Submit();
	g_bOff = false;
	g_bOther.store(false);
	Report();
}

void nolf2_frame_drain(const char* pWhy)
{
	if (nolf2_thread() == g_pNolf2Backend)
		return;
	if (nolf2_thread() == g_pGame)
	{
		if (g_nSync)
			return;
		if (g_bReady)
			for (Why& w : g_aWhy)
				if (!w.p || w.p == pWhy)
				{
					w.p = pWhy;
					++w.n;
					break;
				}
		Submit();
	}
	WaitFor(0);
}

Nolf2FrameSync::Nolf2FrameSync(const char* pWhy) : m_bGame(nolf2_thread() == g_pGame)
{
	if (!m_bGame && nolf2_thread() != g_pNolf2Backend)
		g_bOther.store(true);
	nolf2_frame_drain(pWhy);
	if (m_bGame)
		++g_nSync;
}

Nolf2FrameSync::~Nolf2FrameSync()
{
	if (m_bGame)
		--g_nSync;
}
