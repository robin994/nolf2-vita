/* mbstring.h for the Vita build: MSVC's multibyte-string functions that the
 * game calls (credits, interface surface names). The PC game runs them in
 * its ANSI code page; the platform layer implements them for that code page
 * (single-byte for the Western releases: one character per byte), in
 * vita/platform/win32_mbstring.c. */
#ifndef NOLF2_VITA_MBSTRING_H
#define NOLF2_VITA_MBSTRING_H

#include <stddef.h>

#ifdef __cplusplus
extern "C" {
#endif

unsigned char *_mbsinc(const unsigned char *s);
size_t         _mbsnbcnt(const unsigned char *s, size_t count);
size_t         _mbstrlen(const char *s);
unsigned char *_mbsncpy(unsigned char *dst, const unsigned char *src, size_t count);
int            _mbsicmp(const unsigned char *a, const unsigned char *b);
int            _mbscmp(const unsigned char *a, const unsigned char *b);
size_t         _mbslen(const unsigned char *s);

#ifdef __cplusplus
}
#endif

#endif /* NOLF2_VITA_MBSTRING_H */
