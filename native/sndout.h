// sndout.h - RetroCE's own code, MIT licence (LICENSE-MIT): the sound card (DoomCE's sndout) - waveOut (COREDLL on the unit, winmm on the PC), 16-bit mono at
// kNesRate, a few short buffers kept full by its own thread from the game's ring (rcontrols.h SRing) under a lock.
#ifndef SNDOUT_H
#define SNDOUT_H

#include "rcontrols.h"

void SndOpen(SRing* ring);   // no card: silence, nothing else wrong
void SndClose();
void SndLock();              // around the game's puts into the ring
void SndUnlock();
void SndMute(bool on);       // silence (the ring emptied), the card kept

#endif
