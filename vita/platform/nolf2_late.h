/*
 * nolf2_late.h: MP3 and IMA ADPCM sounds decoded while they already play. A line of speech
 * takes tens of milliseconds to decode whole, so a thread on the core the game
 * leaves free does it, once for who plays it and for the lips that read it, many times faster than it is heard. The
 * samples are the same, by the same code (msacm_vita.cpp).
 */
#ifndef NOLF2_LATE_H
#define NOLF2_LATE_H

#include <mmreg.h>
#include <stddef.h>

/* Makes the thread, with the mixer's: it takes too long for a frame */
void nolf2_late_init();
/* The bytes the sound decodes to, no more than nMost; found without decoding */
size_t nolf2_late_size(const WAVEFORMATEX* pFormat, const void* pSrc, size_t nSrc, size_t nMost);
/* Decodes nDst bytes (nolf2_late_size) to pDst; the source is copied. pOwner is
 * what nolf2_late_end is called with, before the memory goes. Returns a
 * number from 0, or -1 if it can't: nothing is decoded then */
int nolf2_late_start(const void* pOwner, const WAVEFORMATEX* pFormat, const void* pSrc, size_t nSrc, void* pDst, size_t nDst);
/* The number of the sound being decoded to p, or -1 if none is (any more) */
int nolf2_late_find(const void* p);
/* How many bytes that one has */
size_t nolf2_late_ready(int n);
/* Returns once nBytes from p are there, if p is in a sound being decoded */
void nolf2_late_need(const void* p, size_t nBytes);
void nolf2_late_end(const void* pOwner);

/* The same into an IDirectSoundBuffer, which waits by itself for what isn't there */
bool nolf2_late_sound(void* pBuffer, const WAVEFORMATEX* pFormat, const void* pSrc, size_t nSrc, size_t nDst);
/* The IDirectSoundBuffer plays from pSrc, without a copy, until whoever has that
 * memory takes it back, before freeing it (pBlock: where the block starts); what
 * still played from it stops. False: not lent, the samples must be copied */
bool nolf2_sound_lend(void* pBuffer, const void* pSrc, size_t nBytes);
void nolf2_sound_take_back(const void* pBlock);
/* While held it plays without going on, and isn't heard */
void nolf2_sound_hold(void* pBuffer, bool bHold);

#endif /* NOLF2_LATE_H */
