
#include "bdefs.h"
#ifdef _MSC_VER
#include <new.h>
#else
#include <new>
#endif
#include "de_memory.h"
#include "build_options.h"
#include "sysdebugging.h"
#include "dsys_interface.h"
#include "syscounter.h"
#include "ltmem.h"
#ifdef NOLF2SRC_VITA
// Vita: vita_memory.c, win32_misc.cpp
extern "C" void nolf2_log(const char* fmt, ...);
extern "C" void nolf2_log_callers(const char* pWhat);
#endif
#ifdef NOLF2SRC_VITA
// Vita: malloc_trim, for dm_HeapCompact
#include <malloc.h>
#endif

//#define TRACK_MEMORY_USAGE

class MemTrack
{
public:
	uint32	m_AllocSize;
	uint32	m_AllocNumber;
};


static uint32 g_MemoryUsage;
static uint32 g_nAllocations;

uint32 g_nTotalAllocations, g_nTotalFrees;

static int g_MemRefCount=0;
#ifdef _MSC_VER
static _PNH g_OldNewHandler;
#else
static std::new_handler g_OldNewHandler;
#define _set_new_handler std::set_new_handler
#endif

// PlayDemo profile info.
uint32 g_PD_Malloc=0;
uint32 g_PD_Free=0;


// Hook Stdlith's base allocators.
void* DefStdlithAlloc(uint32 size)
{
	return dalloc(size);
}

void DefStdlithFree(void *ptr)
{
	dfree(ptr);
}


void dm_HeapCompact()
{
#ifdef NOLF2SRC_VITA
	// Vita: newlib's heap in place of the Win32 process heap: malloc_trim gives its free memory back, as HeapCompact does
	malloc_trim(0);
#else
	HANDLE hHeap;

	if(hHeap = GetProcessHeap())
	{
		HeapCompact(hHeap, 0);
	}
#endif
}

#ifdef _MSC_VER
static int dm_NewHandler(size_t size)
{
	dsi_OnMemoryFailure();
	return 0;
}
#else
static void dm_NewHandler()
{
#ifdef NOLF2SRC_VITA
	nolf2_log_callers("memory: operator new refused");
#endif
	dsi_OnMemoryFailure();
}
#endif


void dm_Init()
{
	if(g_MemRefCount == 0)
	{
		g_OldNewHandler = _set_new_handler(dm_NewHandler);

		g_MemoryUsage = 0;
		g_nAllocations = 0;
		g_nTotalAllocations = g_nTotalFrees = 0;
	}

	g_MemRefCount++;
}


void dm_Term()
{

	g_MemRefCount--;
	if(g_MemRefCount == 0)
	{
		// Restore the old new handler.
		_set_new_handler(g_OldNewHandler);

		g_MemoryUsage = 0;
		g_nAllocations = 0;
	}
}


uint32 dm_GetBytesAllocated()
{
	return g_MemoryUsage;
}


uint32 dm_GetNumAllocations()
{
	return g_nAllocations;
}

void* dalloc(size_t size)
{
	// RETAIL: NOLF2 keeps the zero-size check the fear tree removed
	// ("[DLK] Removed to avoid allocation errors with D3DXEffectCompiler"):
	// Lithtech.exe 0x423fc0, server.dll 0x10009c0b (as Contract J.A.C.K.'s)
	if(size == 0)
	{
		return NULL;
	}

	unsigned long fullAllocSize;

	// Add 4 bytes if we're tracking memory usage.
	#ifdef TRACK_MEMORY_USAGE
		MemTrack *pMemTrack;
		fullAllocSize = size + sizeof(MemTrack);
	#else
		fullAllocSize = size;
	#endif

	
	char *ptr;
	// Try to allocate the memory.
	{
		CountAdder cntAdd(&g_PD_Malloc);
		LT_MEM_TRACK_ALLOC(ptr = (char*)LTMemAlloc((size_t)fullAllocSize),LT_MEM_TYPE_UNKNOWN);
	}

	if(!ptr)
	{
#ifdef NOLF2SRC_VITA
		// Vita: which request it was, in log.txt
		nolf2_log("memory: %u bytes refused", (unsigned)fullAllocSize);
		nolf2_log_callers("memory");
#endif
		dsi_OnMemoryFailure();
	}

	// Store the size in there if we're tracking memory usage.
	#ifdef TRACK_MEMORY_USAGE
		g_MemoryUsage += size;
		pMemTrack = (MemTrack*)ptr;
		pMemTrack->m_AllocSize = size;
		pMemTrack->m_AllocNumber = g_nAllocations;
		ptr += sizeof(MemTrack);
	#endif

	++g_nAllocations;
	++g_nTotalAllocations;

	return ptr;
}


void* dalloc_z(size_t size)
{
	void *ret;

	ret = dalloc(size);
	if(ret)
	{
		memset(ret, 0, size);
	}

	return ret;
}


void dfree(void *ptr)
{
	if(!ptr)
		return;

	char *pCharPtr = (char*)ptr;

	#ifdef TRACK_MEMORY_USAGE
		MemTrack *pMemTrack;

		pCharPtr -= sizeof(MemTrack);
		pMemTrack = (MemTrack*)pCharPtr;

		if(pMemTrack->m_AllocSize > g_MemoryUsage)
		{
			dsi_PrintToConsole("Error: engine freed more memory than allocated!");
		}

		g_MemoryUsage -= pMemTrack->m_AllocSize;
	#endif

	--g_nAllocations;
	++g_nTotalFrees;
	
	{
		CountAdder cntAdd(&g_PD_Free);
		LTMemFree(pCharPtr);
	}
}

void* operator new(size_t size, void *ptr, char z)
{
	return dalloc(size);
}

void* operator new(size_t size)
{
	return dalloc(size);
}

void operator delete(void *ptr)
{
	dfree(ptr);
}
#ifdef NOLF2SRC_VITA
// Vita: MSVC 6 has no operator new[]/delete[] of its own: an array new in Lithtech.exe called the operator new above. GCC calls operator new[], so it is defined here to do the same, and an engine array goes through dalloc/dfree as on Windows (these operators stay local to the engine: tools/link_module.py)

void* operator new[](size_t size)
{
	return dalloc(size);
}

void operator delete[](void *ptr)
{
	dfree(ptr);
}
#endif
