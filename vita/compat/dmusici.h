/* dmusici.h for the Vita build: the DirectMusic names that the engine's
 * portable sound code holds (pointers in CSoundMgr's interface). The Vita has
 * no DirectMusic: the game's music goes through the engine's own
 * ILTDirectMusicMgr, reimplemented on the Vita as a segment player
 * (docs/PORT_PLAN.md, "Musica", risk R2), so the interfaces are declared
 * only. */
#ifndef NOLF2_VITA_DMUSICI_H
#define NOLF2_VITA_DMUSICI_H

#include <dsound.h>

#ifdef __cplusplus
struct IDirectMusic;
struct IDirectMusic8;
struct IDirectMusicPerformance;
struct IDirectMusicPerformance8;
struct IDirectMusicSegment;
struct IDirectMusicSegment8;
struct IDirectMusicSegmentState;
struct IDirectMusicSegmentState8;
struct IDirectMusicLoader;
struct IDirectMusicLoader8;
struct IDirectMusicAudioPath;
struct IDirectMusicAudioPath8;
#endif

#endif /* NOLF2_VITA_DMUSICI_H */
