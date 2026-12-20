// ------------------------------------------------------------------------- //
//
// Vita: the engine's thread and synchronization classes, the header that
// src/Engine/runtime/kernel/src/systhread.h includes under __LINUX.
//
// Same classes, members, methods and semantics as sys/win/ltthread.h, on
// the Vita kernel's primitives instead of Win32's:
//
//   CSysSyncVar    Win32 mutex (recursive for its owner)  -> kernel mutex,
//                                                            recursive
//   CSysSerialVar  CRITICAL_SECTION (recursive)           -> lightweight
//                                                            mutex, recursive
//   CSysEventVar   auto-reset event (CreateEvent(FALSE,   -> semaphore, max 1:
//                  FALSE)): SetEvent on a set event is      signalling a full
//                  a no-op, one waiter released per set     one is the same
//                                                            no-op
//   CSysThread     _beginthreadex thread                  -> kernel thread
//
// CSysThread's out-of-line methods are in vita/platform/kernel/
// ltthread_vita.cpp (phase F2), as sys/win/ltthread.cpp has Windows'.
//
// A CSysSerialVar must not be copied or moved once built: the lightweight
// mutex lives in its work area. CRITICAL_SECTION has the same rule.
//
// ------------------------------------------------------------------------- //

#ifndef __LTTHREAD_H__
#define __LTTHREAD_H__

#ifndef __STDLTERROR_H__
#include "stdlterror.h"
#endif

#ifndef __ITHREAD_H__
#include "ithread.h"
#endif

#include <psp2/kernel/threadmgr.h>
#include <psp2/kernel/error.h>

#ifndef INFINITE
#define INFINITE 0xFFFFFFFF     // Win32's value: wait without a time limit
#endif

#define THREAD_STACK_SIZE 65536 // 64K thread stacks (as Windows)

//
// CSysSyncVar
//
class CSysSyncVar : public ISyncVar {
    public:
        CSysSyncVar();
        ~CSysSyncVar();
        ESyncResult Begin();
        ESyncResult End();
        ESyncResult Wait();
    protected:
        SceUID m_hMutex;        // Win32: HANDLE m_hMutex
}; // CSysSyncVar

inline
CSysSyncVar::CSysSyncVar()
{
    m_hMutex = sceKernelCreateMutex("CSysSyncVar", SCE_KERNEL_MUTEX_ATTR_RECURSIVE, 0, NULL);
}

inline
CSysSyncVar::~CSysSyncVar()
{
    if (m_hMutex >= 0)
        sceKernelDeleteMutex(m_hMutex);
}

inline ESyncResult
CSysSyncVar::Begin()
{
    return (sceKernelLockMutex(m_hMutex, 1, NULL) < 0 ? SYNC_ERROR : SYNC_OK);
}

inline ESyncResult
CSysSyncVar::End()
{
    return (sceKernelUnlockMutex(m_hMutex, 1) < 0 ? SYNC_ERROR : SYNC_OK);
}

inline ESyncResult
CSysSyncVar::Wait()
{
    if (sceKernelLockMutex(m_hMutex, 1, NULL) >= 0)
        return (sceKernelUnlockMutex(m_hMutex, 1) < 0 ? SYNC_ERROR : SYNC_OK);
    return(SYNC_ERROR);
}

//
// CSysSerialVar
//
class CSysSerialVar : public ISerialVar
{
    public:
        CSysSerialVar();
        ~CSysSerialVar();
        ESyncResult Lock();
        ESyncResult Unlock();
    protected:
        SceKernelLwMutexWork m_CritSect;   // Win32: CRITICAL_SECTION m_CritSect
    private:
        CSysSerialVar(const CSysSerialVar&);
        CSysSerialVar& operator=(const CSysSerialVar&);
};

inline
CSysSerialVar::CSysSerialVar()
{
    sceKernelCreateLwMutex(&m_CritSect, "CSysSerialVar", SCE_KERNEL_MUTEX_ATTR_RECURSIVE, 0, NULL);
}

inline
CSysSerialVar::~CSysSerialVar()
{
    sceKernelDeleteLwMutex(&m_CritSect);
}

inline ESyncResult
CSysSerialVar::Lock()
{
    sceKernelLockLwMutex(&m_CritSect, 1, NULL);
    return(SYNC_OK);
}

inline ESyncResult
CSysSerialVar::Unlock()
{
    sceKernelUnlockLwMutex(&m_CritSect, 1);
    return(SYNC_OK);
}

//
// CSysEventVar
//
class CSysEventVar : public IEventVar {
	public:
		CSysEventVar();
		~CSysEventVar();
		ESyncResult Signal();
		ESyncResult WaitFor(uint32 timeout_ms =INFINITE);
		ESyncResult Lock() { return m_Mutex.Lock(); }
		ESyncResult Unlock() { return m_Mutex.Unlock(); }
	protected:
		CSysSerialVar m_Mutex;
		SceUID m_hEvent;        // Win32: HANDLE m_hEvent
};

inline
CSysEventVar::CSysEventVar() {
	m_hEvent = sceKernelCreateSema("CSysEventVar", 0, 0, 1, NULL);
}

// Windows never closed the event handle (no destructor); the Vita has far
// fewer kernel objects, so it is given back here.
inline
CSysEventVar::~CSysEventVar() {
	if (m_hEvent >= 0)
		sceKernelDeleteSema(m_hEvent);
}

inline ESyncResult
CSysEventVar::Signal() {
	int r = sceKernelSignalSema(m_hEvent, 1);
	// SetEvent on an event that is already set succeeds and changes nothing.
	return (r >= 0 || r == (int)SCE_KERNEL_ERROR_SEMA_OVF) ? SYNC_OK : SYNC_ERROR;
}

inline ESyncResult
CSysEventVar::WaitFor(uint32 timeout_ms) {
	m_Mutex.Unlock();
	SceUInt timeout_us = (SceUInt)(timeout_ms * 1000);
	int r = sceKernelWaitSema(m_hEvent, 1, timeout_ms == INFINITE ? NULL : &timeout_us);
	if (r >= 0)
	{
		m_Mutex.Lock(); // Lock on success to duplicate pthread_cond_timedwait
		return SYNC_OK;
	}
	if (r == (int)SCE_KERNEL_ERROR_WAIT_TIMEOUT)
	{
		m_Mutex.Lock(); // Lock on timeout to duplicate pthread_cond_timedwait
		return SYNC_TIMEOUT;
	}
	return SYNC_ERROR;
}

//
// CSysThread
//
class CSysThread : public IThread
{
    public:
        CSysThread();
        virtual ESTDLTResults Run(EThreadPriority pri = ThreadNormal);
        virtual ESTDLTResults Wakeup();
        virtual ESTDLTResults Term(bool blocking = true); // avoid using this function if possible!
        virtual void          WaitForTerm();

    protected:
        bool    IsInThisThread() const;
        bool    IsThreadActive() const;

        static  int                     ThreadLaunch(SceSize args, void *argp);
        virtual void                    ThreadRun() = 0;
        virtual ESTDLTResults           ThreadInit();
        virtual ESTDLTResults           ThreadTerm();
        virtual void                    Sleep();

    protected:
        int     LTPriToVitaPri(EThreadPriority pri);
        SceUID  GetVitaThreadHandle() { return m_hThread; }

    private:
        CSysSerialVar m_Lock; // thread-safe access to m_LocalWakeup
        int m_LocalWakeup;
        SceUID m_hThread;       // Win32: HANDLE m_hThread
        SceUID m_ThreadID;      // Win32: the thread id; the Vita: the same
                                // id as m_hThread, kept apart as Windows does
}; // CSysThread

inline
CSysThread::CSysThread()
  : m_LocalWakeup(0),
    m_hThread(0),
    m_ThreadID(0)
{
    m_LocalWakeup=0;
} // CSysThread constructor

// Vita thread priorities: 64 (highest) to 191 (lowest) for user threads.
// 0x10000100 is the kernel's "default user priority", which takes a signed
// offset (the official SDK's SCE_KERNEL_DEFAULT_PRIORITY_USER; VitaSDK has no
// name for it). THREAD_PRIORITY_LOWEST..HIGHEST is -2..+2 around normal on
// Windows; a lower Vita number is a higher priority. To check on hardware
// (phase F2).
#define VITA_THREAD_PRIORITY_DEFAULT 0x10000100
inline int
CSysThread::LTPriToVitaPri(EThreadPriority pri)
{
    if (pri == ThreadLow)  // aka ThreadPri0
        return VITA_THREAD_PRIORITY_DEFAULT + 2;
    else if (pri == ThreadPri1)
        return VITA_THREAD_PRIORITY_DEFAULT + 1;
    else if (pri == ThreadNormal) // aka ThreadPri2
        return VITA_THREAD_PRIORITY_DEFAULT;
    else if (pri == ThreadPri3)
        return VITA_THREAD_PRIORITY_DEFAULT - 1;
    return VITA_THREAD_PRIORITY_DEFAULT - 2;
}

inline bool
CSysThread::IsInThisThread() const
{
    return m_ThreadID > 0 && sceKernelGetThreadId() == m_ThreadID;
} // CSysThread::IsInThisThread

#endif  // __LTTHREAD_H__
