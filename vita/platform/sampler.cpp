// Diagnostics (cmake -DNOLF2_SAMPLER=ON): what the game thread runs, sampled.
// "+Sample FROM SECONDS" in args.txt: from then on, for so long, a thread on
// the fourth core stops the game's every millisecond, notes its pc and lr and
// lets it go; samples.bin holds the address of nolf2_start_sampler, then the
// pairs. tools/samples.py names them.

#include <psp2/kernel/processmgr.h>
#include <psp2/kernel/threadmgr.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "nolf2_job.h"

extern "C" void nolf2_log(const char* fmt, ...) __attribute__((format(printf, 1, 2)));
extern "C" int sceKernelGetThreadContextForVM(SceUID nThread, void* pCpu, void* pVfp);
extern "C" int sceKernelSuspendThreadForVM(SceUID nThread);
extern "C" int sceKernelResumeThreadForVM(SceUID nThread);

static struct { SceUID nThread; int nFrom, nSeconds; } g_Sampler;
static uint32_t g_aSamples[2 * 60000];

void nolf2_start_sampler(const char* pCommandLine);

static int Sampler(SceSize, void*)
{
	sceKernelDelayThread((SceUInt)g_Sampler.nFrom * 1000000u);
	const uint64_t nEnd = sceKernelGetProcessTimeWide() + (uint64_t)g_Sampler.nSeconds * 1000000u;
	unsigned n = 0, nFailed = 0;
	int nError = 0;
	alignas(16) static uint32_t aCpu[64], aVfp[160];
	while (n < sizeof(g_aSamples) / 8 && sceKernelGetProcessTimeWide() < nEnd)
	{
		sceKernelDelayThread(1000);
		int r = sceKernelSuspendThreadForVM(g_Sampler.nThread);
		if (r >= 0)
		{
			r = sceKernelGetThreadContextForVM(g_Sampler.nThread, aCpu, aVfp);
			sceKernelResumeThreadForVM(g_Sampler.nThread);
		}
		if (r < 0)
		{
			nError = r;
			if (++nFailed > 100 && !n)
				break;
			continue;
		}
		g_aSamples[2 * n] = aCpu[15];
		g_aSamples[2 * n + 1] = aCpu[14];
		++n;
	}
	if (FILE* f = fopen("samples.bin", "wb"))
	{
		const uint32_t nHere = (uint32_t)(uintptr_t)&nolf2_start_sampler;
		fwrite(&nHere, 4, 1, f);
		fwrite(g_aSamples, 8, n, f);
		fclose(f);
	}
	nolf2_log("sampler: %u samples, %u failed (0x%08x)", n, nFailed, (unsigned)nError);
	return 0;
}

void nolf2_start_sampler(const char* pCommandLine)
{
	const char* p = strstr(pCommandLine, "+Sample ");
	if (!p || sscanf(p, "+Sample %d %d", &g_Sampler.nFrom, &g_Sampler.nSeconds) != 2)
		return;
	g_Sampler.nThread = sceKernelGetThreadId();
	const SceUID n = sceKernelCreateThread("nolf2_sampler", Sampler, 0x40, 0x4000, 0, nolf2_spare_core(), NULL);
	nolf2_log("sampler: from %d s for %d s (0x%08x, 0x%08x)", g_Sampler.nFrom, g_Sampler.nSeconds, (unsigned)n,
		(unsigned)(n >= 0 ? sceKernelStartThread(n, 0, NULL) : n));
}
