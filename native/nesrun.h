// nesrun.h - RetroCE: the NES (QuickNES's Nes_Emu) behind plain functions: a ROM from a file, a frame with the pad,
// its picture (palette indices and the 64-colour table as 0x00RRGGBB) and its sound (16-bit mono at kNesRate), the
// cartridge's battery memory and one saved state per game in files.
#ifndef NESRUN_H
#define NESRUN_H

enum { kNesRate = 22050, kNesW = 256, kNesH = 240, kNesTop = 8, kNesRows = 224, kNesMaxRom = 4 * 1024 * 1024 };

bool NesOpen(const wchar_t* path, char* err, int errCap);   // false: err says why (no file, too big, the core's word)
void NesClose();
bool NesOpened();
void NesFrame(int pad, int pad2, bool draw);   // one frame, the two players' pads (draw false: the picture skipped - a slow unit catching up)
// The picture of the last drawn frame: the rows' palette indices (pitch apart, 256 wide, kNesH rows from the top)
// and the 0x00RRGGBB of each index; NULL - none drawn yet
const unsigned char* NesPixels(long* pitch, const unsigned long** rgb);
int  NesSamples(short* out, int cap);   // the frame's sound
void NesReset();

// Files beside each other: the battery memory <base>.sav (when the cartridge has it), the state <base>.st0
bool NesHasBattery();
bool NesSaveBattery(const wchar_t* base);   // only when it changed since the last save or load
void NesLoadBattery(const wchar_t* base);
bool NesSaveState(const wchar_t* base);
bool NesLoadState(const wchar_t* base);
bool NesHasState(const wchar_t* base);

#endif
