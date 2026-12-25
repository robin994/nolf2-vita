// The eboot's memory sizes, which the C runtime reads at start-up. They live
// in the executable itself, not in a library or a module: crt0 and newlib
// refer to them weakly, and a weak reference pulls nothing out of an archive.
//
// Sized explicitly, never left to the defaults (docs/PORT_PLAN.md, Memoria).
// The values are F2's first guesses with ATTRIBUTE2=12 in param.sfo (the
// extended memory mode), to be measured on hardware (risk R4); F3 takes
// vitaGL's pools out of what the heap leaves.

#include <stdio.h>
#include <string.h>

// newlib's heap: everything the engine and the game allocate.
int _newlib_heap_size_user = 256 * 1024 * 1024;

// The main thread runs the engine (WinMain): LithTech's loaders keep large
// buffers on the stack.
unsigned int sceUserMainThreadStackSize = 4 * 1024 * 1024;

// The heap refusing to grow, in log.txt: how much was asked, how much there is,
// and by whom (addr2line on the program's ELF). The engine's
// own answer to it is a bare "Out of memory", or a file it says is not valid.
#include <psp2/kernel/threadmgr.h>
#include <reent.h>
#include <stddef.h>

void nolf2_log(const char* fmt, ...);
void* __real__sbrk_r(struct _reent* r, ptrdiff_t n);
int main(int, char**);

// The return addresses on this thread's stack, the innermost first, some of
// them stale: for a failure whose message does not say where it comes from
void nolf2_log_callers(const char* pWhat)
{
	SceKernelThreadInfo t;
	memset(&t, 0, sizeof(t));
	t.size = sizeof(t);
	sceKernelGetThreadInfo(sceKernelGetThreadId(), &t);
	const unsigned* a = (const unsigned*)__builtin_frame_address(0);
	const unsigned* pEnd = (const unsigned*)((char*)t.stack + t.stackSize);
	const unsigned nText = (unsigned)&main & ~0xffffffu;
	char sz[256];
	int nLen = 0;
	for (int i = 0; a < pEnd && i < 2000 && nLen < 230; ++a, ++i)
		if (*a - nText < 0x900000 && (*a & 1))
			nLen += snprintf(sz + nLen, sizeof(sz) - nLen, " %x", *a);
	nolf2_log("%s: thread %s, called from%s", pWhat, t.name, nLen ? sz : " unknown");
}

void* __wrap__sbrk_r(struct _reent* r, ptrdiff_t n)
{
	static char* s_pFirst;
	static int s_nLogged;
	void* p = __real__sbrk_r(r, n);
	if (p != (void*)-1)
	{
		if (!s_pFirst)
			s_pFirst = (char*)p;
		return p;
	}
	if (s_nLogged >= 20)
		return p;
	++s_nLogged;
	const int nErrno = r->_errno;
	void* pNow = __real__sbrk_r(r, 0);
	nolf2_log("heap: refused %d bytes, %d KB of %d taken, errno %d", (int)n,
		pNow == (void*)-1 ? -1 : (int)(((char*)pNow - s_pFirst) >> 10), _newlib_heap_size_user >> 10, nErrno);
	nolf2_log_callers("heap");
	r->_errno = nErrno;
	return p;
}
