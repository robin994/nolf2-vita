// nolf2_job.h. In this library because every module reaches it.

#include "nolf2_job.h"
#include "nolf2_prof.h"
#include "nolf2_shown.h"

#include <psp2/kernel/threadmgr.h>

#include <atomic>

extern "C" { const float (*g_pNolf2Sides)[4]; void (*g_pfnNolf2SnowWait)(); }

extern "C" void nolf2_log(const char* fmt, ...) __attribute__((format(printf, 1, 2)));

namespace
{
	enum { FREE, FILLING, QUEUED, RUNNING };

	struct Job
	{
		std::atomic<int> nState;
		void (*pfn)(void*);
		unsigned nFPSCR;
		alignas(16) unsigned char aData[NOLF2_JOB_BYTES];
	};

	Job g_aJobs[8];
	std::atomic<int> g_nLive(0);	// not FREE
	std::atomic<unsigned> g_nAll(0), g_nStolen(0);
	SceUID g_Wake = -1;
	bool g_bWorker, g_bFourthCore;

	unsigned GetFPSCR() { unsigned n; __asm__ volatile("vmrs %0, fpscr" : "=r"(n)); return n; }
	void SetFPSCR(unsigned n) { __asm__ volatile("vmsr fpscr, %0" : : "r"(n)); }

	bool Take(Job& j)
	{
		int n = QUEUED;
		if (!j.nState.compare_exchange_strong(n, RUNNING))
			return false;
		j.pfn(j.aData);
		j.nState.store(FREE);
		--g_nLive;
		return true;
	}

	int Worker(SceSize, void*)
	{
		for (;;)
		{
			sceKernelWaitSema(g_Wake, 1, NULL);
			for (Job& j : g_aJobs)
				if (j.nState.load() == QUEUED)
				{
					Nolf2Prof cProf(NOLF2_PROF_JOBS);
					SetFPSCR(j.nFPSCR);
					Take(j);
				}
		}
		return 0;
	}
}

extern "C" {

void nolf2_job_init(bool bFourthCore)
{
	g_bFourthCore = bFourthCore;
	if (!bFourthCore || g_bWorker)
		return;
	g_Wake = sceKernelCreateSema("nolf2 jobs", 0, 0, 8, NULL);
	const SceUID n = sceKernelCreateThread("nolf2_jobs", Worker, 0x10000100, 64 * 1024, 0, SCE_KERNEL_CPU_MASK_SYSTEM, NULL);
	g_bWorker = g_Wake >= 0 && n >= 0 && sceKernelStartThread(n, 0, NULL) >= 0;
	nolf2_log("jobs: core 3 %s (0x%08x)", g_bWorker ? "takes them" : "refused, the game thread does them", (unsigned)n);
}

int nolf2_spare_core()
{
	return g_bFourthCore ? SCE_KERNEL_CPU_MASK_SYSTEM : SCE_KERNEL_CPU_MASK_USER_2;
}

void nolf2_to_spare_core()
{
	sceKernelChangeThreadCpuAffinityMask(sceKernelGetThreadId(), nolf2_spare_core());
}

void* nolf2_job_alloc()
{
	if (g_bWorker)
		for (Job& j : g_aJobs)
		{
			int n = FREE;
			if (j.nState.compare_exchange_strong(n, FILLING))
			{
				++g_nLive;
				return j.aData;
			}
		}
	return NULL;
}

void nolf2_job_start(void* pSlot, void (*pfn)(void*))
{
	for (Job& j : g_aJobs)
		if (j.aData == pSlot)
		{
			j.pfn = pfn;
			j.nFPSCR = GetFPSCR();
			++g_nAll;
			j.nState.store(QUEUED);
			sceKernelSignalSema(g_Wake, 1);
			return;
		}
}

void nolf2_job_wait()
{
	if (!g_nLive.load())
		return;
	Nolf2Prof cProf(NOLF2_PROF_JOBWAIT);
	for (Job& j : g_aJobs)
	{
		if (Take(j))
			++g_nStolen;
		for (int i = 0; j.nState.load() == RUNNING; ++i)
			if (i > 1000)
				sceKernelDelayThread(20);
	}
}

void nolf2_job_stats(unsigned* pStolen, unsigned* pAll)
{
	*pStolen = g_nStolen.exchange(0);
	*pAll = g_nAll.exchange(0);
}

}
