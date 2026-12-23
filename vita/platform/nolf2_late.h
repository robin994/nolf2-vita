/*
 * nolf2_late.h: MP3 sounds decoded while they already play. A line of speech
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
size_t nolf2_mp3_size(const WAVEFORMATEX* pFormat, const void* pSrc, size_t nSrc, size_t nMost);
/* Decodes nDst bytes (nolf2_mp3_size) to pDst; the source is copied. pOwner is
 * what nolf2_late_end is called with, before the memory goes. Returns a
 * number from 0, or -1 if it can't: nothing is decoded then */
int nolf2_late_start(const void* pOwner, const WAVEFORMATEX* pFormat, const void* pSrc, size_t nSrc, void* pDst, size_t nDst);
/* The sound being decoded to pSrc, nBytes in all, goes to pDst too, until
 * nolf2_late_end(pOwner); either may end first. Returns its number, or -1 if
 * it isn't being decoded (any more), or not that much, or is shared already */
int nolf2_late_share(const void* pOwner, const void* pSrc, size_t nBytes, void* pDst);
/* How many bytes that owner has */
size_t nolf2_late_ready(int n, const void* pOwner);
/* Returns once nBytes from p are there, if p is in a sound being decoded */
void nolf2_late_need(const void* p, size_t nBytes);
void nolf2_late_end(const void* pOwner);

/* The same into an IDirectSoundBuffer, which waits by itself for what isn't there */
bool nolf2_late_sound(void* pBuffer, const WAVEFORMATEX* pFormat, const void* pSrc, size_t nSrc, size_t nDst);
/* The same from the memory another is being decoded to */
bool nolf2_late_sound_share(void* pBuffer, const void* pSrc, size_t nBytes);

#endif /* NOLF2_LATE_H */
