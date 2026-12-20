// Vita: the header that the engine includes under __LINUX for the in-game
// console (client/src/sysconsole_impl.h). It is the Windows build's own
// header, unchanged: same declarations by construction. Its one Win32 name
// is CConsole's HWND member, an opaque handle type from vita/compat/
// windows.h that stays NULL on the Vita (no window). The implementation is
// the Vita layer's (vita/platform), in place of sys/win's .cpp.
#include <windows.h>
#include "sys/win/winconsole_impl.h"
