/* msacm.h for the Vita build: the part of the Audio Compression Manager that
 * the game's sound driver uses (src/Engine/snddrv/s_dx8.cpp). Three "drivers"
 * are always there: PCM, IMA ADPCM and MPEG Layer 3
 * (vita/platform/sound/msacm_vita.cpp). */
#ifndef NOLF2_VITA_MSACM_H
#define NOLF2_VITA_MSACM_H

#include <mmsystem.h>

typedef struct nolf2_acm_driver_id *HACMDRIVERID;
typedef struct nolf2_acm_driver    *HACMDRIVER;
typedef struct nolf2_acm_stream    *HACMSTREAM;

#define ACMERR_NOTPOSSIBLE  512

#define ACM_METRIC_MAX_SIZE_FORMAT       50
#define ACM_FORMATENUMF_WFORMATTAG       0x00010000L
#define ACM_FORMATSUGGESTF_WFORMATTAG    0x00010000L
#define ACM_FORMATSUGGESTF_NCHANNELS     0x00020000L
#define ACM_STREAMOPENF_QUERY            1
#define ACM_STREAMOPENF_NONREALTIME      4
#define ACM_STREAMSIZEF_DESTINATION      1
#define ACM_DRIVERADDF_FUNCTION          3
#define ACM_DRIVERADDF_LOCAL             0

/* mmreg.h's makers, for the driver's choice among several */
#define MM_MICROSOFT          1
#define MM_FRAUNHOFER_IIS     172
#define MM_INTEL              33
#define MM_MSFT_ACM_IMAADPCM  34
#define MM_MSFT_ACM_PCM       38

typedef struct {
	DWORD cbStruct;
	WORD  wMid, wPid;
	DWORD fdwSupport, cFormatTags;
	char  szShortName[32], szLongName[128], szFeatures[512];
} ACMDRIVERDETAILS;

typedef struct {
	DWORD          cbStruct, dwFormatIndex, dwFormatTag, fdwSupport;
	LPWAVEFORMATEX pwfx;
	DWORD          cbwfx;
	char           szFormat[128];
} ACMFORMATDETAILS, *LPACMFORMATDETAILS;

typedef struct {
	DWORD     cbStruct, fdwStatus;
	DWORD_PTR dwUser;
	LPBYTE    pbSrc;
	DWORD     cbSrcLength, cbSrcLengthUsed;
	DWORD_PTR dwSrcUser;
	LPBYTE    pbDst;
	DWORD     cbDstLength, cbDstLengthUsed;
	DWORD_PTR dwDstUser;
	DWORD     dwReservedDriver[10];
} ACMSTREAMHEADER, *LPACMSTREAMHEADER;

typedef BOOL (CALLBACK *ACMDRIVERENUMCB)(HACMDRIVERID, DWORD_PTR, DWORD);
typedef BOOL (CALLBACK *ACMFORMATENUMCB)(HACMDRIVERID, LPACMFORMATDETAILS, DWORD_PTR, DWORD);

#ifdef __cplusplus
extern "C" {
#endif
MMRESULT acmDriverEnum(ACMDRIVERENUMCB pfn, DWORD_PTR dwInstance, DWORD fdwEnum);
MMRESULT acmDriverDetails(HACMDRIVERID hId, ACMDRIVERDETAILS *pDetails, DWORD fdwDetails);
MMRESULT acmDriverAdd(HACMDRIVERID *phId, HMODULE hModule, LPARAM lParam, DWORD dwPriority, DWORD fdwAdd);
MMRESULT acmDriverOpen(HACMDRIVER *ph, HACMDRIVERID hId, DWORD fdwOpen);
MMRESULT acmDriverClose(HACMDRIVER h, DWORD fdwClose);
MMRESULT acmMetrics(HANDLE hObj, UINT uMetric, LPVOID pMetric);
MMRESULT acmFormatEnum(HACMDRIVER h, LPACMFORMATDETAILS pDetails, ACMFORMATENUMCB pfn, DWORD_PTR dwInstance, DWORD fdwEnum);
MMRESULT acmFormatSuggest(HACMDRIVER h, LPWAVEFORMATEX pSrc, LPWAVEFORMATEX pDst, DWORD cbDst, DWORD fdwSuggest);
MMRESULT acmStreamOpen(HACMSTREAM *ph, HACMDRIVER hDriver, LPWAVEFORMATEX pSrc, LPWAVEFORMATEX pDst,
	LPVOID pFilter, DWORD_PTR dwCallback, DWORD_PTR dwInstance, DWORD fdwOpen);
MMRESULT acmStreamClose(HACMSTREAM h, DWORD fdwClose);
MMRESULT acmStreamSize(HACMSTREAM h, DWORD cbInput, LPDWORD pdwOutput, DWORD fdwSize);
MMRESULT acmStreamPrepareHeader(HACMSTREAM h, LPACMSTREAMHEADER p, DWORD fdwPrepare);
MMRESULT acmStreamUnprepareHeader(HACMSTREAM h, LPACMSTREAMHEADER p, DWORD fdwUnprepare);
MMRESULT acmStreamConvert(HACMSTREAM h, LPACMSTREAMHEADER p, DWORD fdwConvert);
#ifdef __cplusplus
}
#endif

#endif /* NOLF2_VITA_MSACM_H */
