/* MSVC <direct.h>: directory functions. The working directory of the PC
 * game is its install folder; on the Vita the platform layer answers with the
 * game's data folder (vita/platform, phase F2), since the Vita has no
 * per-process working directory that newlib keeps. */
#pragma once
#include <sys/stat.h>
#ifdef __cplusplus
extern "C" {
#endif
char *_getcwd(char *buffer, int maxlen);
int   _chdir(const char *dirname);
int   _mkdir(const char *dirname);
int   _rmdir(const char *dirname);
#ifdef __cplusplus
}
#endif
