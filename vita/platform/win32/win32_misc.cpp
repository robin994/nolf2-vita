// The rest of kernel32, user32 and ole32 the game calls: last error, debug
// output, message boxes, GUIDs, lstr*, wsprintf, FormatMessage.

#include "nolf2_prof.h"
#include <windows.h>

#include <errno.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>

#include <psp2/kernel/rng.h>
#include <psp2/kernel/threadmgr.h>

#include "vita_path.h"
#include "win32_internal.h"

// --- Last error, per thread as on Windows

static __thread DWORD t_LastError;

extern "C" {

DWORD WINAPI GetLastError(void)
{
	return t_LastError;
}

void WINAPI SetLastError(DWORD error)
{
	t_LastError = error;
}

void nolf2_set_last_error(DWORD error)
{
	t_LastError = error;
}

void nolf2_set_last_error_errno(void)
{
	switch (errno)
	{
	case ENOENT: t_LastError = ERROR_FILE_NOT_FOUND; break;
	case ENOTDIR: t_LastError = ERROR_PATH_NOT_FOUND; break;
	case EACCES: case EPERM: case EROFS: t_LastError = ERROR_ACCESS_DENIED; break;
	case EEXIST: t_LastError = ERROR_ALREADY_EXISTS; break;
	case ENOMEM: t_LastError = ERROR_NOT_ENOUGH_MEMORY; break;
	case EINVAL: t_LastError = ERROR_INVALID_PARAMETER; break;
	default: t_LastError = ERROR_ACCESS_DENIED; break;
	}
}

// --- The log: stderr (the Vita's debug output) and log.txt in the data folder.
// A write to the memory card can hold its thread for more than a frame, so
// lines wait in memory for a thread that writes them ten times a second;
// nolf2_log_flush, before the process ends, writes them at once.

namespace
{
	struct LogState
	{
		SceKernelLwMutexWork Text, File;	// taken in the order File, Text
		FILE* pFile;
		char* pText;
		size_t nText;
	};
	const size_t LOG_SIZE = 64 * 1024;

	void LogWrite(LogState* p)
	{
		static char s_aOut[LOG_SIZE];
		sceKernelLockLwMutex(&p->File, 1, NULL);
		sceKernelLockLwMutex(&p->Text, 1, NULL);
		const size_t n = p->nText;
		memcpy(s_aOut, p->pText, n);
		p->nText = 0;
		sceKernelUnlockLwMutex(&p->Text, 1);
		if (n)
		{
			fwrite(s_aOut, 1, n, stderr);
			if (p->pFile)
			{
				fwrite(s_aOut, 1, n, p->pFile);
				fflush(p->pFile);
			}
		}
		sceKernelUnlockLwMutex(&p->File, 1);
	}

	int LogThread(SceSize, void* pArg)
	{
		for (;;)
		{
			sceKernelDelayThread(100 * 1000);
			if ((*(LogState**)pArg)->nText)
				LogWrite(*(LogState**)pArg);
		}
		return 0;
	}

	LogState* Log()
	{
		static LogState* s_p = []
		{
			LogState* p = new LogState();
			sceKernelCreateLwMutex(&p->Text, "nolf2_log_text", 0, 0, NULL);
			sceKernelCreateLwMutex(&p->File, "nolf2_log_file", 0, 0, NULL);
			p->pText = (char*)malloc(LOG_SIZE);
			p->pFile = fopen("log.txt", "w");
			const SceUID n = sceKernelCreateThread("nolf2_log", LogThread, 0xBF, 0x4000, 0, 0, NULL);
			if (n >= 0)
				sceKernelStartThread(n, sizeof(p), &p);
			return p;
		}();
		return s_p;
	}
}

// Only in the diagnostics build that has remote.cpp
extern "C" void nolf2_remote_log(const char* p, size_t n) __attribute__((weak));

void nolf2_log_flush(void)
{
	LogWrite(Log());
}

void nolf2_log(const char* fmt, ...)
{
	char line[1024];
	va_list ap;
	va_start(ap, fmt);
	vsnprintf(line, sizeof(line) - 1, fmt, ap);
	va_end(ap);
	strcat(line, "\n");
	const size_t n = strlen(line);
	LogState* p = Log();
	for (;;)
	{
		sceKernelLockLwMutex(&p->Text, 1, NULL);
		const bool bFits = p->nText + n <= LOG_SIZE;
		if (bFits)
		{
			memcpy(p->pText + p->nText, line, n);
			if (nolf2_remote_log)
				nolf2_remote_log(line, n);
			p->nText += n;
		}
		sceKernelUnlockLwMutex(&p->Text, 1);
		if (bFits)
			return;
		LogWrite(p);
	}
}

void WINAPI OutputDebugStringA(LPCSTR text)
{
	if (!text)
		return;
	size_t n = strlen(text);
	while (n && (text[n - 1] == '\n' || text[n - 1] == '\r'))
		--n;
	nolf2_log("%.*s", (int)n, text);
}

void WINAPI DebugBreak(void)
{
	// No debugger: log it and go on (windows.h)
	nolf2_log("DebugBreak");
	nolf2_log_flush();
}

int WINAPI MessageBoxA(HWND, LPCSTR text, LPCSTR caption, UINT type)
{
	// The engine's message boxes report errors on the way out; the log
	// keeps them. The answer is the box's default button.
	nolf2_log("MessageBox [%s]: %s", caption ? caption : "", text ? text : "");
	nolf2_log_flush();
	switch (type & 0xF)
	{
	case MB_YESNO: return IDYES;
	default: return IDOK;
	}
}

HRESULT WINAPI CoCreateGuid(GUID* guid)
{
	// Version 4 (random), as windows.h says
	sceKernelGetRandomNumber(guid, sizeof(*guid));
	guid->Data3 = (WORD)((guid->Data3 & 0x0FFF) | 0x4000);
	guid->Data4[0] = (BYTE)((guid->Data4[0] & 0x3F) | 0x80);
	return S_OK;
}

HANDLE WINAPI GetCurrentProcess(void)
{
	// Win32's pseudo-handle for the current process
	return (HANDLE)(intptr_t)-1;
}

BOOL WINAPI SetPriorityClass(HANDLE, DWORD)
{
	// The Vita's game keeps the priority its threads were made with
	return TRUE;
}

HGDIOBJ WINAPI GetStockObject(int index)
{
	static int s_Objects[32];
	return (index >= 0 && index < 32) ? (HGDIOBJ)&s_Objects[index] : NULL;
}

HRESULT WINAPI CoInitialize(LPVOID)
{
	return S_OK;
}

void WINAPI CoUninitialize(void)
{
}

// --- lstr*

LPSTR WINAPI lstrcpyA(LPSTR dst, LPCSTR src)
{
	return strcpy(dst, src);
}

LPSTR WINAPI lstrcpynA(LPSTR dst, LPCSTR src, int n)
{
	// Copies at most n - 1 characters and always ends the string
	if (n <= 0)
		return dst;
	int i = 0;
	for (; i < n - 1 && src[i]; ++i)
		dst[i] = src[i];
	dst[i] = 0;
	return dst;
}

LPSTR WINAPI lstrcatA(LPSTR dst, LPCSTR src)
{
	return strcat(dst, src);
}

int WINAPI lstrlenA(LPCSTR s)
{
	return s ? (int)strlen(s) : 0;
}

int WINAPI lstrcmpA(LPCSTR a, LPCSTR b)
{
	int r = strcmp(a, b);
	return r < 0 ? -1 : r > 0;
}

int WINAPI lstrcmpiA(LPCSTR a, LPCSTR b)
{
	int r = strcasecmp(a, b);
	return r < 0 ? -1 : r > 0;
}

int WINAPIV wsprintfA(LPSTR out, LPCSTR fmt, ...)
{
	// wsprintf writes at most 1024 characters
	va_list ap;
	va_start(ap, fmt);
	int n = vsnprintf(out, 1025, fmt, ap);
	va_end(ap);
	return n > 1024 ? 1024 : n;
}

// --- FormatMessage: FORMAT_MESSAGE_FROM_STRING and FROM_HMODULE with Win32's
// inserts (%1..%99, %n!fmt!, %%, %n, %0, %., %!, %space)

static size_t ExpandMessage(const char* src, DWORD flags, va_list* args, char* out, size_t size)
{
	size_t n = 0;
	const DWORD_PTR* array = (flags & FORMAT_MESSAGE_ARGUMENT_ARRAY) ? (const DWORD_PTR*)args : NULL;
	// Arguments already read from the va_list, by number
	DWORD_PTR seen[100];
	int numSeen = 0;
	auto put = [&](char c) {
		if (n + 1 < size)
			out[n] = c;
		++n;
	};
	for (const char* p = src; *p; ++p)
	{
		if (*p != '%')
		{
			put(*p);
			continue;
		}
		++p;
		if (!*p)
			break;
		if (*p >= '1' && *p <= '9')
		{
			int num = *p - '0';
			if (p[1] >= '0' && p[1] <= '9')
				num = num * 10 + (*++p - '0');
			char spec[32] = "s";
			if (p[1] == '!')
			{
				const char* end = strchr(p + 2, '!');
				if (end && end - (p + 2) < (int)sizeof(spec) - 1)
				{
					memcpy(spec, p + 2, (size_t)(end - (p + 2)));
					spec[end - (p + 2)] = 0;
					p = end;
				}
			}
			if (flags & FORMAT_MESSAGE_IGNORE_INSERTS)
			{
				char tmp[8];
				snprintf(tmp, sizeof(tmp), "%%%d", num);
				for (char* t = tmp; *t; ++t)
					put(*t);
				continue;
			}
			DWORD_PTR value = 0;
			if (array)
				value = array[num - 1];
			else if (args)
			{
				while (numSeen < num)
					seen[numSeen++] = va_arg(*args, DWORD_PTR);
				value = seen[num - 1];
			}
			char fmt[40], tmp[1024];
			snprintf(fmt, sizeof(fmt), "%%%s", spec);
			if (strchr(spec, 's'))
				snprintf(tmp, sizeof(tmp), fmt, value ? (const char*)value : "(null)");
			else
				snprintf(tmp, sizeof(tmp), fmt, (unsigned)value);
			for (char* t = tmp; *t; ++t)
				put(*t);
			continue;
		}
		switch (*p)
		{
		case '0': goto done; // end of message, no newline
		case 'n': put('\r'); put('\n'); break;
		case 't': put('\t'); break;
		case 'r': put('\r'); break;
		default: put(*p); break; // %% %. %! %space and the like
		}
	}
done:
	if (size)
		out[n < size ? n : size - 1] = 0;
	return n;
}

DWORD WINAPI FormatMessageA(DWORD flags, LPCVOID source, DWORD id, DWORD, LPSTR out, DWORD size, va_list* args)
{
	char fromModule[4096];
	const char* src = NULL;
	if (flags & FORMAT_MESSAGE_FROM_STRING)
		src = (const char*)source;
	else if (flags & FORMAT_MESSAGE_FROM_HMODULE)
	{
		// The module's message table (RT_MESSAGETABLE), as Win32 reads it
		if (nolf2_find_message((HMODULE)source, id, fromModule, sizeof(fromModule)))
			src = fromModule;
	}
	else if (flags & FORMAT_MESSAGE_FROM_SYSTEM)
	{
		snprintf(fromModule, sizeof(fromModule), "Error %u.", (unsigned)id);
		src = fromModule;
	}
	if (!src)
	{
		nolf2_set_last_error(ERROR_RESOURCE_NAME_NOT_FOUND);
		return 0;
	}

	if (flags & FORMAT_MESSAGE_ALLOCATE_BUFFER)
	{
		size_t need = ExpandMessage(src, flags, args, NULL, 0) + 1;
		if (need < size)
			need = size;
		char* buf = (char*)LocalAlloc(0, need);
		if (!buf)
			return 0;
		ExpandMessage(src, flags, args, buf, need);
		*(char**)out = buf;
		return (DWORD)strlen(buf);
	}
	size_t n = ExpandMessage(src, flags, args, out, size);
	if (n >= size)
	{
		nolf2_set_last_error(ERROR_INSUFFICIENT_BUFFER);
		return 0;
	}
	return (DWORD)n;
}

HLOCAL WINAPI LocalAlloc(UINT flags, SIZE_T size)
{
	void* p = malloc(size ? size : 1);
	if (p && (flags & LMEM_ZEROINIT))
		memset(p, 0, size);
	return (HLOCAL)p;
}

HLOCAL WINAPI LocalFree(HLOCAL mem)
{
	free(mem);
	return NULL;
}

// --- The ANSI code page's multibyte strings: one byte per character
// (mbstring.h)

unsigned char* _mbsinc(const unsigned char* s)
{
	return (unsigned char*)s + 1;
}

size_t _mbsnbcnt(const unsigned char* s, size_t count)
{
	size_t n = 0;
	while (n < count && s[n])
		++n;
	return n;
}

size_t _mbstrlen(const char* s)
{
	return strlen(s);
}

size_t _mbslen(const unsigned char* s)
{
	return strlen((const char*)s);
}

unsigned char* _mbsncpy(unsigned char* dst, const unsigned char* src, size_t count)
{
	return (unsigned char*)strncpy((char*)dst, (const char*)src, count);
}

int _mbsicmp(const unsigned char* a, const unsigned char* b)
{
	return strcasecmp((const char*)a, (const char*)b);
}

int _mbscmp(const unsigned char* a, const unsigned char* b)
{
	return strcmp((const char*)a, (const char*)b);
}

} // extern "C"

// The game thread's profile (nolf2_prof.h)
extern "C" { uint64_t g_aNolf2Prof[NOLF2_PROF_COUNT], g_aNolf2ProfFx[NOLF2_PROF_FXTYPES]; }
// What the caller of FindWorldModelObjectIntersections looks at (serverde_impl.cpp)
extern "C" { bool (*g_pfnNolf2WantedObject)(struct LTObject* hObject); }

// A test's request for a picture (vita_padscript.h, d3d8_gl.cpp)
extern "C" { int g_nNolf2Shot; unsigned char g_aNolf2Script[8192]; float g_aNolf2Section[160]; int g_nNolf2Section; int g_nNolf2Trace; }
extern "C" int g_nNolf2Fire; int g_nNolf2Fire;		// the script shoots (vita_padbot.h)

// The level being loaded, as its file is called: "c01s01"
extern "C" char g_aNolf2World[64];
char g_aNolf2World[64];

extern "C" void nolf2_set_world(const char* pFile)
{
	g_aNolf2World[0] = 0;
	if (!pFile)
		return;
	for (const char* p = pFile; *p; ++p)
		if (*p == '\\' || *p == '/')
			pFile = p + 1;
	size_t n = 0;
	for (; pFile[n] && pFile[n] != '.' && n < sizeof(g_aNolf2World) - 1; ++n)
		g_aNolf2World[n] = pFile[n] == ' ' ? '_' : (char)tolower((unsigned char)pFile[n]);
	g_aNolf2World[n] = 0;
}
