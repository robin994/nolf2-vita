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
#include <stddef.h>
#include <stdarg.h>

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
typedef intptr_t        LONG_PTR;
typedef uintptr_t       ULONG_PTR;
typedef uintptr_t       DWORD_PTR;
typedef size_t          SIZE_T;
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
#define WINAPIV
typedef INT_PTR (WINAPI *FARPROC)();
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

#define ERROR_SUCCESS           0L
#define ERROR_FILE_NOT_FOUND    2L
#define ERROR_PATH_NOT_FOUND    3L
#define ERROR_ACCESS_DENIED     5L
#define ERROR_INVALID_HANDLE    6L
#define ERROR_NOT_ENOUGH_MEMORY 8L
#define ERROR_WRITE_FAULT       29L
#define ERROR_FILE_EXISTS       80L
#define ERROR_INVALID_PARAMETER 87L
#define ERROR_INSUFFICIENT_BUFFER 122L
#define ERROR_NOT_SUPPORTED     50L
#define ERROR_MOD_NOT_FOUND     126L
#define ERROR_PROC_NOT_FOUND    127L
#define ERROR_ALREADY_EXISTS    183L
#define ERROR_MORE_DATA         234L
#define ERROR_RESOURCE_DATA_NOT_FOUND 1812L
#define ERROR_RESOURCE_TYPE_NOT_FOUND 1813L
#define ERROR_RESOURCE_NAME_NOT_FOUND 1814L
void  WINAPI SetLastError(DWORD error);

/* The local heap (FormatMessage's FORMAT_MESSAGE_ALLOCATE_BUFFER): malloc. */
typedef void *HLOCAL;
#define LMEM_FIXED    0x0000
#define LMEM_ZEROINIT 0x0040
HLOCAL WINAPI LocalAlloc(UINT flags, SIZE_T size);
HLOCAL WINAPI LocalFree(HLOCAL mem);

/* Modules (bindmgr.cpp, ClientFXDB.cpp, the sound and music drivers):
 * vita/platform/win32/win32_module.cpp. The game's DLLs (CShell, Object,
 * ClientFx) are linked into the eboot, each apart with its own exports
 * (tools/link_module.py): LoadLibrary finds them by name and GetProcAddress
 * gives their exports. Any other DLL file (CRes.dll, SRes.dll: resources
 * only) is read as data for its resources; nothing in it is run. A driver
 * DLL the Vita has none of (DirectSound, DirectMusic, Bink) is not found,
 * as on a PC without it. */
HMODULE WINAPI LoadLibraryA(LPCSTR name);
HMODULE WINAPI GetModuleHandleA(LPCSTR name);
FARPROC WINAPI GetProcAddress(HMODULE module, LPCSTR name);
BOOL    WINAPI FreeLibrary(HMODULE module);
#define LoadLibrary     LoadLibraryA
#define GetModuleHandle GetModuleHandleA

/* File handles (streamsim.cpp's ILTStream on a file): on a file descriptor,
 * through the platform's path translation; CloseHandle closes them. */
#define GENERIC_READ     0x80000000UL
#define GENERIC_WRITE    0x40000000UL
#define FILE_SHARE_READ  0x00000001
#define FILE_SHARE_WRITE 0x00000002
#define CREATE_NEW        1
#define CREATE_ALWAYS     2
#define OPEN_EXISTING     3
#define OPEN_ALWAYS       4
#define TRUNCATE_EXISTING 5
#define FILE_ATTRIBUTE_NORMAL 0x00000080
#define FILE_BEGIN   0
#define FILE_CURRENT 1
#define FILE_END     2
#define INVALID_FILE_SIZE ((DWORD)0xFFFFFFFF)
HANDLE WINAPI CreateFileA(LPCSTR path, DWORD access, DWORD share, struct _SECURITY_ATTRIBUTES *sa, DWORD disposition, DWORD flags, HANDLE templ);
BOOL   WINAPI ReadFile(HANDLE file, LPVOID buffer, DWORD size, LPDWORD read, LPVOID overlapped);
BOOL   WINAPI WriteFile(HANDLE file, LPCVOID buffer, DWORD size, LPDWORD written, LPVOID overlapped);
DWORD  WINAPI SetFilePointer(HANDLE file, LONG distance, LONG *distance_high, DWORD method);
DWORD  WINAPI GetFileSize(HANDLE file, LPDWORD size_high);
#define CreateFile CreateFileA

/* Languages (FormatMessage's language argument; the layer has one). */
#define LANG_NEUTRAL    0x00
#define SUBLANG_DEFAULT 0x01
#define MAKELANGID(p, s) ((((WORD)(s)) << 10) | (WORD)(p))

/* COM (the engine initializes it for DirectX): nothing to start. */
HRESULT WINAPI CoInitialize(LPVOID reserved);
void    WINAPI CoUninitialize(void);

/* The screen and the window's show state: the Vita's screen, 960x544,
 * always shown (vita/platform/win32/win32_window.cpp). */
#define SW_HIDE     0
#define SW_SHOWNORMAL 1
#define SW_SHOW     5
#define SW_MINIMIZE 6
#define SW_RESTORE  9
BOOL WINAPI ShowWindow(HWND hwnd, int cmd);
void WINAPI PostQuitMessage(int code);
#define SM_CXSCREEN 0
#define SM_CYSCREEN 1
int  WINAPI GetSystemMetrics(int index);
#define ENUM_CURRENT_SETTINGS  ((DWORD)-1)
#define ENUM_REGISTRY_SETTINGS ((DWORD)-2)
typedef struct _devicemodeA {
	WORD  dmSize;
	DWORD dmFields;
	DWORD dmBitsPerPel;
	DWORD dmPelsWidth;
	DWORD dmPelsHeight;
	DWORD dmDisplayFrequency;
} DEVMODEA, DEVMODE, *LPDEVMODE;
BOOL WINAPI EnumDisplaySettingsA(LPCSTR device, DWORD mode, DEVMODEA *dm);
#define EnumDisplaySettings EnumDisplaySettingsA

/* The keyboard state and a key's character (the console's command line):
 * the state the input layer keeps, the US layout. */
BOOL WINAPI GetKeyboardState(BYTE *state);
int  WINAPI ToAscii(UINT vk, UINT scan, const BYTE *state, LPWORD out, UINT flags);

/* The temporary folder (the engine copies files out of the .rez to it):
 * temp\ in the game's data folder. */
DWORD WINAPI GetTempPathA(DWORD size, LPSTR out);
UINT  WINAPI GetTempFileNameA(LPCSTR dir, LPCSTR prefix, UINT unique, LPSTR out);
#define GetTempPath     GetTempPathA
#define GetTempFileName GetTempFileNameA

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

/* Key state (the benchmark's Esc check, the game's VK polling): implemented
 * in the platform input layer, which maps the pad to these VK codes. Bit 15
 * set = down, as in Win32. Without that mapping they would read 0 (never
 * pressed). */
SHORT WINAPI GetAsyncKeyState(int vk);
SHORT WINAPI GetKeyState(int vk);

/* String helpers of kernel32/user32: vita/platform/win32.c (wsprintf takes
 * a subset of printf's format, so vsprintf implements it exactly). */
int   WINAPIV wsprintfA(LPSTR out, LPCSTR fmt, ...);
#define wsprintf wsprintfA
LPSTR WINAPI lstrcpyA(LPSTR dst, LPCSTR src);
LPSTR WINAPI lstrcpynA(LPSTR dst, LPCSTR src, int n);
LPSTR WINAPI lstrcatA(LPSTR dst, LPCSTR src);
int   WINAPI lstrlenA(LPCSTR s);
int   WINAPI lstrcmpA(LPCSTR a, LPCSTR b);
int   WINAPI lstrcmpiA(LPCSTR a, LPCSTR b);
#define lstrcpy  lstrcpyA
#define lstrcpyn lstrcpynA
#define lstrcat  lstrcatA
#define lstrlen  lstrlenA
#define lstrcmp  lstrcmpA
#define lstrcmpi lstrcmpiA

/* Resource ids as names (the cursor resource): the value is the id. */
#define MAKEINTRESOURCEA(i) ((LPSTR)(ULONG_PTR)(WORD)(i))
#define MAKEINTRESOURCE MAKEINTRESOURCEA
#define IS_INTRESOURCE(p) ((((ULONG_PTR)(p)) >> 16) == 0)
#define RT_CURSOR       MAKEINTRESOURCE(1)
#define RT_STRING       MAKEINTRESOURCE(6)
#define RT_GROUP_CURSOR MAKEINTRESOURCE(12)
#define RT_RCDATA       MAKEINTRESOURCE(10)
#define RT_MESSAGETABLE MAKEINTRESOURCE(11)

/* Kernel objects: events and threads (the game's loading screen runs a
 * thread and talks to it with manual-reset events). vita/platform/win32_sync.c
 * implements them on sceKernel event flags and threads, with Win32's
 * semantics: manual and auto reset, a thread handle is signalled when the
 * thread ends, CloseHandle releases either. */
typedef struct _SECURITY_ATTRIBUTES {
	DWORD  nLength;
	LPVOID lpSecurityDescriptor;
	BOOL   bInheritHandle;
} SECURITY_ATTRIBUTES, *LPSECURITY_ATTRIBUTES;
typedef DWORD (WINAPI *LPTHREAD_START_ROUTINE)(LPVOID param);
#ifndef INFINITE
#define INFINITE 0xFFFFFFFF
#endif
#define WAIT_OBJECT_0  0x00000000L
#define WAIT_ABANDONED 0x00000080L
#define WAIT_TIMEOUT   0x00000102L
#define WAIT_FAILED    0xFFFFFFFFL
HANDLE WINAPI CreateEventA(LPSECURITY_ATTRIBUTES sa, BOOL manual_reset, BOOL initial_state, LPCSTR name);
#define CreateEvent CreateEventA
BOOL   WINAPI SetEvent(HANDLE event);
BOOL   WINAPI ResetEvent(HANDLE event);
DWORD  WINAPI WaitForSingleObject(HANDLE object, DWORD timeout_ms);
DWORD  WINAPI WaitForMultipleObjects(DWORD count, const HANDLE *objects, BOOL wait_all, DWORD timeout_ms);
BOOL   WINAPI PulseEvent(HANDLE event);
HANDLE WINAPI CreateThread(LPSECURITY_ATTRIBUTES sa, SIZE_T stack, LPTHREAD_START_ROUTINE start, LPVOID param, DWORD flags, LPDWORD thread_id);
BOOL   WINAPI CloseHandle(HANDLE object);
/* Never: the sound driver would, for a thread that does not end in a second */
static inline BOOL TerminateThread(HANDLE thread, DWORD code) { (void)thread; (void)code; return FALSE; }
/* GDI's object release. The loading screen calls it on its two events (a
 * Win32 bug: GDI refuses them and they stay open); the Vita does the same,
 * nothing, and returns FALSE. */
BOOL   WINAPI DeleteObject(HANDLE object);

/* One window and its messages. The client takes its input through its
 * window procedure (CGameClientShell's HandleWindowMessage, installed with
 * SetWindowLong and chained with CallWindowProc): the Vita platform layer
 * keeps a single window that has a procedure, and delivers the pad, touch
 * and on-screen keyboard to it as these messages, so the menus, the chat
 * line and the console work as on the PC. vita/platform/win32_window.c. */
#define WM_CREATE        0x0001
#define WM_DESTROY       0x0002
#define WM_MOVE          0x0003
#define WM_SIZE          0x0005
#define WM_ACTIVATE      0x0006
#define WM_SETFOCUS      0x0007
#define WM_KILLFOCUS     0x0008
#define WM_SETREDRAW     0x000B
#define WM_PAINT         0x000F
#define WM_CLOSE         0x0010
#define WM_QUIT          0x0012
#define WM_ERASEBKGND    0x0014
#define WM_ACTIVATEAPP   0x001C
#define WM_SETCURSOR     0x0020
#define WM_NCACTIVATE    0x0086
#define WM_KEYDOWN       0x0100
#define WM_KEYUP         0x0101
#define WM_CHAR          0x0102
#define WM_DEADCHAR      0x0103
#define WM_SYSKEYDOWN    0x0104
#define WM_SYSKEYUP      0x0105
#define WM_SYSCHAR       0x0106
#define WM_COMMAND       0x0111
#define WM_SYSCOMMAND    0x0112
#define WM_TIMER         0x0113
#define WM_MOUSEMOVE     0x0200
#define WM_LBUTTONDOWN   0x0201
#define WM_LBUTTONUP     0x0202
#define WM_LBUTTONDBLCLK 0x0203
#define WM_RBUTTONDOWN   0x0204
#define WM_RBUTTONUP     0x0205
#define WM_RBUTTONDBLCLK 0x0206
#define WM_MOUSEWHEEL    0x020A
#define WM_USER          0x0400
#define MK_LBUTTON 0x0001
#define MK_RBUTTON 0x0002
#define MK_SHIFT   0x0004
#define MK_CONTROL 0x0008
#define GWL_WNDPROC  (-4)
#define GWL_USERDATA (-21)
#define PM_NOREMOVE 0x0000
#define PM_REMOVE   0x0001
typedef LRESULT (CALLBACK *WNDPROC)(HWND hwnd, UINT msg, WPARAM wparam, LPARAM lparam);
typedef struct tagMSG {
	HWND   hwnd;
	UINT   message;
	WPARAM wParam;
	LPARAM lParam;
	DWORD  time;
	POINT  pt;
} MSG, *LPMSG, *PMSG;
/* As in the Windows SDK: without STRICT (the game does not define it) the
 * previous procedure is a FARPROC. */
#ifdef STRICT
LRESULT WINAPI CallWindowProcA(WNDPROC proc, HWND hwnd, UINT msg, WPARAM wparam, LPARAM lparam);
#else
LRESULT WINAPI CallWindowProcA(FARPROC proc, HWND hwnd, UINT msg, WPARAM wparam, LPARAM lparam);
#endif
LRESULT WINAPI DefWindowProcA(HWND hwnd, UINT msg, WPARAM wparam, LPARAM lparam);
LONG    WINAPI SetWindowLongA(HWND hwnd, int index, LONG value);
LONG    WINAPI GetWindowLongA(HWND hwnd, int index);
BOOL    WINAPI PostMessageA(HWND hwnd, UINT msg, WPARAM wparam, LPARAM lparam);
LRESULT WINAPI SendMessageA(HWND hwnd, UINT msg, WPARAM wparam, LPARAM lparam);
BOOL    WINAPI PeekMessageA(LPMSG msg, HWND hwnd, UINT first, UINT last, UINT remove);
BOOL    WINAPI GetCursorPos(LPPOINT pt);
BOOL    WINAPI SetCursorPos(int x, int y);
BOOL    WINAPI ClipCursor(const RECT *rect);
int     WINAPI ShowCursor(BOOL show);
HCURSOR WINAPI SetCursor(HCURSOR cursor);
BOOL    WINAPI GetWindowRect(HWND hwnd, LPRECT rect);
BOOL    WINAPI GetClientRect(HWND hwnd, LPRECT rect);
HWND    WINAPI SetFocus(HWND hwnd);
HWND    WINAPI GetFocus(void);
/* The window is the screen, always 960x544: the renderer's placing and
 * restyling of it (common_init.cpp) has nothing to act on. */
#define GWL_STYLE (-16)
#define HWND_TOPMOST   ((HWND)-1)
#define HWND_NOTOPMOST ((HWND)-2)
#define SWP_NOSIZE       0x0001
#define SWP_NOMOVE       0x0002
#define SWP_FRAMECHANGED 0x0020
#define SWP_SHOWWINDOW   0x0040
static inline BOOL SetWindowPos(HWND, HWND, int, int, int, int, UINT) { return TRUE; }
static inline BOOL AdjustWindowRect(LPRECT, DWORD, BOOL) { return TRUE; }
/* No screen device context: callers test for NULL and use their default */
#define VREFRESH 116
static inline HDC GetDC(HWND) { return NULL; }
static inline int ReleaseDC(HWND, HDC) { return 0; }
static inline int GetDeviceCaps(HDC, int) { return 0; }
#define CallWindowProc CallWindowProcA
#define DefWindowProc  DefWindowProcA
#define SetWindowLong  SetWindowLongA
#define GetWindowLong  GetWindowLongA
#define PostMessage    PostMessageA
#define SendMessage    SendMessageA
#define PeekMessage    PeekMessageA

/* Strings of the game's resource DLL (CRes.dll: the localized text, by id).
 * The platform layer reads the string table out of the user's own CRes.dll
 * (the PE file's resource section, as data: nothing in it is run), so the
 * text is the PC game's, in its language. vita/platform/win32_resource.c. */
int   WINAPI LoadStringA(HINSTANCE module, UINT id, LPSTR out, int size);
#define LoadString LoadStringA
/* The same DLL's other resources (the credits' "TEXT"): found and read out of
 * its resource section in the same way; LockResource gives the bytes. */
DECLARE_HANDLE(HRSRC);
typedef HANDLE HGLOBAL;
HRSRC   WINAPI FindResourceA(HMODULE module, LPCSTR name, LPCSTR type);
HGLOBAL WINAPI LoadResource(HMODULE module, HRSRC res);
LPVOID  WINAPI LockResource(HGLOBAL res);
DWORD   WINAPI SizeofResource(HMODULE module, HRSRC res);
#define FindResource FindResourceA

/* A new GUID (ole32; the player profile's id): random, version 4, from the
 * Vita's random number generator. */
HRESULT WINAPI CoCreateGuid(GUID *guid);
/* FORMAT_MESSAGE_FROM_STRING with %1..%99 inserts (and %n!fmt!), the way the
 * game formats its localized strings: implemented as Win32 documents it (not
 * as printf, whose syntax differs). */
#define FORMAT_MESSAGE_ALLOCATE_BUFFER 0x00000100
#define FORMAT_MESSAGE_IGNORE_INSERTS  0x00000200
#define FORMAT_MESSAGE_FROM_STRING     0x00000400
#define FORMAT_MESSAGE_FROM_HMODULE    0x00000800
#define FORMAT_MESSAGE_FROM_SYSTEM     0x00001000
#define FORMAT_MESSAGE_ARGUMENT_ARRAY  0x00002000
DWORD WINAPI FormatMessageA(DWORD flags, LPCVOID source, DWORD id, DWORD lang, LPSTR out, DWORD size, va_list *args);
#define FormatMessage FormatMessageA

/* Files and directories (CWinUtil: the save slots are copied, emptied and
 * removed with these). vita/platform/win32_file.c, through the platform's
 * path translation (backslashes, case, the game's data directory). There is
 * no CD drive: GetDriveType answers DRIVE_NO_ROOT_DIR for drive letters. */
#define DRIVE_UNKNOWN     0
#define DRIVE_NO_ROOT_DIR 1
#define DRIVE_REMOVABLE   2
#define DRIVE_FIXED       3
#define DRIVE_REMOTE      4
#define DRIVE_CDROM       5
#define DRIVE_RAMDISK     6
UINT  WINAPI GetDriveTypeA(LPCSTR root);
#define GetDriveType GetDriveTypeA
#define SEM_FAILCRITICALERRORS 0x0001
#define SEM_NOGPFAULTERRORBOX  0x0002
#define SEM_NOOPENFILEERRORBOX 0x8000
UINT  WINAPI SetErrorMode(UINT mode);
BOOL  WINAPI CreateDirectoryA(LPCSTR path, LPSECURITY_ATTRIBUTES sa);
BOOL  WINAPI RemoveDirectoryA(LPCSTR path);
BOOL  WINAPI DeleteFileA(LPCSTR path);
BOOL  WINAPI CopyFileA(LPCSTR from, LPCSTR to, BOOL fail_if_exists);
BOOL  WINAPI MoveFileA(LPCSTR from, LPCSTR to);
#define CreateDirectory CreateDirectoryA
#define RemoveDirectory RemoveDirectoryA
#define DeleteFile      DeleteFileA
#define CopyFile        CopyFileA
#define MoveFile        MoveFileA
typedef int HFILE;
#define HFILE_ERROR     ((HFILE)-1)
#define OFS_MAXPATHNAME 128
typedef struct _OFSTRUCT {
	BYTE cBytes;
	BYTE fFixedDisk;
	WORD nErrCode;
	WORD Reserved1;
	WORD Reserved2;
	CHAR szPathName[OFS_MAXPATHNAME];
} OFSTRUCT, *LPOFSTRUCT, *POFSTRUCT;
#define OF_READ  0x0000
#define OF_EXIST 0x4000
HFILE WINAPI OpenFile(LPCSTR path, LPOFSTRUCT ofs, UINT style);
/* A debugger break: the Vita build has no debugger attached; the platform
 * logs it and goes on. */
void  WINAPI DebugBreak(void);
/* The one window's focus and title (CWinUtil::GetFocusWindow). */
HWND  WINAPI GetForegroundWindow(void);
/* The sound driver looks for the window by its class, then takes the one in front */
static inline HWND FindWindow(LPCSTR cls, LPCSTR title) { (void)cls; (void)title; return NULL; }
int   WINAPI GetWindowTextA(HWND hwnd, LPSTR out, int size);
#define GetWindowText GetWindowTextA

#define ZeroMemory(p, n)    memset((p), 0, (n))
#define CopyMemory(d, s, n) memcpy((d), (s), (n))
#define FillMemory(p, n, v) memset((p), (v), (n))
#define MoveMemory(d, s, n) memmove((d), (s), (n))

/* The main window's class and its creation (the engine's client.cpp): the
 * Vita's one window, full screen, 960x544 (vita/platform/win32). */
typedef struct tagWNDCLASSA {
	UINT      style;
	WNDPROC   lpfnWndProc;
	int       cbClsExtra;
	int       cbWndExtra;
	HINSTANCE hInstance;
	HICON     hIcon;
	HCURSOR   hCursor;
	HBRUSH    hbrBackground;
	LPCSTR    lpszMenuName;
	LPCSTR    lpszClassName;
} WNDCLASSA, WNDCLASS;
#define CS_VREDRAW 0x0001
#define CS_HREDRAW 0x0002
#define CS_DBLCLKS 0x0008
#define WS_OVERLAPPED  0x00000000L
#define WS_POPUP       0x80000000L
#define WS_VISIBLE     0x10000000L
#define WS_CAPTION     0x00C00000L
#define WS_SYSMENU     0x00080000L
#define WS_MINIMIZEBOX 0x00020000L
#define WS_MAXIMIZEBOX 0x00010000L
#define IDI_APPLICATION MAKEINTRESOURCE(32512)
#define IDC_ARROW       MAKEINTRESOURCE(32512)
#define BLACK_BRUSH 4
typedef WORD ATOM;
ATOM    WINAPI RegisterClassA(const WNDCLASSA *wc);
#define RegisterClass RegisterClassA
HWND    WINAPI CreateWindowExA(DWORD exstyle, LPCSTR cls, LPCSTR name, DWORD style, int x, int y,
	int w, int h, HWND parent, HMENU menu, HINSTANCE inst, LPVOID param);
#define CreateWindowA(cls, name, style, x, y, w, h, parent, menu, inst, param) \
	CreateWindowExA(0, cls, name, style, x, y, w, h, parent, menu, inst, param)
#define CreateWindow CreateWindowA
BOOL    WINAPI DestroyWindow(HWND hwnd);
HWND    WINAPI GetDesktopWindow(void);
HWND    WINAPI GetParent(HWND hwnd);
BOOL    WINAPI IsIconic(HWND hwnd);
HICON   WINAPI LoadIconA(HINSTANCE inst, LPCSTR name);
#define LoadIcon LoadIconA
HCURSOR WINAPI LoadCursorA(HINSTANCE inst, LPCSTR name);
#define IMAGE_BITMAP    0
#define IMAGE_ICON      1
#define IMAGE_CURSOR    2
#define LR_DEFAULTCOLOR 0x00000000
#define LR_LOADFROMFILE 0x00000010
HANDLE  WINAPI LoadImageA(HINSTANCE inst, LPCSTR name, UINT type, int cx, int cy, UINT flags);
#define LoadImage LoadImageA
#define LoadCursor LoadCursorA
HGDIOBJ WINAPI GetStockObject(int index);
BOOL    WINAPI TranslateMessage(const MSG *msg);
LRESULT WINAPI DispatchMessageA(const MSG *msg);
#define DispatchMessage DispatchMessageA

/* Painting: the renderer draws the window; WM_PAINT only validates it. */
typedef struct tagPAINTSTRUCT {
	HDC  hdc;
	BOOL fErase;
	RECT rcPaint;
	BOOL fRestore;
	BOOL fIncUpdate;
	BYTE rgbReserved[32];
} PAINTSTRUCT;
HDC  WINAPI BeginPaint(HWND hwnd, PAINTSTRUCT *ps);
BOOL WINAPI EndPaint(HWND hwnd, const PAINTSTRUCT *ps);

/* WM_SYSCOMMAND's commands (the window menu, the screen saver). */
#define SC_KEYMENU      0xF100
#define SC_CLOSE        0xF060
#define SC_SCREENSAVE   0xF140
#define SC_MONITORPOWER 0xF170

/* The process: its priority class (the engine's HighPriority console
 * variable). The Vita's game runs at its own priority: accepted, unchanged. */
#define NORMAL_PRIORITY_CLASS 0x00000020
#define HIGH_PRIORITY_CLASS   0x00000080
HANDLE WINAPI GetCurrentProcess(void);
BOOL   WINAPI SetPriorityClass(HANDLE process, DWORD cls);

/* The working directory (the -workingdir argument). */
BOOL WINAPI SetCurrentDirectoryA(LPCSTR path);
#define SetCurrentDirectory SetCurrentDirectoryA

#ifdef __cplusplus
}
#endif

/* COM's IUnknown and declaration macros (the Windows SDK's windows.h has
 * them through objbase.h): the DirectInput objects of the Vita's layer. */
#include <unknwn.h>

/* The GDI types (wingdi.h), which the Windows SDK's windows.h includes
 * unless NOGDI is defined. */
#ifndef NOGDI
#include <wingdi.h>
#endif

/* The Windows SDK's windows.h includes mmsystem.h (the wave formats) unless
 * WIN32_LEAN_AND_MEAN: the engine's sound headers rely on it. */
#ifndef WIN32_LEAN_AND_MEAN
#include <mmsystem.h>
#endif

#endif /* NOLF2_VITA_WINDOWS_H */
