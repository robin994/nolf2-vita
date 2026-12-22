/* dsound.h for the Vita build: the part of DirectSound 8 that the game's
 * sound driver uses (src/Engine/snddrv/s_dx8.cpp), implemented by the port's
 * software mixer (vita/platform/sound/dsound_mixer.cpp). Written from the
 * documented interface; methods nobody calls are left out, since an object
 * is only ever made and used inside the eboot. */
#ifndef NOLF2_VITA_DSOUND_H
#define NOLF2_VITA_DSOUND_H

#include <windows.h>
#include <mmreg.h>

#ifdef __cplusplus
struct IDirectSound8;
struct IDirectSoundBuffer8;
struct IDirectSound3DBuffer;
struct IDirectSound3DListener;
typedef IDirectSound8           IDirectSound;
typedef IDirectSoundBuffer8     IDirectSoundBuffer;
typedef IDirectSound           *LPDIRECTSOUND;
typedef IDirectSound8          *LPDIRECTSOUND8;
typedef IDirectSoundBuffer     *LPDIRECTSOUNDBUFFER;
typedef IDirectSoundBuffer8    *LPDIRECTSOUNDBUFFER8;
typedef IDirectSound3DBuffer   *LPDIRECTSOUND3DBUFFER,   *LPDIRECTSOUND3DBUFFER8;
typedef IDirectSound3DListener *LPDIRECTSOUND3DLISTENER, *LPDIRECTSOUND3DLISTENER8;

#define DS_OK                     S_OK
#define DSERR_ALLOCATED           ((HRESULT)0x8878000AL)
#define DSERR_CONTROLUNAVAIL      ((HRESULT)0x8878001EL)
#define DSERR_INVALIDPARAM        E_INVALIDARG
#define DSERR_INVALIDCALL         ((HRESULT)0x88780032L)
#define DSERR_GENERIC             ((HRESULT)0x80004005L)
#define DSERR_PRIOLEVELNEEDED     ((HRESULT)0x88780046L)
#define DSERR_OUTOFMEMORY         E_OUTOFMEMORY
#define DSERR_BADFORMAT           ((HRESULT)0x88780064L)
#define DSERR_UNSUPPORTED         E_NOTIMPL
#define DSERR_NODRIVER            ((HRESULT)0x88780078L)
#define DSERR_ALREADYINITIALIZED  ((HRESULT)0x88780082L)
#define DSERR_NOAGGREGATION       CLASS_E_NOAGGREGATION
#define DSERR_BUFFERLOST          ((HRESULT)0x88780096L)
#define DSERR_OTHERAPPHASPRIO     ((HRESULT)0x887800A0L)
#define DSERR_UNINITIALIZED       ((HRESULT)0x887800AAL)
#define DSERR_NOINTERFACE         E_NOINTERFACE

#define DSBCAPS_PRIMARYBUFFER       0x00000001
#define DSBCAPS_STATIC              0x00000002
#define DSBCAPS_LOCHARDWARE         0x00000004
#define DSBCAPS_LOCSOFTWARE         0x00000008
#define DSBCAPS_CTRL3D              0x00000010
#define DSBCAPS_CTRLFREQUENCY       0x00000020
#define DSBCAPS_CTRLPAN             0x00000040
#define DSBCAPS_CTRLVOLUME          0x00000080
#define DSBCAPS_CTRLFX              0x00000200
#define DSBCAPS_MUTE3DATMAXDISTANCE 0x00020000

#define DSBPLAY_LOOPING       1
#define DSBSTATUS_PLAYING     1
#define DSBSTATUS_BUFFERLOST  2
#define DSBSTATUS_LOOPING     4
#define DSSCL_PRIORITY        2
#define DSBVOLUME_MIN         (-10000)
#define DSBVOLUME_MAX         0
#define DSBPAN_LEFT           (-10000)
#define DSBPAN_CENTER         0
#define DSBPAN_RIGHT          10000
#define DSBSIZE_FX_MIN        150
#define DS3D_IMMEDIATE        0
#define DS3D_MINDOPPLERFACTOR 0.0f
#define DS3D_MAXDOPPLERFACTOR 10.0f

typedef struct _DSCAPS {
	DWORD dwSize, dwFlags;
	DWORD dwMaxHwMixingStaticBuffers, dwMaxHwMixingStreamingBuffers;
	DWORD dwMaxHw3DAllBuffers;
} DSCAPS, *LPDSCAPS;

typedef struct _DSBUFFERDESC {
	DWORD          dwSize, dwFlags, dwBufferBytes, dwReserved;
	LPWAVEFORMATEX lpwfxFormat;
	GUID           guid3DAlgorithm;
} DSBUFFERDESC, *LPDSBUFFERDESC;
typedef const DSBUFFERDESC *LPCDSBUFFERDESC;

struct IDirectSound8 : public IUnknown
{
	STDMETHOD(CreateSoundBuffer)(LPCDSBUFFERDESC pDesc, LPDIRECTSOUNDBUFFER *ppBuffer, LPUNKNOWN pOuter) PURE;
	STDMETHOD(GetCaps)(LPDSCAPS pCaps) PURE;
	STDMETHOD(SetCooperativeLevel)(HWND hWnd, DWORD dwLevel) PURE;
	STDMETHOD(Initialize)(const GUID *pDevice) PURE;
};

struct IDirectSoundBuffer8 : public IUnknown
{
	STDMETHOD(GetCurrentPosition)(LPDWORD pdwPlay, LPDWORD pdwWrite) PURE;
	STDMETHOD(GetVolume)(LONG *plVolume) PURE;
	STDMETHOD(GetPan)(LONG *plPan) PURE;
	STDMETHOD(GetFrequency)(LPDWORD pdwFrequency) PURE;
	STDMETHOD(GetStatus)(LPDWORD pdwStatus) PURE;
	STDMETHOD(Lock)(DWORD dwOffset, DWORD dwBytes, LPVOID *ppAudio1, LPDWORD pdwBytes1,
		LPVOID *ppAudio2, LPDWORD pdwBytes2, DWORD dwFlags) PURE;
	STDMETHOD(Play)(DWORD dwReserved, DWORD dwPriority, DWORD dwFlags) PURE;
	STDMETHOD(SetCurrentPosition)(DWORD dwPosition) PURE;
	STDMETHOD(SetFormat)(LPCWAVEFORMATEX pFormat) PURE;
	STDMETHOD(SetVolume)(LONG lVolume) PURE;
	STDMETHOD(SetPan)(LONG lPan) PURE;
	STDMETHOD(SetFrequency)(DWORD dwFrequency) PURE;
	STDMETHOD(Stop)() PURE;
	STDMETHOD(Unlock)(LPVOID pAudio1, DWORD dwBytes1, LPVOID pAudio2, DWORD dwBytes2) PURE;
	STDMETHOD(Restore)() PURE;
	/* Effects: none, as a card's driver may answer */
	STDMETHOD(SetFX)(DWORD, struct _DSEFFECTDESC *, LPDWORD) { return DSERR_CONTROLUNAVAIL; }
	STDMETHOD(GetObjectInPath)(REFGUID, DWORD, REFGUID, LPVOID *ppv) { *ppv = NULL; return DSERR_CONTROLUNAVAIL; }
};
typedef struct _DSEFFECTDESC { DWORD dwSize, dwFlags; GUID guidDSFXClass; DWORD_PTR dwReserved1, dwReserved2; } DSEFFECTDESC;

struct IDirectSound3DBuffer : public IUnknown
{
	STDMETHOD(SetConeOrientation)(float x, float y, float z, DWORD dwApply) PURE;
	STDMETHOD(SetMaxDistance)(float f, DWORD dwApply) PURE;
	STDMETHOD(SetMinDistance)(float f, DWORD dwApply) PURE;
	STDMETHOD(SetPosition)(float x, float y, float z, DWORD dwApply) PURE;
	STDMETHOD(SetVelocity)(float x, float y, float z, DWORD dwApply) PURE;
};

struct IDirectSound3DListener : public IUnknown
{
	STDMETHOD(SetDopplerFactor)(float f, DWORD dwApply) PURE;
	STDMETHOD(SetOrientation)(float xFront, float yFront, float zFront, float xTop, float yTop, float zTop, DWORD dwApply) PURE;
	STDMETHOD(SetPosition)(float x, float y, float z, DWORD dwApply) PURE;
	STDMETHOD(SetVelocity)(float x, float y, float z, DWORD dwApply) PURE;
};

/* dsprops: EAX's way in. The mixer has no property set (E_NOINTERFACE), as a
 * PC's sound card without EAX. */
#define KSPROPERTY_SUPPORT_GET 1
#define KSPROPERTY_SUPPORT_SET 2
struct IKsPropertySet : public IUnknown
{
	STDMETHOD(Get)(REFGUID set, ULONG nId, LPVOID pInstance, ULONG nInstance, LPVOID pData, ULONG nData, ULONG *pnReturned) PURE;
	STDMETHOD(Set)(REFGUID set, ULONG nId, LPVOID pInstance, ULONG nInstance, LPVOID pData, ULONG nData) PURE;
	STDMETHOD(QuerySupport)(REFGUID set, ULONG nId, ULONG *pnSupport) PURE;
};
typedef IKsPropertySet *LPKSPROPERTYSET;

extern const GUID CLSID_DirectSound8, IID_IDirectSound8, IID_IDirectSoundBuffer8;
extern const GUID IID_IDirectSound3DBuffer, IID_IDirectSound3DListener, IID_IKsPropertySet;
extern const GUID DS3DALG_DEFAULT, DS3DALG_HRTF_FULL;

/* COM, as far as the driver needs it */
#define CLSCTX_INPROC_SERVER 1
HRESULT CoCreateInstance(REFGUID clsid, LPUNKNOWN pOuter, DWORD dwContext, REFIID riid, LPVOID *ppv);
#endif

#endif /* NOLF2_VITA_DSOUND_H */
