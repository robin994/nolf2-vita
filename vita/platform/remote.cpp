// Diagnostics (cmake -DNOLF2_REMOTE=ON): the log and the threads' state over
// the network, on port 1400, for a game that stops without a core dump. The
// card is not touched: it may be what is stuck.
//
// One connection at a time (tools/vita_remote.py), one letter for each
// request: 'l' answers the log's lines since the last 'l', 't' every thread's
// state, what it waits for and who holds it, and the eboot's addresses on its
// stack. An answer is its length (4 bytes) and its text.

#include <algorithm>
#include <stdarg.h>
#include <stdio.h>
#include <string.h>
#include <string>

#include <psp2/kernel/modulemgr.h>
#include <psp2/kernel/processmgr.h>
#include <psp2/kernel/threadmgr.h>
#include <psp2/net/net.h>
#include <psp2/sysmodule.h>

// Not in VitaSDK's headers
struct SceKernelLwMutexInfo
{
	SceSize size;
	SceUID uid;
	char name[32];
	SceUInt attr;
	void* pWork;
	int initCount, currentCount;
	SceUID currentOwnerId;
	SceUInt32 numWaitThreads;
};
extern "C" int sceKernelGetLwMutexInfoById(SceUID, SceKernelLwMutexInfo*);
extern "C" int sceKernelGetCondInfo(SceUID, SceKernelCondInfo*);
extern "C" int sceKernelGetModuleInfoByAddr(void*, SceKernelModuleInfo*);

extern volatile unsigned g_nNolf2Beat;	// win32_window.cpp

namespace
{
	enum { PORT = 1400, MAX_THREADS = 128, LOG = 512 * 1024 };
	SceUID g_aThreads[MAX_THREADS];
	unsigned g_nThreads;
	char g_aLog[LOG];	// with nolf2_log's lock held to write
	volatile unsigned g_nLog;	// all that was ever written

	void Add(std::string& s, const char* p, ...)
	{
		char a[400];
		va_list ap;
		va_start(ap, p);
		vsnprintf(a, sizeof(a), p, ap);
		va_end(ap);
		s += a;
	}

	void What(std::string& s, SceUID n)
	{
		SceKernelSemaInfo Sema;
		SceKernelMutexInfo Mutex;
		SceKernelLwMutexInfo Lw;
		SceKernelCondInfo Cond;
		SceKernelEventFlagInfo Flag;
		Sema.size = sizeof(Sema);
		Mutex.size = sizeof(Mutex);
		Lw.size = sizeof(Lw);
		Cond.size = sizeof(Cond);
		Flag.size = sizeof(Flag);
		if (n <= 0)
			return;
		if (sceKernelGetSemaInfo(n, &Sema) >= 0)
			Add(s, " sema \"%s\" %d", Sema.name, Sema.currentCount);
		else if (sceKernelGetMutexInfo(n, &Mutex) >= 0)
			Add(s, " mutex \"%s\" of 0x%08x", Mutex.name, (unsigned)Mutex.currentOwnerId);
		else if (sceKernelGetLwMutexInfoById(n, &Lw) >= 0)
			Add(s, " lwmutex \"%s\" of 0x%08x", Lw.name, (unsigned)Lw.currentOwnerId);
		else if (sceKernelGetCondInfo(n, &Cond) >= 0)
			Add(s, " cond \"%s\"", Cond.name);
		else if (sceKernelGetEventFlagInfo(n, &Flag) >= 0)
			Add(s, " flag \"%s\"", Flag.name);
	}

	std::string Threads()
	{
		std::string s;
		SceKernelModuleInfo Module;
		Module.size = sizeof(Module);
		unsigned nText = 0, nEnd = 0;
		if (sceKernelGetModuleInfoByAddr((void*)&Threads, &Module) >= 0)
		{
			nText = (unsigned)Module.segments[0].vaddr;
			nEnd = nText + Module.segments[0].memsz;
		}
		Add(s, "time %.1f beat %u text 0x%08x-0x%08x\n", sceKernelGetProcessTimeWide() / 1e6, g_nNolf2Beat, nText, nEnd);
		for (unsigned i = 0; i < std::min<unsigned>(g_nThreads, MAX_THREADS); ++i)
		{
			SceKernelThreadInfo t;
			memset(&t, 0, sizeof(t));
			t.size = sizeof(t);
			if (sceKernelGetThreadInfo(g_aThreads[i], &t) < 0)
				continue;
			Add(s, "thread 0x%08x \"%s\" status %u priority %d wait %u on 0x%08x", (unsigned)g_aThreads[i], t.name, (unsigned)t.status,
				t.currentPriority, (unsigned)t.waitType, (unsigned)t.waitId);
			What(s, t.waitId);
			s += "\n";
			const unsigned* p = (const unsigned*)t.stack;
			int nLine = 0;
			for (int n = t.stackSize / 4, j = 0; p && j < n; ++j)
				if (p[j] >= nText && p[j] < nEnd)
					Add(s, "%s%x:%x", nLine++ ? " " : "", (unsigned)(n - j) * 4, p[j]);
			if (nLine)
				s += "\n";
		}
		return s;
	}

	bool Send(int n, const char* p, unsigned nBytes)
	{
		while (nBytes)
		{
			const int k = sceNetSend(n, p, std::min(nBytes, 16384u), 0);
			if (k <= 0)
				return false;
			p += k;
			nBytes -= k;
		}
		return true;
	}

	int Server(SceSize, void*)
	{
		static char s_aNet[128 * 1024];
		sceSysmoduleLoadModule(SCE_SYSMODULE_NET);
		SceNetInitParam Init = { s_aNet, sizeof(s_aNet), 0 };
		sceNetInit(&Init);
		const int nListen = sceNetSocket("nolf2", SCE_NET_AF_INET, SCE_NET_SOCK_STREAM, 0);
		SceNetSockaddrIn a;
		memset(&a, 0, sizeof(a));
		a.sin_len = sizeof(a);
		a.sin_family = SCE_NET_AF_INET;
		a.sin_port = sceNetHtons(PORT);
		sceNetBind(nListen, (SceNetSockaddr*)&a, sizeof(a));
		sceNetListen(nListen, 1);
		unsigned nSent = 0;
		for (;;)
		{
			SceNetSockaddrIn From;
			unsigned nFrom = sizeof(From);
			const int n = sceNetAccept(nListen, (SceNetSockaddr*)&From, &nFrom);
			if (n < 0)
			{
				sceKernelDelayThread(1000000);
				continue;
			}
			char c;
			while (sceNetRecv(n, &c, 1, 0) == 1)
			{
				std::string s;
				if (c == 't')
					s = Threads();
				else
				{
					const unsigned nEnd = g_nLog;
					if (nEnd - nSent > LOG)
						nSent = nEnd - LOG;
					for (; nSent != nEnd; ++nSent)
						s += g_aLog[nSent % LOG];
				}
				const unsigned nBytes = (unsigned)s.size();
				if (!Send(n, (const char*)&nBytes, 4) || !Send(n, s.data(), nBytes))
					break;
			}
			sceNetSocketClose(n);
		}
		return 0;
	}
}

extern "C"
{
	SceUID __real_sceKernelCreateThread(const char*, SceKernelThreadEntry, int, SceSize, SceUInt, int, const SceKernelThreadOptParam*);

	SceUID __wrap_sceKernelCreateThread(const char* pName, SceKernelThreadEntry pfn, int nPriority, SceSize nStack, SceUInt nAttr, int nMask, const SceKernelThreadOptParam* pOpt)
	{
		const SceUID n = __real_sceKernelCreateThread(pName, pfn, nPriority, nStack, nAttr, nMask, pOpt);
		if (n >= 0)
			g_aThreads[__sync_fetch_and_add(&g_nThreads, 1) % MAX_THREADS] = n;
		return n;
	}

	// From nolf2_log, with its lock held
	void nolf2_remote_log(const char* p, size_t n)
	{
		if (!g_nLog)
		{
			g_aThreads[g_nThreads++] = sceKernelGetThreadId();	// the main thread
			const SceUID t = sceKernelCreateThread("nolf2_remote", Server, 0x40, 0x10000, 0, 0, NULL);
			if (t >= 0)
				sceKernelStartThread(t, 0, NULL);
		}
		for (size_t i = 0; i < n; ++i)
			g_aLog[(g_nLog + i) % LOG] = p[i];
		g_nLog += n;
	}
}
