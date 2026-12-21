// kernel32 and winmm time functions on the Vita's process clock.
//
// The Vita counts microseconds since the process started
// (sceKernelGetProcessTimeWide), so the performance counter runs at 1 MHz
// and the millisecond clocks are that count divided by 1000. On Windows
// timeGetTime and GetTickCount count from boot; the engine only takes
// differences of them (timemgr.cpp subtracts its start time), so counting
// from the process start changes no result and keeps the 32-bit
// millisecond count from wrapping for 49.7 days of play.

#include <windows.h>

#include <psp2/kernel/processmgr.h>
#include <psp2/kernel/threadmgr.h>
#include <psp2/rtc.h>

static inline SceUInt64 VitaMicroseconds()
{
	return sceKernelGetProcessTimeWide();
}

DWORD WINAPI GetTickCount(void)
{
	return (DWORD)(VitaMicroseconds() / 1000);
}

DWORD WINAPI timeGetTime(void)
{
	return (DWORD)(VitaMicroseconds() / 1000);
}

BOOL WINAPI QueryPerformanceCounter(LARGE_INTEGER* count)
{
	count->QuadPart = (LONGLONG)VitaMicroseconds();
	return TRUE;
}

BOOL WINAPI QueryPerformanceFrequency(LARGE_INTEGER* freq)
{
	freq->QuadPart = 1000000;
	return TRUE;
}

void WINAPI Sleep(DWORD ms)
{
	// Sleep(0) gives up the rest of the time slice, as on Windows
	if (ms == 0)
		sceKernelDelayThread(0);
	else
		sceKernelDelayThread((SceUInt)ms * 1000);
}

void WINAPI GetLocalTime(LPSYSTEMTIME st)
{
	SceDateTime t;
	sceRtcGetCurrentClockLocalTime(&t);
	st->wYear = (WORD)t.year;
	st->wMonth = (WORD)t.month;
	st->wDayOfWeek = (WORD)sceRtcGetDayOfWeek(t.year, t.month, t.day);
	st->wDay = (WORD)t.day;
	st->wHour = (WORD)t.hour;
	st->wMinute = (WORD)t.minute;
	st->wSecond = (WORD)t.second;
	st->wMilliseconds = (WORD)(t.microsecond / 1000);
}

DWORD WINAPI GetCurrentThreadId(void)
{
	return (DWORD)sceKernelGetThreadId();
}
