// CSysThread's out-of-line methods on the Vita's kernel threads, in place of
// sys/win/ltthread.cpp (the class is vita/platform/sys/linux/ltthread.h).
//
// Windows suspends and resumes the thread (SuspendThread/ResumeThread) for
// Sleep and Wakeup; the Vita's user threads cannot be suspended, so the
// thread waits for its signal (sceKernelWaitSignal) and Wakeup sends it.
// The one user, LThread (SLoaderThread, the server's world loader), only
// sleeps from its own thread, where the two agree; a wakeup sent before the
// sleep is kept instead of lost, which only makes a lost-wakeup hang
// impossible. Term from another thread cannot kill a Vita thread: LThread
// stops its thread with its stop event first (LThread::Terminate), so Term
// only waits for it.

#include "bdefs.h"
#include "stdlterror.h"
#include "ithread.h"
#include "systhread.h"

#include <psp2/kernel/threadmgr.h>

// Windows' threads reserve a megabyte whatever the commit size given to
// _beginthreadex (THREAD_STACK_SIZE); a 64 KB Vita stack would be a real
// limit, so the loader gets 256 KB.
static const SceSize kVitaThreadStack = 256 * 1024;

ESTDLTResults CSysThread::Run(EThreadPriority pri)
{
	m_hThread = sceKernelCreateThread("LTThread", &CSysThread::ThreadLaunch, LTPriToVitaPri(pri),
		THREAD_STACK_SIZE > kVitaThreadStack ? THREAD_STACK_SIZE : kVitaThreadStack, 0, 0, NULL);
	if (m_hThread < 0)
	{
		m_hThread = 0;
		CRITICAL_ERROR("CSysThread::Run", "Can't create thread\n");
		return STDLT_ERROR;
	}
	m_ThreadID = m_hThread;
	CSysThread* self = this;
	if (sceKernelStartThread(m_hThread, sizeof(self), &self) < 0)
	{
		sceKernelDeleteThread(m_hThread);
		m_hThread = m_ThreadID = 0;
		CRITICAL_ERROR("CSysThread::Run", "Can't resume thread\n");
		return STDLT_ERROR;
	}
	return STDLT_OK;
}

ESTDLTResults CSysThread::Wakeup()
{
	bool bSignal = true;

	m_Lock.Lock();
	if (IsInThisThread())
	{
		m_LocalWakeup++;
		bSignal = false;
	}
	m_Lock.Unlock();

	if (bSignal)
	{
		int r = sceKernelSendSignal(m_hThread);
		// A signal already waiting is the same wakeup
		return (r >= 0 || r == (int)SCE_KERNEL_ERROR_ALREADY_SENT) ? STDLT_OK : STDLT_ERROR;
	}
	return STDLT_OK;
}

void CSysThread::Sleep()
{
	bool bWait = true;

	m_Lock.Lock();
	if (m_LocalWakeup > 0)
	{
		m_LocalWakeup--;
		bWait = false;
	}
	m_Lock.Unlock();

	if (!bWait)
		return;
	if (!IsInThisThread())
	{
		dsi_ConsolePrint("CSysThread::Sleep: the Vita cannot suspend another thread");
		return;
	}
	sceKernelWaitSignal(0, 0, NULL);
}

ESTDLTResults CSysThread::Term(bool blocking)
{
	if (m_hThread == 0)
		return STDLT_OK;
	if (IsInThisThread())
		sceKernelExitThread(0);
	m_Lock.Lock();
	bool active = IsThreadActive();
	m_Lock.Unlock();
	if (active && blocking)
		WaitForTerm();
	return STDLT_OK;
}

void CSysThread::WaitForTerm()
{
	if (m_hThread > 0)
		sceKernelWaitThreadEnd(m_hThread, NULL, NULL);
}

bool CSysThread::IsThreadActive() const
{
	if (m_hThread <= 0)
		return false;
	int status;
	// Not dormant yet: still running
	return sceKernelGetThreadExitStatus(m_hThread, &status) == (int)SCE_KERNEL_ERROR_NOT_DORMANT;
}

int CSysThread::ThreadLaunch(SceSize, void* argp)
{
	CSysThread* self = *(CSysThread**)argp;
	self->ThreadInit();
	self->ThreadRun();
	self->ThreadTerm();
	return 0;
}

ESTDLTResults CSysThread::ThreadInit()
{
	return STDLT_OK;
}

ESTDLTResults CSysThread::ThreadTerm()
{
	return STDLT_OK;
}
