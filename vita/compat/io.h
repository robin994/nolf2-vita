/* MSVC <io.h>: low-level file I/O, mapped to POSIX (newlib on Vita).
 * _findfirst/_findnext are provided by the platform layer (vita/platform). */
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
