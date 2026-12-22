// The mixer (dsound_mixer.cpp) as the music sees it.
#ifndef NOLF2_MIXER_H
#define NOLF2_MIXER_H

#include <windows.h>

// Starts the mixer's thread, once
bool nolf2_mixer_start(void);

// Called for each block, before the master volume: adds stereo frames, 48 kHz
extern void (*volatile g_pfnNolf2Music)(float* pMix, int nFrames);

// DirectMusic's part of CoCreateInstance (dmusic_vita.cpp)
HRESULT nolf2_dmusic_create(REFGUID clsid, REFIID riid, void** ppv);

#endif
