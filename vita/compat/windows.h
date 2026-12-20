/*
 * windows.h for the Vita build: the Win32 types the 2002 code names, and the
 * handful of Win32 calls that survive in portable code (timing, debug output,
 * critical sections, ...). The calls are implemented in vita/platform/win32.c
 * on the Vita kernel; anything with real platform behaviour (window, input,
 * sound, rendering) is replaced in the engine's sys/ layer instead, never
 * emulated here.
 *
 * Grow it as the census (tools/census.py) asks, one type at a time. Sizes are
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

#define ERROR_SUCCESS        0L
#define ERROR_FILE_NOT_FOUND 2L
#define ERROR_MORE_DATA      234L

/* Settings files (launcher.ini, src/modern/settings/settings_ini.h):
 * vita/platform/win32_profile.c, a real .ini reader and writer. */
DWORD WINAPI GetPrivateProfileStringA(LPCSTR section, LPCSTR key, LPCSTR def, LPSTR out, DWORD size, LPCSTR file);
BOOL  WINAPI WritePrivateProfileStringA(LPCSTR section, LPCSTR key, LPCSTR value, LPCSTR file);
#define GetPrivateProfileString   GetPrivateProfileStringA
#define WritePrivateProfileString WritePrivateProfileStringA
/* The running program's path, in Win32 form (backslashes): the game's data
 * directory on ux0: plus the executable name of the PC build. */
DWORD WINAPI GetModuleFileNameA(HMODULE module, LPSTR out, DWORD size);
#define GetModuleFileName GetModuleFileNameA

/* Virtual-key codes (WM_KEYDOWN, the game's menus and controls): Win32's
 * documented values. The Vita input layer reports pad buttons with them. */
#define VK_LBUTTON    0x01
#define VK_RBUTTON    0x02
#define VK_CANCEL     0x03
#define VK_MBUTTON    0x04
#define VK_BACK       0x08
#define VK_TAB        0x09
#define VK_CLEAR      0x0C
#define VK_RETURN     0x0D
#define VK_SHIFT      0x10
#define VK_CONTROL    0x11
#define VK_MENU       0x12
#define VK_PAUSE      0x13
#define VK_CAPITAL    0x14
#define VK_ESCAPE     0x1B
#define VK_SPACE      0x20
#define VK_PRIOR      0x21
#define VK_NEXT       0x22
#define VK_END        0x23
#define VK_HOME       0x24
#define VK_LEFT       0x25
#define VK_UP         0x26
#define VK_RIGHT      0x27
#define VK_DOWN       0x28
#define VK_SELECT     0x29
#define VK_PRINT      0x2A
#define VK_EXECUTE    0x2B
#define VK_SNAPSHOT   0x2C
#define VK_INSERT     0x2D
#define VK_DELETE     0x2E
#define VK_HELP       0x2F
#define VK_LWIN       0x5B
#define VK_RWIN       0x5C
#define VK_APPS       0x5D
#define VK_NUMPAD0    0x60
#define VK_NUMPAD1    0x61
#define VK_NUMPAD2    0x62
#define VK_NUMPAD3    0x63
#define VK_NUMPAD4    0x64
#define VK_NUMPAD5    0x65
#define VK_NUMPAD6    0x66
#define VK_NUMPAD7    0x67
#define VK_NUMPAD8    0x68
#define VK_NUMPAD9    0x69
#define VK_MULTIPLY   0x6A
#define VK_ADD        0x6B
#define VK_SEPARATOR  0x6C
#define VK_SUBTRACT   0x6D
#define VK_DECIMAL    0x6E
#define VK_DIVIDE     0x6F
#define VK_F1         0x70
#define VK_F2         0x71
#define VK_F3         0x72
#define VK_F4         0x73
#define VK_F5         0x74
#define VK_F6         0x75
#define VK_F7         0x76
#define VK_F8         0x77
#define VK_F9         0x78
#define VK_F10        0x79
#define VK_F11        0x7A
#define VK_F12        0x7B
#define VK_NUMLOCK    0x90
#define VK_SCROLL     0x91
#define VK_LSHIFT     0xA0
#define VK_RSHIFT     0xA1
#define VK_LCONTROL   0xA2
#define VK_RCONTROL   0xA3
#define VK_LMENU      0xA4
#define VK_RMENU      0xA5

#define ZeroMemory(p, n)    memset((p), 0, (n))
#define CopyMemory(d, s, n) memcpy((d), (s), (n))
#define FillMemory(p, n, v) memset((p), (v), (n))
#define MoveMemory(d, s, n) memmove((d), (s), (n))

#ifdef __cplusplus
}
#endif

#endif /* NOLF2_VITA_WINDOWS_H */
