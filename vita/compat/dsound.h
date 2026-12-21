/* dsound.h for the Vita build: the DirectSound names that the engine's
 * portable sound code holds (pointers in CSoundMgr's interface). The Vita has
 * no DirectSound: its sound driver is a software mixer on sceAudioOut
 * (docs/PORT_PLAN.md, "Suono"), so the interfaces are declared only. */
#ifndef NOLF2_VITA_DSOUND_H
#define NOLF2_VITA_DSOUND_H

#include <windows.h>
#include <mmreg.h>

#ifdef __cplusplus
struct IDirectSound;
struct IDirectSound8;
struct IDirectSoundBuffer;
struct IDirectSoundBuffer8;
struct IDirectSound3DBuffer;
struct IDirectSound3DListener;
typedef IDirectSound           *LPDIRECTSOUND;
typedef IDirectSound8          *LPDIRECTSOUND8;
typedef IDirectSoundBuffer     *LPDIRECTSOUNDBUFFER;
typedef IDirectSoundBuffer8    *LPDIRECTSOUNDBUFFER8;
typedef IDirectSound3DBuffer   *LPDIRECTSOUND3DBUFFER;
typedef IDirectSound3DListener *LPDIRECTSOUND3DLISTENER;
#endif

#endif /* NOLF2_VITA_DSOUND_H */
