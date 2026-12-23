/*
 * nolf2_read.h: sound files read from the card without stopping the game. The
 * card takes tens of milliseconds for a line of speech, so the game thread
 * reads only what a sound's header is in, and a thread the rest; the sound
 * starts when it is there (CSoundBuffer).
 */
#ifndef NOLF2_READ_H
#define NOLF2_READ_H

/* Reads n bytes at nPos of a file, a game path. From the game thread only */
bool nolf2_read(const char* pFile, unsigned nPos, unsigned n, void* pDst);
/* The same by the thread. Returns a number from 0, or -1 if it can't: nothing
 * is read then */
int nolf2_read_start(const char* pFile, unsigned nPos, unsigned n, void* pDst);
bool nolf2_read_done(int i);
/* Returns once pDst is all there, or if it isn't wanted (bCancel) once nothing
 * writes it any more; the number is free then. False: it couldn't be read */
bool nolf2_read_end(int i, bool bCancel);
/* Makes the thread, with the mixer's */
void nolf2_read_init();

#endif /* NOLF2_READ_H */
