/*
 * nolf2_frame.h: the renderer in two halves (docs/PORT_PLAN.md).
 *
 * The frontend, on the game's thread, records what the engine asks of the
 * renderer in a packet: the calls in order, with a copy of all they read. The
 * backend, a thread of its own, runs the packet with the engine's renderer.
 * A packet is the frontend's until it is submitted, then nobody writes it, and
 * it is empty again once the backend is through. There are two, so the game
 * is at most a frame ahead of the backend.
 *
 * Whatever cannot be recorded is synchronous: the packet so far is submitted,
 * the backend finishes, and the call runs on the game's thread, as if there
 * was one thread only.
 *
 * The idea of a buffer with one owner at a time comes from Rinnegatamante's
 * Resident Evil 4 port (CC0), platform/renderer/gx_command_buffer.h.
 */
#ifndef NOLF2_FRAME_H
#define NOLF2_FRAME_H

#include <new>
#include <string.h>
#include <type_traits>

/* The thread's own register: which thread this is, without a call */
static inline const void* nolf2_thread()
{
	const void* p;
	__asm__ ("mrc p15, 0, %0, c13, c0, 3" : "=r"(p));
	return p;
}

extern const void* g_pNolf2Backend;	/* the backend's nolf2_thread() */

/* Of what each half has its own: 1 for the backend, 0 for any other thread */
static inline int nolf2_side() { return nolf2_thread() == g_pNolf2Backend; }

/* Makes the calling thread the game's and starts the backend */
bool nolf2_frame_init();
/* From here on (true) calls may be recorded: there is a device */
void nolf2_frame_ready(bool bReady);
/* Whether the calling thread records; otherwise it runs the call itself,
 * being the backend, or in a Nolf2FrameSync, or with recording off */
bool nolf2_frame_recording();
/* Recording is off until the next end of frame: for code that draws with the
 * device itself */
void nolf2_frame_off();

/* Memory of the packet being recorded; lasts until the backend is through */
void* nolf2_frame_alloc(unsigned nBytes);
void nolf2_frame_push(void (*pfn)(void*), void* pArg);

/* The frame is whole: the packet goes to the backend */
void nolf2_frame_end();
/* Until the backend has nothing left; submits what is recorded so far */
void nolf2_frame_drain(const char* pWhy);

/* A synchronous stretch of the calling thread */
struct Nolf2FrameSync
{
	explicit Nolf2FrameSync(const char* pWhy);
	~Nolf2FrameSync();
	bool m_bGame;
};

template <class F> struct Nolf2FrameRun { static void Run(void* p) { (*(F*)p)(); } };

/* Records f, copied with what it captures */
template <class F> void Nolf2Record(F f)
{
	static_assert(std::is_trivially_copyable<F>::value, "a packet is bytes");
	nolf2_frame_push(Nolf2FrameRun<F>::Run, new (nolf2_frame_alloc(sizeof(F))) F(f));
}

template <class T> T* Nolf2FrameCopy(const T* p, unsigned n)
{
	return n ? (T*)memcpy(nolf2_frame_alloc(n * sizeof(T)), (const void*)p, n * sizeof(T)) : NULL;
}

#endif /* NOLF2_FRAME_H */
