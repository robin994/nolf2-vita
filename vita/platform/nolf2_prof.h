/*
 * nolf2_prof.h: what the game thread's time goes to, finer than the engine's
 * FrameTimeLog: whole calls, a few a frame. The vitaGL backend logs the means
 * and starts them again (d3d8.log). Times are inclusive.
 */
#ifndef NOLF2_PROF_H
#define NOLF2_PROF_H

#include <psp2/kernel/processmgr.h>
#include <stdint.h>

/* The game's side, then render_a's */
#define NOLF2_PROF_PARTS(X) X(INTERFACE, "interface") X(PLAYER, "player") X(SFX, "special fx") X(FX, "clientfx update") \
	X(CAMERA, "camera") X(FXDRAW, "clientfx draw") X(DRAW2D, "2D") \
	X(VISIBLE, "[visible") X(WORLD, "world") X(MODELINFO, "model queue") X(MODELS, "models") X(TRANSLUCENT, "translucent") X(FLUSH, "objects in all]") \
	X(POSE, "[models' pose") X(COPY, "scene copy]") X(BACKEND, "backend") X(BACKENDWAIT, "waiting for the backend") \
	X(JOBWAIT, "waiting for core 3") X(JOBS, "work on core 3") X(DECODE, "sound decoding, all threads")

#define NOLF2_PROF_ENUM(n, s) NOLF2_PROF_##n,
enum { NOLF2_PROF_PARTS(NOLF2_PROF_ENUM) NOLF2_PROF_COUNT };

extern "C" uint64_t g_aNolf2Prof[NOLF2_PROF_COUNT];	/* win32_misc.cpp, which every module reaches; microseconds */

/* The game's special effects by type (SFXMsgIds.h) */
enum { NOLF2_PROF_FXTYPES = 64 };
extern "C" uint64_t g_aNolf2ProfFx[NOLF2_PROF_FXTYPES];

struct Nolf2Prof {
	explicit Nolf2Prof(int n) : m_n(n), m_nStart(sceKernelGetProcessTimeWide()) {}
	~Nolf2Prof() { g_aNolf2Prof[m_n] += sceKernelGetProcessTimeWide() - m_nStart; }
	int m_n;
	uint64_t m_nStart;
};

struct Nolf2ProfFx {
	explicit Nolf2ProfFx(int n) : m_n(n), m_nStart(sceKernelGetProcessTimeWide()) {}
	~Nolf2ProfFx() { if (m_n < NOLF2_PROF_FXTYPES) g_aNolf2ProfFx[m_n] += sceKernelGetProcessTimeWide() - m_nStart; }
	int m_n;
	uint64_t m_nStart;
};

#endif /* NOLF2_PROF_H */
