// nolf2_read.h. The archives are opened again here, one descriptor for the game
// thread and one for the reader: reads by position leave the engine's own
// descriptor, window and position (CRezFile) alone.

#include <windows.h>

#include <atomic>
#include <string.h>

#include <psp2/io/fcntl.h>
#include <psp2/kernel/threadmgr.h>

#include "nolf2_job.h"
#include "nolf2_read.h"
#include "vita_path.h"
#include "win32_internal.h"

extern "C" void nolf2_log(const char* fmt, ...);

namespace
{
	enum { FREE, FILLING, QUEUED, READING, READ, FAILED };

	// The files last read, one table for each thread
	struct Files
	{
		struct { char sName[MAX_PATH]; SceUID fd; unsigned nUsed; } a[6];
		unsigned nUses;

		SceUID Get(const char* pFile)
		{
			int nOld = 0;
			for (int i = 0; i < 6; ++i)
			{
				if (a[i].nUsed && !strcmp(a[i].sName, pFile))
				{
					a[i].nUsed = ++nUses;
					return a[i].fd;
				}
				if (a[i].nUsed < a[nOld].nUsed)
					nOld = i;
			}
			char sPath[MAX_PATH];
			if (strlen(pFile) >= MAX_PATH || !nolf2_path(pFile, sPath, sizeof(sPath)))
				return -1;
			const SceUID fd = sceIoOpen(sPath, SCE_O_RDONLY, 0);
			if (fd < 0)
				return fd;
			if (a[nOld].nUsed)
				sceIoClose(a[nOld].fd);
			strcpy(a[nOld].sName, pFile);
			a[nOld].fd = fd;
			a[nOld].nUsed = ++nUses;
			return fd;
		}

		bool Read(const char* pFile, unsigned nPos, unsigned n, void* pDst)
		{
			return nolf2_read_from(Get(pFile), nPos, n, pDst);
		}
	};
	Files g_GameFiles, g_ReaderFiles;

	struct Request
	{
		std::atomic<int> nState;
		unsigned nOrder, nPos, n;
		void* pDst;
		char sFile[MAX_PATH];
	};
	enum { MAX_READS = 16 };
	Request g_aReads[MAX_READS];
	unsigned g_nOrder;
	SceUID g_ReadWake = -1;
	bool g_bReader;

	bool Take(Request& r, Files& f)
	{
		int n = QUEUED;
		if (!r.nState.compare_exchange_strong(n, READING))
			return false;
		r.nState = f.Read(r.sFile, r.nPos, r.n, r.pDst) ? READ : FAILED;
		return true;
	}

	// The oldest first
	int Reader(SceSize, void*)
	{
		for (;;)
		{
			sceKernelWaitSema(g_ReadWake, 1, NULL);
			for (;;)
			{
				Request* p = NULL;
				for (Request& r : g_aReads)
					if (r.nState == QUEUED && (!p || (int)(r.nOrder - p->nOrder) < 0))
						p = &r;
				if (!p)
					break;
				Take(*p, g_ReaderFiles);
			}
		}
		return 0;
	}
}

void nolf2_read_init()
{
	if (g_bReader)
		return;
	g_ReadWake = sceKernelCreateSema("nolf2 read", 0, 0, 0x7fff, NULL);
	// Above the decoders: it mostly waits for the card
	const SceUID n = sceKernelCreateThread("nolf2_read", Reader, 0x90, 0x4000, 0, nolf2_spare_core(), NULL);
	g_bReader = g_ReadWake >= 0 && n >= 0 && sceKernelStartThread(n, 0, NULL) >= 0;
	if (!g_bReader)
		nolf2_log("sound: no thread to read with (0x%08x)", (unsigned)n);
}

bool nolf2_read(const char* pFile, unsigned nPos, unsigned n, void* pDst)
{
	return g_GameFiles.Read(pFile, nPos, n, pDst);
}

int nolf2_read_start(const char* pFile, unsigned nPos, unsigned n, void* pDst)
{
	if (!g_bReader || strlen(pFile) >= MAX_PATH)
		return -1;
	for (int i = 0; i < MAX_READS; ++i)
	{
		Request& r = g_aReads[i];
		if (r.nState != FREE)
			continue;
		r.nState = FILLING;
		r.nOrder = g_nOrder++;
		r.nPos = nPos;
		r.n = n;
		r.pDst = pDst;
		strcpy(r.sFile, pFile);
		r.nState = QUEUED;
		sceKernelSignalSema(g_ReadWake, 1);
		return i;
	}
	return -1;
}

bool nolf2_read_done(int i)
{
	return g_aReads[i].nState >= READ;
}

bool nolf2_read_end(int i, bool bCancel)
{
	Request& r = g_aReads[i];
	int n = QUEUED;
	if (bCancel && r.nState.compare_exchange_strong(n, FREE))
		return false;
	Take(r, g_GameFiles);	// if the thread hasn't come to it
	while (r.nState < READ)
		sceKernelDelayThread(100);
	const bool b = r.nState == READ;
	r.nState = FREE;
	return b;
}

int nolf2_read_open(const char* pFile)
{
	char sPath[MAX_PATH];
	return nolf2_path(pFile, sPath, sizeof(sPath)) ? sceIoOpen(sPath, SCE_O_RDONLY, 0) : -1;
}

bool nolf2_read_from(int fd, unsigned nPos, unsigned n, void* pDst)
{
	for (unsigned nDone = 0; fd >= 0;)
	{
		if (nDone == n)
			return true;
		const int nGot = sceIoPread(fd, (char*)pDst + nDone, n - nDone, nPos + nDone);
		if (nGot <= 0)
			return false;
		nDone += nGot;
	}
	return false;
}

void nolf2_read_close(int fd)
{
	if (fd >= 0)
		sceIoClose(fd);
}

bool nolf2_read_thread(void (*pfn)(void*), void* pArg)
{
	struct Start { void (*pfn)(void*); void* pArg; } s = { pfn, pArg };
	const SceUID n = sceKernelCreateThread("nolf2_waves", [](SceSize, void* p) -> int
	{
		const Start s = *(const Start*)p;
		s.pfn(s.pArg);
		return sceKernelExitDeleteThread(0);
	}, 0xBE, 64 * 1024, 0, nolf2_spare_core(), NULL);
	return n >= 0 && sceKernelStartThread(n, sizeof(s), &s) >= 0;
}
