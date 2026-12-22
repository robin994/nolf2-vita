/* mmreg.h / mmsystem.h wave formats for the Vita build: the RIFF WAVE
 * format headers, with their documented layout (byte-packed, as in the
 * Windows SDK, because they are read from .wav files as they are). */
#ifndef NOLF2_VITA_MMREG_H
#define NOLF2_VITA_MMREG_H

#include <windows.h>

#define WAVE_FORMAT_PCM       1
#define WAVE_FORMAT_ADPCM     2
#define WAVE_FORMAT_IMA_ADPCM 0x0011
#define WAVE_FORMAT_MPEGLAYER3 0x0055
#define WAVE_MAPPER           ((UINT)-1)
#ifndef MAKEFOURCC
#define MAKEFOURCC(c0, c1, c2, c3) \
	((DWORD)(BYTE)(c0) | ((DWORD)(BYTE)(c1) << 8) | \
	 ((DWORD)(BYTE)(c2) << 16) | ((DWORD)(BYTE)(c3) << 24))
#endif
#define mmioFOURCC(w, x, y, z) MAKEFOURCC(w, x, y, z)

#pragma pack(push, 1)
typedef struct waveformat_tag {
	WORD  wFormatTag;
	WORD  nChannels;
	DWORD nSamplesPerSec;
	DWORD nAvgBytesPerSec;
	WORD  nBlockAlign;
} WAVEFORMAT, *PWAVEFORMAT, *LPWAVEFORMAT;

typedef struct pcmwaveformat_tag {
	WAVEFORMAT wf;
	WORD       wBitsPerSample;
} PCMWAVEFORMAT, *PPCMWAVEFORMAT, *LPPCMWAVEFORMAT;

typedef struct tWAVEFORMATEX {
	WORD  wFormatTag;
	WORD  nChannels;
	DWORD nSamplesPerSec;
	DWORD nAvgBytesPerSec;
	WORD  nBlockAlign;
	WORD  wBitsPerSample;
	WORD  cbSize;
} WAVEFORMATEX, *PWAVEFORMATEX, *LPWAVEFORMATEX;
typedef const WAVEFORMATEX *LPCWAVEFORMATEX;
#pragma pack(pop)

#ifdef __cplusplus
/* The sizes the file formats need: a wrong one would misread every .wav. */
static_assert(sizeof(WAVEFORMAT) == 14, "WAVEFORMAT");
static_assert(sizeof(PCMWAVEFORMAT) == 16, "PCMWAVEFORMAT");
static_assert(sizeof(WAVEFORMATEX) == 18, "WAVEFORMATEX");
#endif

#endif /* NOLF2_VITA_MMREG_H */
