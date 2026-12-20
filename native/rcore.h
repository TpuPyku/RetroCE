// rcore.h - RetroCE's own code, MIT licence (LICENSE-MIT). The emulator behind the window (retroce.cpp): one system
// per program - RetroCE.exe the NES (rcore_nes.cpp: QuickNES, GPL), RetroMD.exe the Sega consoles (rcore_md.cpp:
// PicoDrive, its non-commercial licence). Two programs, not one, because the two cores' licences do not mix.
#ifndef RCORE_H
#define RCORE_H

#include "rcontrols.h"

enum { kCoreRate = 22050 };   // the sound: 16-bit mono

// the last drawn frame: its visible w x h rows, pitch bytes apart; 8-bit palette indices (pal: 0x00RRGGBB of
// each) or RGB565 (pal NULL)
struct CorePic { const void* px; long pitch; int w, h; const unsigned long* pal; };

bool CoreOpen(const wchar_t* path, char* err, int errCap);
void CoreClose();
bool CoreOpened();
int  CoreFrameUs();                                  // a frame's time (60 Hz, a PAL game's 50 Hz)
void CoreFrame(int pad1, int pad2, bool draw);       // the system's pad bits (CorePad)
bool CorePicture(CorePic* p);                        // false: none drawn yet
int  CoreSamples(short* out, int cap);
void CoreReset();
bool CoreHasBattery();
bool CoreSaveBattery(const wchar_t* base);
void CoreLoadBattery(const wchar_t* base);
bool CoreSaveState(const wchar_t* base);
bool CoreLoadState(const wchar_t* base);
bool CoreHasState(const wchar_t* base);

int            CorePad(const PadMap& m, const RPadState& s, bool* menu);   // a gamepad as the system's pad bits
int            CoreOfNes(int nes);                   // the touch bars' / the keyboard's NES bits as the system's
const wchar_t* CoreSelectName();                     // the touch bar's «Выбор» (NES) / «C» (Mega Drive)
void           CoreSettings(const char* ini);        // the system's own settings from RetroCE.ini

#endif
