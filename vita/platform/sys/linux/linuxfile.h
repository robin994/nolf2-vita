// Vita: the header that the engine includes under __LINUX for the file manager (kernel/io/src/sysfile.h).
// The interface has nothing of Win32 in it, so it is the Windows build's own
// header, unchanged: same declarations by construction. The implementation
// is the Vita layer's (vita/platform), in place of sys/win's .cpp.
#include "sys/win/de_file.h"
