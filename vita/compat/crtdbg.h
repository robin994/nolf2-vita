/* MSVC <crtdbg.h>: debug-heap and report macros. The Vita build is _FINAL,
 * where they compile to nothing, as in the retail build. */
#pragma once
#define _ASSERT(e)  ((void)0)
#define _ASSERTE(e) ((void)0)
#define _RPT0(t, m) ((void)0)
#define _RPT1(t, m, a) ((void)0)
#define _RPT2(t, m, a, b) ((void)0)
#define _CrtCheckMemory() 1
#define _CrtDumpMemoryLeaks() 0
#define _CrtSetDbgFlag(f) 0

/* Report hooks (the game's CAssertMgr): the type and the report kinds; with
 * no debug CRT, setting a hook does nothing and returns no previous hook, as
 * the retail CRT's macro does. */
typedef int (*_CRT_REPORT_HOOK)(int report_type, char *message, int *return_value);
#define _CRT_WARN   0
#define _CRT_ERROR  1
#define _CRT_ASSERT 2
#define _CrtSetReportHook(f) ((_CRT_REPORT_HOOK)0)
