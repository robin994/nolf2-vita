/* <dmusici.h> for the Vita build: the part of DirectMusic 8 that the engine's
 * music manager and loader use (ltdirectmusic_impl.cpp, ltdirectmusicloader.cpp).
 * vita/platform/sound/dmusic_vita.cpp implements it. The names and the
 * methods are DirectMusic's; the interfaces keep only what is called. */
#ifndef NOLF2_VITA_DMUSICI_H
#define NOLF2_VITA_DMUSICI_H

#include <dsound.h>

#ifdef __cplusplus

#define REFCLSID       const CLSID &
#define CLSCTX_INPROC  CLSCTX_INPROC_SERVER

typedef long          MUSIC_TIME;
typedef LONGLONG      REFERENCE_TIME;

#define DMUS_MAX_NAME      64
#define DMUS_MAX_CATEGORY  64
#define DMUS_MAX_FILENAME  MAX_PATH

/* PlaySegment's and Stop's flags */
#define DMUS_SEGF_REFTIME          (1 << 6)
#define DMUS_SEGF_SECONDARY        (1 << 7)
#define DMUS_SEGF_QUEUE            (1 << 8)
#define DMUS_SEGF_CONTROL          (1 << 9)
#define DMUS_SEGF_AFTERPREPARETIME (1 << 10)
#define DMUS_SEGF_GRID             (1 << 11)
#define DMUS_SEGF_BEAT             (1 << 12)
#define DMUS_SEGF_MEASURE          (1 << 13)
#define DMUS_SEGF_DEFAULT          (1 << 14)
#define DMUS_SEGF_NOINVALIDATE     (1 << 15)
#define DMUS_SEGF_SEGMENTEND       (1 << 21)
#define DMUS_SEGF_MARKER           (1 << 22)

#define DMUS_NOTIFICATION_SEGSTART     0
#define DMUS_NOTIFICATION_SEGEND       1
#define DMUS_NOTIFICATION_SEGALMOSTEND 2
#define DMUS_NOTIFICATION_SEGLOOP      3
#define DMUS_NOTIFICATION_SEGABORT     4

#define DMUS_OBJ_OBJECT   (1 << 0)
#define DMUS_OBJ_CLASS    (1 << 1)
#define DMUS_OBJ_NAME     (1 << 2)
#define DMUS_OBJ_FILENAME (1 << 4)
#define DMUS_OBJ_FULLPATH (1 << 5)
#define DMUS_OBJ_MEMORY   (1 << 10)

#define DMUS_E_LOADER_NOFILENAME ((HRESULT)0x88781186L)
#define DMUS_E_LOADER_FAILEDOPEN ((HRESULT)0x88781185L)
#define DMUS_E_CANNOTREAD        ((HRESULT)0x88781162L)
#define DMUS_E_OUT_OF_RANGE      ((HRESULT)0x88781164L)

#define DMUS_APATH_DYNAMIC_STEREO 8
#define DMUS_PCHANNEL_ALL         0xFFFFFFFB
#define DMUS_PATH_BUFFER          0x6000
#define DMUS_AUDIOF_ALL           0x3f

typedef struct _DMUS_AUDIOPARAMS {
	DWORD dwSize;
	BOOL  fInitNow;
	DWORD dwValidData, dwFeatures, dwVoices, dwSampleRate;
	CLSID clsidDefaultSynth;
} DMUS_AUDIOPARAMS;
typedef struct _DMUS_PORTPARAMS8 {
	DWORD dwSize, dwValidParams, dwVoices, dwChannelGroups, dwAudioChannels, dwSampleRate, dwEffectFlags;
	BOOL  fShare;
	DWORD dwFeatures;
} DMUS_PORTPARAMS;

typedef struct _DMUS_OBJECTDESC {
	DWORD          dwSize, dwValidData;
	GUID           guidObject;
	CLSID          guidClass;
	ULONGLONG      ftDate;
	WCHAR          wszName[DMUS_MAX_NAME];
	WCHAR          wszCategory[DMUS_MAX_CATEGORY];
	WCHAR          wszFileName[DMUS_MAX_FILENAME];
	LONGLONG       llMemLength;
	LPBYTE         pbMemData;
	struct IStream *pStream;
} DMUS_OBJECTDESC, *LPDMUS_OBJECTDESC;

typedef struct _DMUS_PMSG {
	DWORD     dwSize;
	IUnknown *punkUser;
} DMUS_PMSG;
typedef struct _DMUS_NOTIFICATION_PMSG : public DMUS_PMSG {
	GUID  guidNotificationType;
	DWORD dwNotificationOption;
} DMUS_NOTIFICATION_PMSG;

/* --- OLE's streams */

typedef union _ULARGE_INTEGER { struct { DWORD LowPart, HighPart; }; ULONGLONG QuadPart; } ULARGE_INTEGER;
typedef struct tagSTATSTG { ULARGE_INTEGER cbSize; } STATSTG;
#define STREAM_SEEK_SET 0
#define STREAM_SEEK_CUR 1
#define STREAM_SEEK_END 2

struct IStream : public IUnknown
{
	STDMETHOD(Read)(void *pv, ULONG cb, ULONG *pcbRead) PURE;
	STDMETHOD(Write)(const void *pv, ULONG cb, ULONG *pcbWritten) PURE;
	STDMETHOD(Seek)(LARGE_INTEGER nMove, unsigned long dwOrigin, ULARGE_INTEGER *pnNew) PURE;
	STDMETHOD(SetSize)(ULARGE_INTEGER n) PURE;
	STDMETHOD(CopyTo)(IStream *p, ULARGE_INTEGER cb, ULARGE_INTEGER *pcbRead, ULARGE_INTEGER *pcbWritten) PURE;
	STDMETHOD(Commit)(unsigned long dwFlags) PURE;
	STDMETHOD(Revert)() PURE;
	STDMETHOD(LockRegion)(ULARGE_INTEGER nOffset, ULARGE_INTEGER cb, unsigned long dwType) PURE;
	STDMETHOD(UnlockRegion)(ULARGE_INTEGER nOffset, ULARGE_INTEGER cb, unsigned long dwType) PURE;
	STDMETHOD(Stat)(STATSTG *p, unsigned long dwFlag) PURE;
	STDMETHOD(Clone)(IStream **pp) PURE;
};
struct IPersistStream : public IUnknown
{
	STDMETHOD(Load)(IStream *p) PURE;
};

/* --- DirectMusic's interfaces */

struct IDirectMusicPerformance8;
struct IDirectMusicSegment8;

struct IDirectMusic : public IUnknown {};
typedef IDirectMusic IDirectMusic8;

struct IDirectMusicObject : public IUnknown
{
	STDMETHOD(GetDescriptor)(LPDMUS_OBJECTDESC p) PURE;
};
typedef IDirectMusicObject IDirectMusicObject8;

struct IDirectMusicLoader : public IUnknown
{
	STDMETHOD(GetObject)(LPDMUS_OBJECTDESC p, REFIID riid, LPVOID *ppv) PURE;
	STDMETHOD(SetObject)(LPDMUS_OBJECTDESC p) PURE;
	STDMETHOD(SetSearchDirectory)(REFGUID rguidClass, WCHAR *pwzPath, BOOL fClear) PURE;
	STDMETHOD(ScanDirectory)(REFGUID rguidClass, WCHAR *pwzExtension, WCHAR *pwzCache) PURE;
	STDMETHOD(CacheObject)(IDirectMusicObject *p) PURE;
	STDMETHOD(ReleaseObject)(IDirectMusicObject *p) PURE;
	STDMETHOD(ClearCache)(REFGUID rguidClass) PURE;
	STDMETHOD(EnableCache)(REFGUID rguidClass, BOOL fEnable) PURE;
	STDMETHOD(EnumObject)(REFGUID rguidClass, DWORD dwIndex, LPDMUS_OBJECTDESC p) PURE;
};
struct IDirectMusicLoader8 : public IDirectMusicLoader
{
	STDMETHOD_(void, CollectGarbage)() PURE;
	STDMETHOD(ReleaseObjectByUnknown)(IUnknown *p) PURE;
	STDMETHOD(LoadObjectFromFile)(REFGUID rguidClass, REFIID riid, WCHAR *pwzPath, void **ppv) PURE;
};
struct IDirectMusicGetLoader : public IUnknown
{
	STDMETHOD(GetLoader)(IDirectMusicLoader **pp) PURE;
};
typedef IDirectMusicGetLoader IDirectMusicGetLoader8;

struct IDirectMusicSegment : public IUnknown
{
	STDMETHOD(SetStartPoint)(MUSIC_TIME mt) PURE;
	STDMETHOD(SetParam)(REFGUID rguid, DWORD dwGroups, DWORD dwIndex, MUSIC_TIME mt, void *p) PURE;
	STDMETHOD(Download)(IUnknown *pPerformance) PURE;
	STDMETHOD(Unload)(IUnknown *pPerformance) PURE;
};
struct IDirectMusicSegment8 : public IDirectMusicSegment {};

struct IDirectMusicSegmentState : public IUnknown
{
	STDMETHOD(GetSegment)(IDirectMusicSegment **pp) PURE;
	STDMETHOD(GetStartPoint)(MUSIC_TIME *pmt) PURE;
};
struct IDirectMusicSegmentState8 : public IDirectMusicSegmentState {};

struct IDirectMusicBand : public IUnknown
{
	STDMETHOD(CreateSegment)(IDirectMusicSegment **pp) PURE;
	STDMETHOD(Download)(IDirectMusicPerformance8 *p) PURE;
	STDMETHOD(Unload)(IDirectMusicPerformance8 *p) PURE;
};
typedef IDirectMusicBand IDirectMusicBand8;

struct IDirectMusicStyle : public IUnknown
{
	STDMETHOD(GetBand)(WCHAR *pwsz, IDirectMusicBand **pp) PURE;
	STDMETHOD(GetMotif)(WCHAR *pwsz, IDirectMusicSegment **pp) PURE;
};
typedef IDirectMusicStyle IDirectMusicStyle8;

struct IDirectMusicCollection : public IUnknown {};
typedef IDirectMusicCollection IDirectMusicCollection8;

struct IDirectMusicAudioPath : public IUnknown
{
	STDMETHOD(GetObjectInPath)(DWORD dwPChannel, DWORD dwStage, DWORD dwBuffer, REFGUID rguid, DWORD dwIndex, REFGUID riid, void **ppv) PURE;
	STDMETHOD(Activate)(BOOL f) PURE;
};
typedef IDirectMusicAudioPath IDirectMusicAudioPath8;

struct IDirectMusicPerformance : public IUnknown {};
struct IDirectMusicPerformance8 : public IDirectMusicPerformance
{
	STDMETHOD(InitAudio)(IDirectMusic **ppDirectMusic, LPDIRECTSOUND *ppDirectSound, HWND hWnd, DWORD dwPathType,
		DWORD dwPChannels, DWORD dwFlags, DMUS_AUDIOPARAMS *pParams) PURE;
	STDMETHOD(CreateStandardAudioPath)(DWORD dwType, DWORD dwPChannels, BOOL fActivate, IDirectMusicAudioPath **pp) PURE;
	STDMETHOD(SetDefaultAudioPath)(IDirectMusicAudioPath *p) PURE;
	STDMETHOD(CloseDown)() PURE;
	STDMETHOD(PlaySegment)(IDirectMusicSegment *p, DWORD dwFlags, LONGLONG nStart, IDirectMusicSegmentState **pp) PURE;
	STDMETHOD(Stop)(IDirectMusicSegment *p, IDirectMusicSegmentState *pState, MUSIC_TIME mt, DWORD dwFlags) PURE;
	STDMETHOD(IsPlaying)(IDirectMusicSegment *p, IDirectMusicSegmentState *pState) PURE;
	STDMETHOD(GetSegmentState)(IDirectMusicSegmentState **pp, MUSIC_TIME mt) PURE;
	STDMETHOD(GetTime)(REFERENCE_TIME *prt, MUSIC_TIME *pmt) PURE;
	STDMETHOD(GetResolvedTime)(REFERENCE_TIME rt, REFERENCE_TIME *prt, DWORD dwFlags) PURE;
	STDMETHOD(ReferenceToMusicTime)(REFERENCE_TIME rt, MUSIC_TIME *pmt) PURE;
	STDMETHOD(SetGlobalParam)(REFGUID rguid, void *p, DWORD n) PURE;
	STDMETHOD(AddNotificationType)(REFGUID rguid) PURE;
	STDMETHOD(SetNotificationHandle)(HANDLE h, REFERENCE_TIME rtMinimum) PURE;
	STDMETHOD(GetNotificationPMsg)(DMUS_NOTIFICATION_PMSG **pp) PURE;
	STDMETHOD(FreePMsg)(DMUS_PMSG *p) PURE;
};

/* The reverb of the control files' REVERB ON (none of the game's) */
typedef struct _DSFXWavesReverb { float fInGain, fReverbMix, fReverbTime, fHighFreqRTRatio; } DSFXWavesReverb, *LPDSFXWavesReverb;
struct IDirectSoundFXWavesReverb8 : public IUnknown
{
	STDMETHOD(SetAllParameters)(const DSFXWavesReverb *p) PURE;
};
typedef IDirectSoundFXWavesReverb8 *LPDIRECTSOUNDFXWAVESREVERB8;

extern const GUID CLSID_DirectMusicPerformance, CLSID_DirectMusicSegment, CLSID_DirectMusicStyle;
extern const GUID CLSID_DirectMusicCollection, CLSID_DirectMusicChordMap, CLSID_DirectSoundWave;
extern const GUID IID_IStream, IID_IPersistStream, IID_IDirectMusicObject8, IID_IDirectMusicLoader8, IID_IDirectMusicGetLoader8;
extern const GUID IID_IDirectMusicPerformance8, IID_IDirectMusicSegment8, IID_IDirectMusicSegmentState8, IID_IDirectMusicStyle8;
extern const GUID IID_IDirectSoundFXWavesReverb8, GUID_DSFX_WAVES_REVERB;
extern const GUID GUID_NULL, GUID_DirectMusicAllTypes, GUID_NOTIFICATION_SEGMENT, GUID_PerfMasterVolume;

/* The port's: tells a CLSID_DirectSoundWave object where its file is, for the
 * player to stream it from there (its Load then reads nothing) */
HRESULT nolf2_wave_set_file(IUnknown *pWave, const char *pszPath, DWORD nPos, DWORD nSize);

/* --- What Windows' C library does with WCHAR (16 bits; the Vita's wchar_t
 * has 32) and the calls around it. File names: 8-bit characters */

inline size_t wcslen(const WCHAR *p) { size_t n = 0; while (p[n]) ++n; return n; }
inline WCHAR *wcscpy(WCHAR *d, const WCHAR *s) { WCHAR *p = d; while ((*p++ = *s++)) {} return d; }
inline WCHAR *wcscat(WCHAR *d, const WCHAR *s) { wcscpy(d + wcslen(d), s); return d; }
inline WCHAR *wcsncpy(WCHAR *d, const WCHAR *s, size_t n)
{
	size_t i = 0;
	for (; i < n && s[i]; ++i) d[i] = s[i];
	for (; i < n; ++i) d[i] = 0;
	return d;
}
inline int wcscmp(const WCHAR *a, const wchar_t *b)
{
	while (*a && (wchar_t)*a == *b) ++a, ++b;
	return (wchar_t)*a < *b ? -1 : (wchar_t)*a > *b;
}
inline size_t wcstombs(char *d, const WCHAR *s, size_t n)
{
	size_t i = 0;
	for (; i < n; ++i)
		if (!(d[i] = (char)s[i]))
			break;
	return i;
}
#define CP_ACP         0
#define MB_PRECOMPOSED 1
inline int MultiByteToWideChar(UINT, DWORD, const char *s, int, WCHAR *d, int n)
{
	int i = 0;
	for (; i < n; ++i)
		if (!(d[i] = (BYTE)s[i]))
			return i + 1;
	return 0;
}

typedef struct _OSVERSIONINFOA { DWORD dwOSVersionInfoSize, dwPlatformId; } OSVERSIONINFO;
#define VER_PLATFORM_WIN32_WINDOWS 1
#define VER_PLATFORM_WIN32_NT      2
inline BOOL GetVersionEx(OSVERSIONINFO *p) { p->dwPlatformId = VER_PLATFORM_WIN32_NT; return TRUE; }

inline BOOL IsBadReadPtr(const void *p, UINT) { return p == NULL; }

/* The music's pause suspends the thread that waits for the performance's
 * notifications: with everything stopped, none arrive */
inline DWORD SuspendThread(HANDLE) { return 0; }
inline DWORD ResumeThread(HANDLE) { return 1; }

#endif /* __cplusplus */

#endif /* NOLF2_VITA_DMUSICI_H */
