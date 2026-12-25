// user32 for the one window (windows.h): its procedure, its message queue,
// focus, cursor and the keyboard state. The Vita's input layer posts the
// pad, touch and on-screen keyboard to it as Win32 messages and sets the
// key state that GetAsyncKeyState reads.

#include <windows.h>

#include <pthread.h>
#include <stdio.h>
#include <string.h>

#include "win32_internal.h"
#include "vita_window.h"

namespace
{
struct Window
{
	int unused;
};

Window g_Window;
WNDPROC g_Proc;
WNDPROC g_ClassProc;      // RegisterClass's procedure
bool g_Created;           // CreateWindow made the window
char g_Title[256];
LONG g_UserData;

// Messages posted, waiting for PeekMessage
const int kQueueSize = 256;
MSG g_Queue[kQueueSize];
int g_Head, g_Count;
pthread_mutex_t g_QueueLock = PTHREAD_MUTEX_INITIALIZER;

// Key state: bit 15 down; for GetAsyncKeyState bit 0 says pressed since the
// last call
SHORT g_Keys[256];
bool g_PressedSince[256];

POINT g_Cursor = { NOLF2_SCREEN_WIDTH / 2, NOLF2_SCREEN_HEIGHT / 2 };
int g_CursorShow;
HCURSOR g_CurrentCursor;

bool IsWindow(HWND h)
{
	return h == (HWND)&g_Window;
}
} // namespace

extern "C" {

HWND nolf2_main_window(void)
{
	return (HWND)&g_Window;
}

void nolf2_window_set_proc(WNDPROC proc)
{
	g_Proc = proc;
}

void nolf2_window_set_key(int vk, int down)
{
	if (vk < 0 || vk > 255)
		return;
	if (down)
	{
		if (!(g_Keys[vk] & 0x8000))
			g_PressedSince[vk] = true;
		g_Keys[vk] = (SHORT)0x8000;
	}
	else
		g_Keys[vk] = 0;
}

void nolf2_window_set_cursor(int x, int y)
{
	g_Cursor.x = x;
	g_Cursor.y = y;
}

LRESULT WINAPI CallWindowProcA(FARPROC proc, HWND hwnd, UINT msg, WPARAM wparam, LPARAM lparam)
{
	if (!proc)
		return DefWindowProcA(hwnd, msg, wparam, lparam);
	return ((WNDPROC)proc)(hwnd, msg, wparam, lparam);
}

LRESULT WINAPI DefWindowProcA(HWND, UINT, WPARAM, LPARAM)
{
	return 0;
}

LONG WINAPI SetWindowLongA(HWND hwnd, int index, LONG value)
{
	if (!IsWindow(hwnd))
	{
		nolf2_set_last_error(ERROR_INVALID_HANDLE);
		return 0;
	}
	LONG old = 0;
	if (index == GWL_WNDPROC)
	{
		old = (LONG)(intptr_t)g_Proc;
		g_Proc = (WNDPROC)(intptr_t)value;
	}
	else if (index == GWL_USERDATA)
	{
		old = g_UserData;
		g_UserData = value;
	}
	return old;
}

LONG WINAPI GetWindowLongA(HWND hwnd, int index)
{
	if (!IsWindow(hwnd))
		return 0;
	if (index == GWL_WNDPROC)
		return (LONG)(intptr_t)g_Proc;
	if (index == GWL_USERDATA)
		return g_UserData;
	return 0;
}

BOOL WINAPI PostMessageA(HWND hwnd, UINT msg, WPARAM wparam, LPARAM lparam)
{
	pthread_mutex_lock(&g_QueueLock);
	if (g_Count == kQueueSize)
	{
		pthread_mutex_unlock(&g_QueueLock);
		return FALSE;
	}
	MSG& m = g_Queue[(g_Head + g_Count) % kQueueSize];
	m.hwnd = hwnd ? hwnd : nolf2_main_window();
	m.message = msg;
	m.wParam = wparam;
	m.lParam = lparam;
	m.time = GetTickCount();
	m.pt = g_Cursor;
	++g_Count;
	pthread_mutex_unlock(&g_QueueLock);
	return TRUE;
}

LRESULT WINAPI SendMessageA(HWND hwnd, UINT msg, WPARAM wparam, LPARAM lparam)
{
	if (!IsWindow(hwnd) || !g_Proc)
		return 0;
	return g_Proc(hwnd, msg, wparam, lparam);
}

volatile unsigned g_nNolf2Beat;	// for the watchdog (vita_main.cpp): whether the game still runs

BOOL WINAPI PeekMessageA(LPMSG msg, HWND, UINT first, UINT last, UINT remove)
{
	++g_nNolf2Beat;
	pthread_mutex_lock(&g_QueueLock);
	for (int i = 0; i < g_Count; ++i)
	{
		int at = (g_Head + i) % kQueueSize;
		MSG& m = g_Queue[at];
		if ((first || last) && (m.message < first || m.message > last))
			continue;
		*msg = m;
		if (remove & PM_REMOVE)
		{
			// Close the gap
			for (int j = i; j > 0; --j)
				g_Queue[(g_Head + j) % kQueueSize] = g_Queue[(g_Head + j - 1) % kQueueSize];
			g_Head = (g_Head + 1) % kQueueSize;
			--g_Count;
		}
		pthread_mutex_unlock(&g_QueueLock);
		return TRUE;
	}
	pthread_mutex_unlock(&g_QueueLock);
	return FALSE;
}

LRESULT nolf2_window_dispatch(const MSG* msg)
{
	return SendMessageA(msg->hwnd, msg->message, msg->wParam, msg->lParam);
}

BOOL WINAPI GetCursorPos(LPPOINT pt)
{
	*pt = g_Cursor;
	return TRUE;
}

BOOL WINAPI SetCursorPos(int x, int y)
{
	g_Cursor.x = x;
	g_Cursor.y = y;
	return TRUE;
}

BOOL WINAPI ClipCursor(const RECT*)
{
	return TRUE;
}

int WINAPI ShowCursor(BOOL show)
{
	return show ? ++g_CursorShow : --g_CursorShow;
}

HCURSOR WINAPI SetCursor(HCURSOR cursor)
{
	HCURSOR old = g_CurrentCursor;
	g_CurrentCursor = cursor;
	return old;
}

BOOL WINAPI GetWindowRect(HWND hwnd, LPRECT rect)
{
	return GetClientRect(hwnd, rect);
}

BOOL WINAPI GetClientRect(HWND hwnd, LPRECT rect)
{
	if (!IsWindow(hwnd))
		return FALSE;
	rect->left = 0;
	rect->top = 0;
	rect->right = NOLF2_SCREEN_WIDTH;
	rect->bottom = NOLF2_SCREEN_HEIGHT;
	return TRUE;
}

HWND WINAPI SetFocus(HWND hwnd)
{
	(void)hwnd;
	return nolf2_main_window();
}

HWND WINAPI GetFocus(void)
{
	return nolf2_main_window();
}

HWND WINAPI GetForegroundWindow(void)
{
	return nolf2_main_window();
}

int WINAPI GetWindowTextA(HWND hwnd, LPSTR out, int size)
{
	if (!IsWindow(hwnd) || size <= 0)
		return 0;
	return (int)strlen(lstrcpynA(out, g_Title[0] ? g_Title : NOLF2_WINDOW_TITLE, size));
}

SHORT WINAPI GetAsyncKeyState(int vk)
{
	if (vk < 0 || vk > 255)
		return 0;
	SHORT r = g_Keys[vk];
	if (g_PressedSince[vk])
	{
		r |= 1;
		g_PressedSince[vk] = false;
	}
	return r;
}

SHORT WINAPI GetKeyState(int vk)
{
	if (vk < 0 || vk > 255)
		return 0;
	return g_Keys[vk];
}

BOOL WINAPI ShowWindow(HWND hwnd, int)
{
	// Always shown: the previous state is "visible"
	return IsWindow(hwnd);
}

void WINAPI PostQuitMessage(int code)
{
	PostMessageA(nolf2_main_window(), WM_QUIT, (WPARAM)code, 0);
}

int WINAPI GetSystemMetrics(int index)
{
	switch (index)
	{
	case SM_CXSCREEN: return NOLF2_SCREEN_WIDTH;
	case SM_CYSCREEN: return NOLF2_SCREEN_HEIGHT;
	default: return 0;
	}
}

BOOL WINAPI EnumDisplaySettingsA(LPCSTR, DWORD mode, DEVMODEA* dm)
{
	// One mode, the screen's
	if (mode != ENUM_CURRENT_SETTINGS && mode != ENUM_REGISTRY_SETTINGS && mode != 0)
		return FALSE;
	dm->dmBitsPerPel = 32;
	dm->dmPelsWidth = NOLF2_SCREEN_WIDTH;
	dm->dmPelsHeight = NOLF2_SCREEN_HEIGHT;
	dm->dmDisplayFrequency = 60;
	return TRUE;
}

BOOL WINAPI GetKeyboardState(BYTE* state)
{
	// Win32: bit 7 down, bit 0 toggled (the lock keys)
	for (int i = 0; i < 256; ++i)
		state[i] = (g_Keys[i] & 0x8000) ? 0x80 : 0;
	return TRUE;
}

int WINAPI ToAscii(UINT vk, UINT, const BYTE* state, LPWORD out, UINT)
{
	// The US layout, as the PC game's default keyboard
	bool shift = (state[VK_SHIFT] & 0x80) != 0;
	char c = 0;
	if (vk >= 'A' && vk <= 'Z')
		c = (char)(shift ? vk : vk + ('a' - 'A'));
	else if (vk >= '0' && vk <= '9')
		c = shift ? ")!@#$%^&*("[vk - '0'] : (char)vk;
	else if (vk == VK_SPACE)
		c = ' ';
	else if (vk == VK_RETURN)
		c = '\r';
	else if (vk == VK_BACK)
		c = '\b';
	else if (vk == VK_TAB)
		c = '\t';
	else if (vk == VK_ESCAPE)
		c = 27;
	else
	{
		static const struct { UINT vk; char plain, shifted; } s_Oem[] = {
			{ 0xBA, ';', ':' }, { 0xBB, '=', '+' }, { 0xBC, ',', '<' }, { 0xBD, '-', '_' },
			{ 0xBE, '.', '>' }, { 0xBF, '/', '?' }, { 0xC0, '`', '~' }, { 0xDB, '[', '{' },
			{ 0xDC, '\\', '|' }, { 0xDD, ']', '}' }, { 0xDE, '\'', '"' },
		};
		for (const auto& o : s_Oem)
			if (o.vk == vk)
				c = shift ? o.shifted : o.plain;
	}
	if (!c)
		return 0;
	*out = (WORD)(unsigned char)c;
	return 1;
}

ATOM WINAPI RegisterClassA(const WNDCLASSA* wc)
{
	// The one class: its procedure becomes the window's at CreateWindow
	if (!wc || !wc->lpfnWndProc)
	{
		nolf2_set_last_error(ERROR_INVALID_PARAMETER);
		return 0;
	}
	g_ClassProc = wc->lpfnWndProc;
	return 1;
}

HWND WINAPI CreateWindowExA(DWORD, LPCSTR, LPCSTR name, DWORD, int, int, int, int, HWND, HMENU,
	HINSTANCE, LPVOID)
{
	// The screen, whatever size and place were asked for: the renderer sizes
	// it to the mode as it sizes a window on Windows
	if (g_Created)
	{
		nolf2_log("CreateWindow: the Vita has one window");
		return NULL;
	}
	g_Created = true;
	g_Proc = g_ClassProc;
	snprintf(g_Title, sizeof(g_Title), "%s", name ? name : "");
	HWND hwnd = nolf2_main_window();
	// The messages Windows sends a new window that the engine answers
	SendMessageA(hwnd, WM_CREATE, 0, 0);
	SendMessageA(hwnd, WM_ACTIVATEAPP, TRUE, 0);
	SendMessageA(hwnd, WM_SETFOCUS, 0, 0);
	return hwnd;
}

BOOL WINAPI DestroyWindow(HWND hwnd)
{
	if (!IsWindow(hwnd) || !g_Created)
		return FALSE;
	SendMessageA(hwnd, WM_DESTROY, 0, 0);
	g_Created = false;
	g_Proc = NULL;
	return TRUE;
}

HWND WINAPI GetDesktopWindow(void)
{
	// The desktop is the screen: the same rectangle as the window
	return nolf2_main_window();
}

HWND WINAPI GetParent(HWND)
{
	// The one window is top level
	return NULL;
}

BOOL WINAPI IsIconic(HWND)
{
	return FALSE;
}

HICON WINAPI LoadIconA(HINSTANCE, LPCSTR)
{
	static int s_Icon;
	return (HICON)&s_Icon;
}

HCURSOR WINAPI LoadCursorA(HINSTANCE, LPCSTR)
{
	static int s_Arrow;
	return (HCURSOR)&s_Arrow;
}

HANDLE WINAPI LoadImageA(HINSTANCE inst, LPCSTR name, UINT type, int, int, UINT flags)
{
	// A cursor of a module's resources (the game's cursors in CRes.dll):
	// found as on Windows, its handle a cursor the Vita's layer will draw
	// (SetCursor). Bitmaps, icons and files are not asked for.
	if (type != IMAGE_CURSOR || (flags & LR_LOADFROMFILE))
	{
		nolf2_log("LoadImage: only cursors from resources (type %u)", type);
		nolf2_set_last_error(ERROR_NOT_SUPPORTED);
		return NULL;
	}
	if (!FindResourceA(inst, name, RT_GROUP_CURSOR))
		return NULL;
	struct Cursor { HINSTANCE inst; char name[64]; };
	Cursor* c = new Cursor;
	c->inst = inst;
	if (IS_INTRESOURCE(name))
		snprintf(c->name, sizeof(c->name), "#%u", (unsigned)(uintptr_t)name);
	else
		snprintf(c->name, sizeof(c->name), "%s", name);
	return (HANDLE)c;
}

BOOL WINAPI TranslateMessage(const MSG* msg)
{
	// WM_CHAR follows WM_KEYDOWN for a key with a character (the console's
	// command line), as Windows posts it
	if (!msg || msg->message != WM_KEYDOWN)
		return FALSE;
	BYTE state[256];
	WORD ch;
	GetKeyboardState(state);
	if (ToAscii((UINT)msg->wParam, 0, state, &ch, 0) != 1)
		return FALSE;
	PostMessageA(msg->hwnd, WM_CHAR, (WPARAM)ch, msg->lParam);
	return TRUE;
}

LRESULT WINAPI DispatchMessageA(const MSG* msg)
{
	return nolf2_window_dispatch(msg);
}

HDC WINAPI BeginPaint(HWND, PAINTSTRUCT* ps)
{
	memset(ps, 0, sizeof(*ps));
	ps->rcPaint.right = NOLF2_SCREEN_WIDTH;
	ps->rcPaint.bottom = NOLF2_SCREEN_HEIGHT;
	return NULL;
}

BOOL WINAPI EndPaint(HWND, const PAINTSTRUCT*)
{
	return TRUE;
}

} // extern "C"
