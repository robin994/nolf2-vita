// The profile build (cmake -DNOLF2_PROFILE=generate): how often every branch,
// loop and call of the program ran, written to profile.bin when a measured run
// ends. tools/profile.py turns it into vita/profile/, which the normal build
// gives to the compiler (-fprofile-use). Counts, not times: Vita3K's are good.

#include <stdio.h>
#include <stdlib.h>
#include <gcov.h>

extern const struct gcov_info* const __start_nolf2_gcov[];
extern const struct gcov_info* const __stop_nolf2_gcov[];
void nolf2_log(const char* fmt, ...);

// What the counting code calls and VitaSDK's libgcov leaves out (it is built
// without a C library). The layout of the counters is GCC's (gcov-io.h); two
// threads counting in the same place may lose a count, which is harmless.
typedef long long Count;
typedef struct Value { Count nValue, nCount; struct Value* pNext; } Value;

Count __gcov_time_profiler_counter;
struct { void* pCallee; Count* pCounters; } __gcov_indirect_call;

void __gcov_topn_values_profiler(Count* p, Count nValue)
{
	enum { k_nMax = 32 };	// GCOV_TOPN_MAXIMUM_TRACKED_VALUES
	Value* pLeast = NULL;
	++p[0];
	for (Value* v = (Value*)(size_t)p[2]; v; v = v->pNext)
	{
		if (v->nValue == nValue)
		{
			++v->nCount;
			return;
		}
		if (!pLeast || v->nCount < pLeast->nCount)
			pLeast = v;
	}
	if (p[1] < k_nMax)
	{
		Value* v = (Value*)malloc(sizeof(Value));
		if (!v)
			return;
		v->nValue = nValue;
		v->nCount = 1;
		v->pNext = (Value*)(size_t)p[2];
		p[2] = (Count)(size_t)v;
		++p[1];
	}
	else if (--pLeast->nCount <= 0)
	{
		pLeast->nValue = nValue;
		pLeast->nCount = 1;
	}
}

void __gcov_indirect_call_profiler_v4(Count nValue, void* pFunction)
{
	Count* pCounters = __gcov_indirect_call.pCounters;
	if (__gcov_indirect_call.pCallee == pFunction)
		__gcov_topn_values_profiler(pCounters, nValue);
	__gcov_indirect_call.pCallee = NULL;
}

void __gcov_average_profiler(Count* p, Count nValue)
{
	p[0] += nValue;
	++p[1];
}

void __gcov_ior_profiler(Count* p, Count nValue)
{
	*p |= nValue;
}

void __gcov_pow2_profiler(Count* p, Count nValue)
{
	++p[nValue != 0 && (nValue & (nValue - 1)) == 0];
}

void __gcov_interval_profiler(Count* p, Count nValue, int nStart, unsigned nSteps)
{
	Count n = nValue - nStart;
	++p[n < 0 ? nSteps + 1 : n >= nSteps ? nSteps : (unsigned)n];
}

// Only named by the files' records: one run is written, none merged here
void __gcov_merge_time_profile(Count* p, unsigned n)
{
	(void)p;
	(void)n;
}

static void Write(const void* p, unsigned n, void* pFile)
{
	fwrite(p, 1, n, (FILE*)pFile);
}

static void WriteName(const char* pName, void* pFile)
{
	__gcov_filename_to_gcfn(pName, Write, pFile);
}

static void* Allocate(unsigned n, void* pFile)
{
	(void)pFile;
	return malloc(n);
}

void nolf2_profile_dump(void)
{
	FILE* pFile = fopen("profile.bin", "wb");
	if (!pFile)
	{
		nolf2_log("profile: cannot write profile.bin");
		return;
	}
	setvbuf(pFile, NULL, _IOFBF, 1 << 16);
	unsigned n = 0;
	for (const struct gcov_info* const* p = __start_nolf2_gcov; p != __stop_nolf2_gcov; ++p, ++n)
		__gcov_info_to_gcda(*p, WriteName, Write, Allocate, pFile);
	fclose(pFile);
	nolf2_log("profile: %u files written", n);
}
