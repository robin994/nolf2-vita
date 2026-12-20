/* MSVC <direct.h>: directory functions, mapped to POSIX (newlib on Vita). */
#pragma once
#include <unistd.h>
#include <sys/stat.h>
#define _getcwd getcwd
#define _chdir  chdir
#define _rmdir  rmdir
#define _mkdir(p) mkdir((p), 0777)
