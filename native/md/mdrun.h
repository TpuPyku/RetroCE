/* mdrun.h - RetroCE's own code, MIT licence. The Sega Mega Drive / Genesis, Master System and Game Gear
   (PicoDrive's core in md/) behind plain functions: a ROM from a file, a frame with the pads, its picture (RGB565)
   and its sound (16-bit mono at kMdRate), the cartridge's battery memory and one saved state per game in files. */
#ifndef MDRUN_H
#define MDRUN_H

enum { kMdRate = 22050, kMdMaxRom = 8 * 1024 * 1024 };
/* the pad bits (PicoDrive's PicoIn.pad order); Master System / Game Gear: B = button 1, C (or A) = button 2 */
enum { MD_UP = 1, MD_DOWN = 2, MD_LEFT = 4, MD_RIGHT = 8, MD_B = 0x10, MD_C = 0x20, MD_A = 0x40, MD_START = 0x80,
       MD_Z = 0x100, MD_Y = 0x200, MD_X = 0x400, MD_MODE = 0x800 };

/* .md .bin .gen .smd (interleaved) .sms .gg; false: err says why (no file, too big, Mega-CD / 32X / Pico / SVP) */
bool MdOpen(const wchar_t* path, bool sixButton, char* err, int errCap);
void MdClose();
bool MdOpened();
int  MdFrameUs();                              /* 16639 NTSC (60 Hz) / 20000 PAL (50 Hz) for the loaded game */
void MdFrame(int pad1, int pad2, bool draw);   /* one frame; draw false: the picture skipped (catching up) */
/* the last drawn frame: RGB565 rows (pitch bytes apart), its visible w x h (320/256 x 224/240, SMS 256x192 or
   248x192 with the first column blanked, GG 160x144); NULL - none drawn yet */
const unsigned short* MdPixels(int* w, int* h, long* pitch);
int  MdSamples(short* out, int cap);           /* this frame's sound: 16-bit mono at kMdRate */
void MdReset();

/* Files beside each other: the battery memory <base>.srm (when the cartridge has it), the state <base>.st0 */
bool MdHasBattery();                           /* its save RAM in use: written by the game or loaded */
bool MdSaveBattery(const wchar_t* base);       /* only when it changed since the last save or load */
void MdLoadBattery(const wchar_t* base);
bool MdSaveState(const wchar_t* base);
bool MdLoadState(const wchar_t* base);
bool MdHasState(const wchar_t* base);

#endif
