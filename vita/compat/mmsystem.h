/* mmsystem.h for the Vita build: the wave formats (mmreg.h) and the RIFF file
 * reader of winmm that the sound driver uses
 * (vita/platform/sound/mmio_vita.cpp). Timing is in windows.h (timeGetTime). */
#pragma once
#include <mmreg.h>

typedef UINT  MMRESULT;
typedef DWORD FOURCC;
typedef struct nolf2_mmio *HMMIO;

#define MMSYSERR_NOERROR     0
#define MMSYSERR_ERROR       1
#define MMSYSERR_INVALHANDLE 5
#define MMSYSERR_NODRIVER    6
#define MMSYSERR_NOMEM       7
#define MMIOERR_OUTOFMEMORY   258
#define MMIOERR_CANNOTOPEN    259
#define MMIOERR_CANNOTREAD    261
#define MMIOERR_CANNOTSEEK    263
#define MMIOERR_CHUNKNOTFOUND 265
#define MMIOERR_INVALIDFILE   272

#define MMIO_READ       0
#define MMIO_ALLOCBUF   0x00010000
#define MMIO_FINDCHUNK  0x0010
#define FOURCC_RIFF     mmioFOURCC('R', 'I', 'F', 'F')
#define FOURCC_LIST     mmioFOURCC('L', 'I', 'S', 'T')

typedef struct {
	FOURCC ckid;
	DWORD  cksize;
	FOURCC fccType;
	DWORD  dwDataOffset, dwFlags;
} MMCKINFO, *LPMMCKINFO;

typedef struct {
	DWORD dwFlags;
	char *pchBuffer, *pchNext, *pchEndRead;
} MMIOINFO, *LPMMIOINFO;

#ifdef __cplusplus
extern "C" {
#endif
HMMIO    mmioOpen(LPSTR pszName, LPMMIOINFO pInfo, DWORD fdwOpen);
MMRESULT mmioClose(HMMIO h, UINT fuClose);
LONG     mmioSeek(HMMIO h, LONG lOffset, int iOrigin);
LONG     mmioRead(HMMIO h, char *p, LONG n);
MMRESULT mmioDescend(HMMIO h, LPMMCKINFO p, const MMCKINFO *pParent, UINT fuDescend);
MMRESULT mmioAscend(HMMIO h, LPMMCKINFO p, UINT fuAscend);
MMRESULT mmioGetInfo(HMMIO h, LPMMIOINFO p, UINT fu);
MMRESULT mmioSetInfo(HMMIO h, const MMIOINFO *p, UINT fu);
MMRESULT mmioAdvance(HMMIO h, LPMMIOINFO p, UINT fu);
#ifdef __cplusplus
}
#endif
