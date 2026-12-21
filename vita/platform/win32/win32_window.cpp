// user32 for the one window (windows.h): its procedure, its message queue,
// focus, cursor and the keyboard state. The Vita's input layer posts the
// pad, touch and on-screen keyboard to it as Win32 messages and sets the
// key state that GetAsyncKeyState reads.

#include <windows.h>

#include <pthread.h>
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

BOOL WINAPI PeekMessageA(LPMSG msg, HWND, UINT first, UINT last, UINT remove)
{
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
	return (int)strlen(lstrcpynA(out, NOLF2_WINDOW_TITLE, size));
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

} // extern "C"
