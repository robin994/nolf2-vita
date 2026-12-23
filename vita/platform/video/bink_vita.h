// The port's Binkw32.dll (bink_vita.cpp), as the module loader sees it.
#ifndef NOLF2_BINK_VITA_H
#define NOLF2_BINK_VITA_H

struct BuiltinExport
{
	const char* name;
	void (*fn)();
};

extern const BuiltinExport g_BinkExports[];

#endif
