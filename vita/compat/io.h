/* MSVC <io.h>: low-level file I/O, mapped to POSIX (newlib on Vita).
 * _findfirst/_findnext are declared here and implemented in vita/platform. */
#pragma once
#include <unistd.h>
#include <fcntl.h>
#include <sys/stat.h>
#include <sys/types.h>
#define _open   open
#define _close  close
#define _read   read
#define _write  write
#define _lseek  lseek
#define _access access
#define _unlink unlink
#define _O_RDONLY O_RDONLY
#define _O_WRONLY O_WRONLY
#define _O_RDWR   O_RDWR
#define _O_CREAT  O_CREAT
#define _O_TRUNC  O_TRUNC
#define _O_BINARY 0
#define O_BINARY  0
static inline long _filelength(int fd) { struct stat st; return fstat(fd, &st) ? -1L : (long)st.st_size; }

/* _findfirst/_findnext/_findclose, MSVC's directory search, with its
 * struct layout (VC6: 32-bit time_t and size). The pattern is a Win32 one
 * ("dir\\*.*", case-insensitive). Implemented in vita/platform/crt/findfile.c,
 * on the Vita file layer (the same path translation as every other access). */
#define _A_NORMAL 0x00
#define _A_RDONLY 0x01
#define _A_HIDDEN 0x02
#define _A_SYSTEM 0x04
#define _A_SUBDIR 0x10
#define _A_ARCH   0x20
typedef unsigned long _fsize_t;
struct _finddata_t {
	unsigned attrib;
	long     time_create;
	long     time_access;
	long     time_write;
	_fsize_t size;
	char     name[260];
};
#ifdef __cplusplus
extern "C" {
#endif
long _findfirst(const char *filespec, struct _finddata_t *fileinfo);
int  _findnext(long handle, struct _finddata_t *fileinfo);
int  _findclose(long handle);
#ifdef __cplusplus
}
#endif
