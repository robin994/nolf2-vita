/*
 * gpu_prof.c: diagnostics (NOLF2_GPU_PROF): what the GPU's time goes to, scene
 * by scene. vitaGL's calls to sceGxm pass here (--wrap); each scene gets a
 * vertex notification, vitaGL's own fence tells its fragments, and a thread
 * looks at both every 100 us. log.txt gets the means, by the scene's order in
 * the frame.
 *
 * vertex: from the scene's submission, or the end of the last one's vertices.
 * pixels: from its vertices, or the end of the last one's pixels.
 *
 * And what the player sees: how many refreshes each frame stays on the screen.
 */
#include <psp2/display.h>
#include <psp2/gxm.h>
#include <psp2/kernel/processmgr.h>
#include <psp2/kernel/threadmgr.h>
#include <stdio.h>
#include <string.h>

void nolf2_log(const char* fmt, ...);
int __real_sceGxmBeginScene(SceGxmContext*, unsigned int, const SceGxmRenderTarget*, const SceGxmValidRegion*, SceGxmSyncObject*,
	SceGxmSyncObject*, const SceGxmColorSurface*, const SceGxmDepthStencilSurface*);
int __real_sceGxmEndScene(SceGxmContext*, const SceGxmNotification*, const SceGxmNotification*);
int __real_sceGxmDisplayQueueAddEntry(SceGxmSyncObject*, SceGxmSyncObject*, const void*);

enum { RING = 64, SCENES = 10, FRAMES = 120 };

typedef struct {
	uint64_t nKick, nVertex, nPixels;
	volatile unsigned int* pFence;
	unsigned int nFence, nMine, nStride, nIndex;
	unsigned int nFrame;
} Scene;

static Scene g_aRing[RING];
static volatile unsigned int g_nIn, g_nOut;	/* scenes sent, scenes measured */
static volatile unsigned int* g_pMine;
static unsigned int g_nStride, g_nIndex, g_nFrame;	/* the scene being sent */
static unsigned int g_nLastFrame;	/* of the scene measured last */
static uint64_t g_nLastVertex, g_nLastPixels, g_nFrameStart;
static uint64_t g_aVertex[SCENES], g_aPixels[SCENES], g_nSpan;
static unsigned int g_aCount[SCENES], g_aStride[SCENES], g_nFrames;
static uint64_t g_nBusy;

static uint64_t Max(uint64_t a, uint64_t b) { return a > b ? a : b; }

static void FrameEnded(void)
{
	g_nSpan += g_nLastPixels - g_nFrameStart;
	g_nFrameStart = g_nLastPixels;
	if (++g_nFrames < FRAMES)
		return;
	char a[600];
	int n = snprintf(a, sizeof(a), "gpu: a frame every %.2f ms, pixels %.2f ms; scenes (width: vertices + pixels):", g_nSpan / 1000.0f / FRAMES, g_nBusy / 1000.0f / FRAMES);
	for (int k = 0; k < SCENES; ++k)
		if (g_aCount[k] && n < (int)sizeof(a) - 40)
			n += snprintf(a + n, sizeof(a) - n, " %u: %.2f + %.2f;", g_aStride[k], g_aVertex[k] / 1000.0f / FRAMES, g_aPixels[k] / 1000.0f / FRAMES);
	nolf2_log("%s", a);
	memset(g_aVertex, 0, sizeof(g_aVertex));
	memset(g_aPixels, 0, sizeof(g_aPixels));
	memset(g_aCount, 0, sizeof(g_aCount));
	g_nSpan = g_nBusy = 0;
	g_nFrames = 0;
}

static void Measured(const Scene* s)
{
	/* The first scene of a frame closes the one before */
	if (s->nFrame != g_nLastFrame)
		FrameEnded();
	g_nLastFrame = s->nFrame;
	const unsigned int i = s->nIndex < SCENES ? s->nIndex : SCENES - 1;
	const uint64_t nPixels = s->nPixels - Max(s->nVertex, g_nLastPixels);
	g_aVertex[i] += s->nVertex - Max(s->nKick, g_nLastVertex);
	g_aPixels[i] += nPixels;
	g_aStride[i] = s->nStride;
	++g_aCount[i];
	g_nBusy += nPixels;
	g_nLastVertex = s->nVertex;
	g_nLastPixels = s->nPixels;
}

static int Watch(SceSize n, void* p)
{
	unsigned int nVertex = 0;
	for (;;)
	{
		sceKernelDelayThread(100);
		const uint64_t nNow = sceKernelGetProcessTimeWide();
		while (nVertex != g_nIn && (int)(*g_pMine - g_aRing[nVertex % RING].nMine) >= 0)
			g_aRing[nVertex++ % RING].nVertex = nNow;
		while (g_nOut != nVertex)
		{
			Scene* s = &g_aRing[g_nOut % RING];
			if ((int)(*s->pFence - s->nFence) < 0)
				break;
			s->nPixels = nNow;
			Measured(s);
			++g_nOut;
		}
	}
	return 0;
}

int __wrap_sceGxmBeginScene(SceGxmContext* c, unsigned int nFlags, const SceGxmRenderTarget* rt, const SceGxmValidRegion* r, SceGxmSyncObject* v,
	SceGxmSyncObject* f, const SceGxmColorSurface* pColor, const SceGxmDepthStencilSurface* d)
{
	g_nStride = pColor ? sceGxmColorSurfaceGetStrideInPixels(pColor) : 0;
	return __real_sceGxmBeginScene(c, nFlags, rt, r, v, f, pColor, d);
}

int __wrap_sceGxmEndScene(SceGxmContext* c, const SceGxmNotification* pVertex, const SceGxmNotification* pPixels)
{
	if (!g_pMine)
	{
		g_pMine = sceGxmGetNotificationRegion() + 500;
		*g_pMine = 0;
		const SceUID n = sceKernelCreateThread("nolf2_gpu_prof", Watch, 0x40, 0x4000, 0, SCE_KERNEL_CPU_MASK_USER_2, NULL);
		if (n < 0 || sceKernelStartThread(n, 0, NULL) < 0)
			nolf2_log("gpu: no thread, %x", n);
	}
	if (pVertex || !pPixels || g_nIn - g_nOut >= RING - 1)
		return __real_sceGxmEndScene(c, pVertex, pPixels);
	Scene* s = &g_aRing[g_nIn % RING];
	s->pFence = pPixels->address;
	s->nFence = pPixels->value;
	s->nMine = g_nIn + 1;
	s->nStride = g_nStride;
	s->nIndex = g_nIndex++;
	s->nFrame = g_nFrame;
	const SceGxmNotification Mine = { g_pMine, g_nIn + 1 };
	s->nKick = sceKernelGetProcessTimeWide();
	const int nResult = __real_sceGxmEndScene(c, &Mine, pPixels);
	__sync_synchronize();
	++g_nIn;
	return nResult;
}

int __wrap_sceGxmDisplayQueueAddEntry(SceGxmSyncObject* a, SceGxmSyncObject* b, const void* p)
{
	++g_nFrame;
	g_nIndex = 0;
	return __real_sceGxmDisplayQueueAddEntry(a, b, p);
}

/* vitaGL's display callback: a frame that comes late leaves the one before it
 * on the screen for more than one refresh */
int __real_sceDisplaySetFrameBuf(const SceDisplayFrameBuf*, SceDisplaySetBufSync);
int __wrap_sceDisplaySetFrameBuf(const SceDisplayFrameBuf* p, SceDisplaySetBufSync nSync)
{
	static int s_nLast;
	static unsigned int s_aStay[4], s_nFlips;
	const int nNow = sceDisplayGetVcount(), n = nNow - s_nLast;
	s_nLast = nNow;
	++s_aStay[n < 1 ? 0 : n > 3 ? 3 : n];
	if (n > 1 && n < 600)
		nolf2_log("screen: a frame stayed %d refreshes, at %.3f s", n, sceKernelGetProcessTimeWide() / 1000000.0);
	if (++s_nFlips == 600)
	{
		nolf2_log("screen: of 600 frames %u stayed 1 refresh, %u 2, %u more", s_aStay[1], s_aStay[2], s_aStay[3]);
		memset(s_aStay, 0, sizeof(s_aStay));
		s_nFlips = 0;
	}
	return __real_sceDisplaySetFrameBuf(p, nSync);
}
