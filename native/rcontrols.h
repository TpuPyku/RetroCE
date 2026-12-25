// rcontrols.h - RetroCE's own code, MIT licence (LICENSE-MIT): what the player's hands mean (pure, test_retroce). The
// NES and Mega Drive pads' buttons from the USB gamepads (rpad), the touch bars beside the picture (no steering wheel, no wheel keys: the game is the back seats',
// the user 2026-12-20); the gate (the passengers' question); the lists' cursor (the ROMs, the pause menu); the frame pacing; the sound's ring.
#ifndef RCONTROLS_H
#define RCONTROLS_H

#include "rpad.h"

// ---- the NES pad (QuickNES's joypad bits)
enum {
    NES_A = 1, NES_B = 2, NES_SELECT = 4, NES_START = 8, NES_UP = 0x10, NES_DOWN = 0x20, NES_LEFT = 0x40,
    NES_RIGHT = 0x80
};

// The gamepad's buttons for each NES one (masks of VPadState.buttons). The defaults - the user's PXN-9613 (HID
// numbers): A 1 and 4, B 2 and 5, Select 11, Start 12, the menu Home (the consumer key) and 13. RetroCE.ini:
// pad_a=1,4 pad_b=2,5 pad_select=11 pad_start=12 pad_menu=home,13
struct PadMap {
    unsigned long a, b, select, start, menu;
    // the Mega Drive's (6 buttons; RetroCE.ini md_a=1 md_b=2 md_c=5 md_x=4 md_y=7 md_z=8 md_mode=11 md_start=12; an
    // ini without md_start: pad_start's)
    unsigned long mdA, mdB, mdC, mdX, mdY, mdZ, mdMode, mdStart;
};
void          PadMapDefaults(PadMap* m);
unsigned long ButtonMask(const char* list);   // "1,4" -> bits 0 and 3 (1..31); "home" - RPAD_HOME; 0 - none valid
enum { kStickDead = 64 };                     // of 127: the stick's travel before it counts as the d-pad
int NesOfPad(const PadMap& m, const RPadState& s, bool* menu);

// ---- the Mega Drive pad (PicoDrive's bits, md/mdrun.h); Master System / Game Gear: B - button 1, C - button 2
enum {
    PMD_UP = 1, PMD_DOWN = 2, PMD_LEFT = 4, PMD_RIGHT = 8, PMD_B = 0x10, PMD_C = 0x20, PMD_A = 0x40, PMD_START = 0x80,
    PMD_Z = 0x100, PMD_Y = 0x200, PMD_X = 0x400, PMD_MODE = 0x800
};
int MdOfPad(const PadMap& m, const RPadState& s, bool* menu);
int MdOfNes(int nes);

// The players: the attached pads in slot order (on: per slot) - one left in slot 2 is player 1. slots: the slot of
// each player; the players' count
int PadPlayers(const bool* on, int nslots, int* slots);   // the touch bars' and the PC keyboard's NES bits as the Mega Drive's: «Выбор» is C
// A button down when the pad came (the PXN-9613 on the PC reported its Home held at rest in one of its modes) counts
// only once it was let go: stuck - those still down since the attach (set it to the first report's buttons)
unsigned long Unstuck(unsigned long* stuck, unsigned long buttons);

// ---- the touch bars: the picture in the middle (x0, w); left: «Меню», up, left|right (halves), down; right:
// «Старт», «Выбор», B, A - four rows each. Held while touched (one finger: CE has no multi-touch).
enum { kBarRows = 4 };
int  BarRow(int y, int screenH);   // 0..3
int  TouchNes(int x, int y, int x0, int w, int screenW, int screenH, bool* menu);

// ---- the gate: the passengers' question (the user 2026-12-20: the game is for the back seats, driving too - no
// speed; the screen asks with the safety text each time it is shown); only «Да» lets it go, a second later.
enum Gate { GATE_PLAY, GATE_ASK };
enum { kResumeMs = 1000 };
struct GateState { Gate gate; int playMs; bool confirmed; };
void GateInit(GateState* s);
void GateAnswer(GateState* s, bool yes);
bool GateStep(GateState* s, int dtMs);   // true - the game runs this step

// ---- a list's cursor: the pad's d-pad steps it (a press, then repeats while held), A / Start choose, B / the menu
// key go back. Edges of the NES bits (now against the last frame's).
enum ListMove { LIST_NONE, LIST_UP, LIST_DOWN, LIST_CHOOSE, LIST_BACK, LIST_LEFT, LIST_RIGHT };
enum { kRepeatFirstMs = 400, kRepeatMs = 120 };
struct ListKeys { int last; int heldMs; };
ListMove ListStep(ListKeys* k, int nes, bool menuKey, int dtMs);
int      ListMoveSel(int sel, int n, ListMove m);    // the new cursor (wraps round)
int      ListTop(int sel, int n, int rows, int top);  // the first row shown keeping sel on the page

// ---- the frame pacing: NES frames at 60.0988 / s from the clock. owedUs: the time not yet run; out: frames to run
// now (at most kMaxCatchUp, the rest dropped - a slow unit runs slower rather than in bursts).
enum { kFrameUs = 16639, kMaxCatchUp = 3 };   // (the NES; the Mega Drive's PAL games: 20000)
int FramesDue(unsigned long* owedUs, unsigned long dtMs, unsigned long frameUs);

// ---- the sound's ring: the game's frames in, the sound card's thread out (under its lock); full - the oldest
// dropped, empty - silence (a slow frame)
enum { kRingLen = 4096 };   // ~185 ms at 22 050 Hz (a power of two)
struct SRing { short s[kRingLen]; unsigned head, tail; };
void SRingInit(SRing* r);
int  SRingCount(const SRing* r);
void SRingPut(SRing* r, const short* in, int n);
int  SRingTake(SRing* r, short* out, int n);   // the samples taken (the rest of out: zeros)

// ---- the picture: the NES's 256 x 224 (the 8 overscan rows top and bottom cut) as 4:3 the full height, centred;
// aspect: the unit's wide pixels (measured 2026-12-18: a pixel's width : height = 459 : 415)
void PictureRect(int screenW, int screenH, bool aspect, int* x0, int* w);

// ---- the settings: "key=value" lines (RetroCE.ini); false (out "") - not there
bool IniValue(const char* text, const char* key, char* out, int cap);
bool IniSet(char* text, int cap, const char* key, const char* value);   // its line replaced, else added; false: full

// ---- the ROMs: a file name (lower case) a core takes - .nes (RetroCE.exe); .md .bin .gen .smd .sms .gg (RetroMD.exe)
bool IsRomName(const char* lowerName);
bool IsSegaRom(const char* lowerName);

#endif
