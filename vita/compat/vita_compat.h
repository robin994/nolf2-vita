/*
 * vita_compat.h -- force-included into every translation unit of the Vita
 * build (vita/CMakeLists.txt). It supplies what MSVC 6 and its CRT gave the
 * 2002 code for free: underscore CRT names, case-insensitive compares, path
 * limits, __int64 and the calling-convention keywords. Windows types and APIs
 * live in compat/windows.h, which the code includes itself.
 *
 * Written for this port; C and C++ safe. Keep it small: anything with
 * behaviour (files, time, threads) belongs in the platform layer, not here.
 */
#ifndef NOLF2_VITA_COMPAT_H
#define NOLF2_VITA_COMPAT_H

#include <stddef.h>
#include <stdlib.h>
#include <stdio.h>
#include <string.h>
#include <strings.h>
#include <ctype.h>
#include <stdarg.h>

#ifdef __cplusplus
#include <new>
/* newlib's <ctype.h> defines the class bits _U _L _N _S _P _C _X _B as
 * macros, and the code uses _X as a parameter name (LTGUID::operator<). In
 * C++ <cctype> has replaced the classification macros with functions, so the
 * bits can go once libstdc++'s ctype_base (which reads them, through
 * <locale>) has been seen. C files keep them. */
#include <cctype>
#include <locale>
#undef _U
#undef _L
#undef _N
#undef _S
#undef _P
#undef _C
#undef _X
#undef _B
#endif

/* One value everywhere: _MAX_PATH sizes arrays inside structs the engine and
 * the game modules share (PlaySoundInfo, NetHost, ...). MSVC's value. The
 * __LINUX branch of sdk/inc/ltbasedefs.h defines 256; that definition is
 * guarded by NOLF2SRC_VITA in the port. */
#define _MAX_PATH  260
#define MAX_PATH   260
/* The rest of MSVC's path-part sizes (stdlib.h), for _splitpath. */
#define _MAX_DRIVE 3
#define _MAX_DIR   256
#define _MAX_FNAME 256
#define _MAX_EXT   256

#ifdef __cplusplus
extern "C" {
#endif
/* MSVC's _splitpath and _makepath, with its rules (drive "X:", "\\" or "/"
 * separators, the extension from the last dot of the last part). Implemented
 * in vita/platform/crt/msvcrt.c. */
void _splitpath(const char *path, char *drive, char *dir, char *fname, char *ext);
void _makepath(char *path, const char *drive, const char *dir, const char *fname, const char *ext);
#ifdef __cplusplus
}
#endif

/* MSVC's names for the stat() mode bits. */
#include <sys/stat.h>
#define _S_IFMT   S_IFMT
#define _S_IFDIR  S_IFDIR
#define _S_IFREG  S_IFREG
#define _S_IREAD  S_IRUSR
#define _S_IWRITE S_IWUSR

/* MSVC keywords and types. */
#define __int64     long long
#define __int32     int
#define __int16     short
#define __int8      char
#ifndef __cdecl
#define __cdecl
#endif
#ifndef __stdcall
#define __stdcall
#endif
#ifndef __fastcall
#define __fastcall
#endif
#ifndef _cdecl
#define _cdecl
#endif
#ifndef _stdcall
#define _stdcall
#endif
#define __forceinline inline __attribute__((always_inline))
#ifndef __declspec
#define __declspec(x)
#endif

/* CRT names MSVC spells with an underscore, or not at all. */
#define _snprintf   snprintf
#define _vsnprintf  vsnprintf
#define stricmp     strcasecmp
#define _stricmp    strcasecmp
#define strcmpi     strcasecmp
#define _strcmpi    strcasecmp
#define strnicmp    strncasecmp
#define _strnicmp   strncasecmp
#define _strdup     strdup
#define _isnan      __builtin_isnan
#define _finite     __builtin_isfinite
#define _alloca     __builtin_alloca

static inline char *nolf2_strupr(char *s)
{ char *p; for (p = s; p && *p; ++p) *p = (char)toupper((unsigned char)*p); return s; }
static inline char *nolf2_strlwr(char *s)
{ char *p; for (p = s; p && *p; ++p) *p = (char)tolower((unsigned char)*p); return s; }
static inline char *nolf2_strrev(char *s)
{ size_t i, n = s ? strlen(s) : 0; for (i = 0; i < n / 2; ++i) { char t = s[i]; s[i] = s[n - 1 - i]; s[n - 1 - i] = t; } return s; }
#define _strrev nolf2_strrev
#define _strupr nolf2_strupr
#define _strlwr nolf2_strlwr
#define strlwr  nolf2_strlwr

static inline char *nolf2_itoa(long v, char *buf, int radix)
{
	if (radix == 16) sprintf(buf, "%lx", (unsigned long)v);
	else if (radix == 10) sprintf(buf, "%ld", v);
	else {
		/* general radix, as MSVC: negative only in base 10 */
		char tmp[40]; int n = 0; unsigned long u = (unsigned long)v; char *o = buf;
		do { int d = (int)(u % (unsigned)radix); tmp[n++] = (char)(d < 10 ? '0' + d : 'a' + d - 10); u /= (unsigned)radix; } while (u);
		while (n) *o++ = tmp[--n];
		*o = 0;
	}
	return buf;
}
#define itoa(v, b, r)   nolf2_itoa((long)(v), b, r)
#define _itoa(v, b, r)  nolf2_itoa((long)(v), b, r)
#define ltoa(v, b, r)   nolf2_itoa((long)(v), b, r)
#define _ltoa(v, b, r)  nolf2_itoa((long)(v), b, r)


/* MSVC <limits.h> sized-integer limits. */
#define _I8_MIN   (-127 - 1)
#define _I8_MAX   127
#define _UI8_MAX  0xffu
#define _I16_MIN  (-32767 - 1)
#define _I16_MAX  32767
#define _UI16_MAX 0xffffu
#define _I32_MIN  (-2147483647 - 1)
#define _I32_MAX  2147483647
#define _UI32_MAX 0xffffffffu

/* MSVC's C++ library headers include <crtdbg.h> (through <yvals.h>), so code
 * that includes any of them sees its types (CAssertMgr's _CRT_REPORT_HOOK). */
#ifdef __cplusplus
#include <crtdbg.h>
#endif

/* VC6 lets code take the address of a temporary (&LTVector(0,0,0),
 * &(a * b)) to pass it to a function that takes a pointer; ISO C++ does not.
 * VitaAddr(temporary) is that address: the temporary lives until the end of
 * the full expression, the call included, as it did with VC6. Used in the
 * NOLF2SRC_VITA blocks that replace those expressions. */
#ifdef __cplusplus
template <class T> inline T* VitaAddr(T& t) { return &t; }
template <class T> inline T* VitaAddr(T&& t) { return &t; }
#endif

#endif /* NOLF2_VITA_COMPAT_H */
