// The eboot's memory sizes, which the C runtime reads at start-up. They live
// in the executable itself, not in a library or a module: crt0 and newlib
// refer to them weakly, and a weak reference pulls nothing out of an archive.
//
// Sized explicitly, never left to the defaults (docs/PORT_PLAN.md, Memoria).
// The values are F2's first guesses with ATTRIBUTE2=12 in param.sfo (the
// extended memory mode), to be measured on hardware (risk R4); F3 takes
// vitaGL's pools out of what the heap leaves.

// newlib's heap: everything the engine and the game allocate.
int _newlib_heap_size_user = 256 * 1024 * 1024;

// The main thread runs the engine (WinMain): LithTech's loaders keep large
// buffers on the stack.
unsigned int sceUserMainThreadStackSize = 4 * 1024 * 1024;
