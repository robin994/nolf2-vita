// Diagnostics (cmake -DNOLF2_SAMPLER=ON): what the game thread runs, sampled.
// "+Sample FROM SECONDS" in args.txt: from then on, for so long, a thread on
// the fourth core stops the game's and the renderer's thread in turn, one
// every millisecond, notes its pc and lr and lets it go; samples.bin and
// samples_scene.bin hold the address of nolf2_start_sampler, then the pairs.
// tools/samples.py names them.
// On the console it has never worked: every sceKernelSuspendThreadForVM fails
// (0x80020008, 0x8002000b). The times by section (nolf2_prof.h) do.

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
static uint32_t g_aSamples[2][2 * 40000];	// the game's thread, the renderer's

void nolf2_start_sampler(const char* pCommandLine);

extern "C" SceUID g_nNolf2BackendThread;	// nolf2_frame.cpp

static int Sampler(SceSize, void*)
{
	sceKernelDelayThread((SceUInt)g_Sampler.nFrom * 1000000u);
	const SceUID an[2] = { g_Sampler.nThread, g_nNolf2BackendThread };
	const uint64_t nEnd = sceKernelGetProcessTimeWide() + (uint64_t)g_Sampler.nSeconds * 1000000u;
	const unsigned nMax = sizeof(g_aSamples[0]) / 8;
	unsigned aCount[2] = {}, aFailed[2] = {};
	int aError[2] = {};
	alignas(16) static uint32_t aCpu[64], aVfp[160];
	for (int i = 0; aCount[0] < nMax && aCount[1] < nMax && sceKernelGetProcessTimeWide() < nEnd; i ^= 1)
	{
		sceKernelDelayThread(1000);
		if (aFailed[i] > 100 && !aCount[i])
			continue;
		int r = sceKernelSuspendThreadForVM(an[i]);
		if (r >= 0)
		{
			r = sceKernelGetThreadContextForVM(an[i], aCpu, aVfp);
			sceKernelResumeThreadForVM(an[i]);
		}
		if (r < 0)
		{
			aError[i] = r;
			++aFailed[i];
			continue;
		}
		g_aSamples[i][2 * aCount[i]] = aCpu[15];
		g_aSamples[i][2 * aCount[i]++ + 1] = aCpu[14];
	}
	static const char* const k_apNames[2] = { "samples.bin", "samples_scene.bin" };
	for (int i = 0; i < 2; ++i)
	{
		if (FILE* f = fopen(k_apNames[i], "wb"))
		{
			const uint32_t nHere = (uint32_t)(uintptr_t)&nolf2_start_sampler;
			fwrite(&nHere, 4, 1, f);
			fwrite(g_aSamples[i], 8, aCount[i], f);
			fclose(f);
		}
		nolf2_log("sampler: %s: thread 0x%08x, %u samples, %u failed (0x%08x)", k_apNames[i], (unsigned)an[i], aCount[i], aFailed[i], (unsigned)aError[i]);
	}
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
