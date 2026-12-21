// kernel32 critical sections on the Vita's lightweight mutexes.
//
// A Win32 critical section is recursive (the owning thread may enter it
// again) and needs no kernel call when it is free; SceKernelLwMutex with the
// recursive attribute is the same object. The mutex's work area must stay
// where it was created, so the CRITICAL_SECTION holds a pointer to one.

#include <windows.h>

#include <malloc.h>
#include <stdlib.h>
#include <psp2/kernel/threadmgr.h>

void WINAPI InitializeCriticalSection(LPCRITICAL_SECTION cs)
{
	SceKernelLwMutexWork* work = (SceKernelLwMutexWork*)memalign(8, sizeof(SceKernelLwMutexWork));
	sceKernelCreateLwMutex(work, "nolf2_cs", SCE_KERNEL_MUTEX_ATTR_RECURSIVE, 0, NULL);
	cs->impl = work;
}

void WINAPI DeleteCriticalSection(LPCRITICAL_SECTION cs)
{
	SceKernelLwMutexWork* work = (SceKernelLwMutexWork*)cs->impl;
	if (!work)
		return;
	sceKernelDeleteLwMutex(work);
	free(work);
	cs->impl = NULL;
}

void WINAPI EnterCriticalSection(LPCRITICAL_SECTION cs)
{
	sceKernelLockLwMutex((SceKernelLwMutexWork*)cs->impl, 1, NULL);
}

void WINAPI LeaveCriticalSection(LPCRITICAL_SECTION cs)
{
	sceKernelUnlockLwMutex((SceKernelLwMutexWork*)cs->impl, 1);
}
