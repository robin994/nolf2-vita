/*
 * nolf2_job.h: work the game thread gives to the fourth core (CapUnlocker).
 *
 * For calculations that only touch their own data, between two points of the
 * game thread: Nolf2JobStart hands one over, nolf2_job_wait comes before
 * anything reads or frees what the jobs write. The result is the same as
 * running it on the spot: the same code, with the caller's floating point
 * mode. A job nobody has taken yet is run by the thread that waits for it,
 * so without the fourth core, or with the system using it, nothing stops.
 */
#ifndef NOLF2_JOB_H
#define NOLF2_JOB_H

#include <new>
#include <type_traits>

enum { NOLF2_JOB_BYTES = 128 };

extern "C" {
/* Makes the worker; without it (no fourth core) jobs run where they start */
void nolf2_job_init(bool bFourthCore);
/* The affinity mask of the core the game leaves free: the fourth, or with no
 * CapUnlocker the third */
int nolf2_spare_core(void);
/* Moves the calling thread there */
void nolf2_to_spare_core(void);
/* A slot's memory for the job's data, NULL if none is free; then its start */
void* nolf2_job_alloc();
void nolf2_job_start(void* pSlot, void (*pfn)(void*));
/* Until every job started is done. Cheap when there are none */
void nolf2_job_wait();
/* Jobs the waiting thread had to run itself, and all, since the last call */
void nolf2_job_stats(unsigned* pStolen, unsigned* pAll);
}

template <class F> struct Nolf2JobRun { static void Run(void* p) { (*(F*)p)(); } };

template <class F> void Nolf2JobStart(F f)
{
	static_assert(sizeof(F) <= NOLF2_JOB_BYTES && std::is_trivially_destructible<F>::value, "a job's data is copied");
	if (void* p = nolf2_job_alloc())
	{
		new (p) F(f);
		nolf2_job_start(p, Nolf2JobRun<F>::Run);
	}
	else
		f();
}

#endif /* NOLF2_JOB_H */
