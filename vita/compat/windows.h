/*
 * windows.h for the Vita build: the Win32 types the 2002 code names, and the
 * handful of Win32 calls that survive in portable code (timing, debug output,
 * critical sections, ...). The calls are implemented in vita/platform/win32.c
 * on the Vita kernel; anything with real platform behaviour (window, input,
 * sound, rendering) is replaced in the engine's sys/ layer instead, never
 * emulated here.
 *
 * Grow it as the census (tools/census.sh) asks, one type at a time. Sizes are
 * the Win32 ones: the target is 32-bit like x86, so `long` is 4 bytes and
 * struct layouts match the original binaries.
 */
#ifndef NOLF2_VITA_WINDOWS_H
#define NOLF2_VITA_WINDOWS_H
#define _WINDOWS_  /* Microsoft's guard: code tests it to know RECT etc. exist */

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef int             BOOL;
typedef unsigned char   BYTE;
typedef unsigned short  WORD;
typedef unsigned long   DWORD;
typedef unsigned int    UINT;
typedef long            LONG;
typedef unsigned long   ULONG;
typedef short           SHORT;
typedef unsigned short  USHORT;
typedef char            CHAR;
typedef unsigned char   UCHAR;
typedef int             INT;
typedef float           FLOAT;
typedef void            VOID;
typedef long            HRESULT;
typedef uintptr_t       WPARAM;
typedef intptr_t        LPARAM;
typedef intptr_t        LRESULT;
typedef intptr_t        INT_PTR;
typedef uintptr_t       UINT_PTR;
typedef long long       LONGLONG;
typedef unsigned long long ULONGLONG;
typedef unsigned short  WCHAR;

typedef char           *LPSTR,  *PSTR;
typedef const char     *LPCSTR, *PCSTR;
typedef char           *LPTSTR;
typedef const char     *LPCTSTR;
typedef void           *LPVOID, *PVOID;
typedef const void     *LPCVOID;
typedef BYTE           *LPBYTE, *PBYTE;
typedef DWORD          *LPDWORD, *PDWORD;
typedef WORD           *LPWORD;
typedef LONG           *LPLONG;
typedef BOOL           *LPBOOL;
typedef int            *LPINT;
typedef char            TCHAR;

typedef void           *HANDLE;
#define DECLARE_HANDLE(n) typedef struct n##__ { int unused; } *n
DECLARE_HANDLE(HWND);
DECLARE_HANDLE(HINSTANCE);
DECLARE_HANDLE(HDC);
DECLARE_HANDLE(HICON);
DECLARE_HANDLE(HMENU);
DECLARE_HANDLE(HBITMAP);
DECLARE_HANDLE(HFONT);
DECLARE_HANDLE(HBRUSH);
DECLARE_HANDLE(HPEN);
DECLARE_HANDLE(HKEY);
DECLARE_HANDLE(HCURSOR);
DECLARE_HANDLE(HPALETTE);
DECLARE_HANDLE(HGDIOBJ_);
typedef HINSTANCE HMODULE;
typedef void     *HGDIOBJ;
typedef void     *HGLOBAL;

#define WINAPI
#define APIENTRY
#define CALLBACK
#define PASCAL
#define FAR
#define NEAR
#define far
#define near
#define CONST const
#define IN
#define OUT
#define OPTIONAL

#ifndef TRUE
#define TRUE  1
#endif
#ifndef FALSE
#define FALSE 0
#endif
#define INVALID_HANDLE_VALUE ((HANDLE)(intptr_t)-1)

#define S_OK        ((HRESULT)0)
#define S_FALSE     ((HRESULT)1)
#define E_FAIL      ((HRESULT)0x80004005L)
#define SUCCEEDED(hr) (((HRESULT)(hr)) >= 0)
#define FAILED(hr)    (((HRESULT)(hr)) < 0)

#define LOWORD(l) ((WORD)((DWORD)(l) & 0xffff))
#define HIWORD(l) ((WORD)(((DWORD)(l) >> 16) & 0xffff))
#define LOBYTE(w) ((BYTE)((w) & 0xff))
#define HIBYTE(w) ((BYTE)(((WORD)(w) >> 8) & 0xff))
#define MAKELONG(a, b) ((LONG)(((WORD)(a)) | ((DWORD)((WORD)(b))) << 16))
#define MAKEWORD(a, b) ((WORD)(((BYTE)(a)) | ((WORD)((BYTE)(b))) << 8))

#ifndef __cplusplus
#ifndef min
#define min(a, b) (((a) < (b)) ? (a) : (b))
#endif
#ifndef max
#define max(a, b) (((a) > (b)) ? (a) : (b))
#endif
#endif

typedef struct tagPOINT { LONG x, y; } POINT, *LPPOINT, *PPOINT;
typedef struct tagSIZE  { LONG cx, cy; } SIZE, *LPSIZE;
typedef struct tagRECT  { LONG left, top, right, bottom; } RECT, *LPRECT, *PRECT;
typedef const RECT *LPCRECT;

typedef union _LARGE_INTEGER {
	struct { DWORD LowPart; LONG HighPart; } u;
	struct { DWORD LowPart; LONG HighPart; };
	LONGLONG QuadPart;
} LARGE_INTEGER, *PLARGE_INTEGER;

typedef struct _GUID { DWORD Data1; WORD Data2, Data3; BYTE Data4[8]; } GUID;
typedef GUID IID;
typedef GUID CLSID;
#define REFGUID const GUID &
#define REFIID  const IID &

typedef struct _SYSTEMTIME {
	WORD wYear, wMonth, wDayOfWeek, wDay, wHour, wMinute, wSecond, wMilliseconds;
} SYSTEMTIME, *LPSYSTEMTIME;

typedef struct _CRITICAL_SECTION { void *impl; } CRITICAL_SECTION, *LPCRITICAL_SECTION;

/* Implemented in vita/platform/win32.c. */
DWORD WINAPI GetTickCount(void);
DWORD WINAPI timeGetTime(void);
BOOL  WINAPI QueryPerformanceCounter(LARGE_INTEGER *count);
BOOL  WINAPI QueryPerformanceFrequency(LARGE_INTEGER *freq);
void  WINAPI Sleep(DWORD ms);
void  WINAPI OutputDebugStringA(LPCSTR text);
#define OutputDebugString OutputDebugStringA
void  WINAPI GetLocalTime(LPSYSTEMTIME st);
void  WINAPI InitializeCriticalSection(LPCRITICAL_SECTION cs);
void  WINAPI DeleteCriticalSection(LPCRITICAL_SECTION cs);
void  WINAPI EnterCriticalSection(LPCRITICAL_SECTION cs);
void  WINAPI LeaveCriticalSection(LPCRITICAL_SECTION cs);
DWORD WINAPI GetCurrentThreadId(void);
DWORD WINAPI GetLastError(void);
int   WINAPI MessageBoxA(HWND hwnd, LPCSTR text, LPCSTR caption, UINT type);
#define MessageBox MessageBoxA
#define MB_OK 0x0
#define MB_OKCANCEL 0x1
#define MB_YESNO 0x4
#define MB_ICONERROR 0x10
#define MB_ICONSTOP 0x10
#define MB_ICONEXCLAMATION 0x30
#define MB_ICONINFORMATION 0x40
#define MB_TASKMODAL 0x2000
#define IDOK 1
#define IDCANCEL 2
#define IDYES 6
#define IDNO 7

#define ZeroMemory(p, n)    memset((p), 0, (n))
#define CopyMemory(d, s, n) memcpy((d), (s), (n))
#define FillMemory(p, n, v) memset((p), (v), (n))
#define MoveMemory(d, s, n) memmove((d), (s), (n))

#ifdef __cplusplus
}
#endif

#endif /* NOLF2_VITA_WINDOWS_H */
