// The game's file paths on the Vita.
//
// The engine and the game name files the Win32 way: backslashes, relative to
// the game's folder (the current directory), sometimes with a drive letter.
// Every path that reaches the Vita's file system goes through one function,
// nolf2_path: backslashes become slashes, a relative path is taken from the
// current directory (the game's data folder at start), a drive letter
// stands for the data folder, "." and ".." are resolved. The Vita's ux0: is
// exFAT, which ignores case as Windows does, so names keep their case.
//
// The C library's path functions (fopen, open, stat, ...) are wrapped at
// the eboot's link (-Wl,--wrap, vita/CMakeLists.txt) to translate first, so
// the engine's portable code needs no change.

#pragma once

#include <stddef.h>

#ifdef __cplusplus
extern "C" {
#endif

// The folder of the user's game data.
#define NOLF2_DATA_DIR "ux0:data/nolf2"

// Translate a game path into out (size bytes). Returns out, or NULL (errno
// ENAMETOOLONG) if the result does not fit.
char* nolf2_path(const char* path, char* out, size_t size);

// The current directory, as a Vita path (no trailing slash).
const char* nolf2_cwd(void);
int nolf2_set_cwd(const char* path);

/* Whether the directory of that file isn't there, so nor is the file. Asked of
 * the card once for each directory (until one is made): the game looks for each
 * line of speech and each .lip in the loose files' folders first, and each such
 * miss takes the card up to ten milliseconds */
bool nolf2_dir_missing(const char* file);

#ifdef __cplusplus
}
#endif
