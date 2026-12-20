// rcore_nes.cpp - RetroCE's own code, MIT licence (LICENSE-MIT): rcore.h over the NES (nesrun.h - QuickNES, GPL;
// RetroCE.exe as a whole is under the GPL)
#include "rcore.h"
#include "nesrun.h"

bool CoreOpen(const wchar_t* path, char* err, int errCap) { return NesOpen(path, err, errCap); }
void CoreClose() { NesClose(); }
bool CoreOpened() { return NesOpened(); }
int  CoreFrameUs() { return kFrameUs; }
void CoreFrame(int pad1, int pad2, bool draw) { NesFrame(pad1, pad2, draw); }
int  CoreSamples(short* out, int cap) { return NesSamples(out, cap); }
void CoreReset() { NesReset(); }
bool CoreHasBattery() { return NesHasBattery(); }
bool CoreSaveBattery(const wchar_t* base) { return NesSaveBattery(base); }
void CoreLoadBattery(const wchar_t* base) { NesLoadBattery(base); }
bool CoreSaveState(const wchar_t* base) { return NesSaveState(base); }
bool CoreLoadState(const wchar_t* base) { return NesLoadState(base); }
bool CoreHasState(const wchar_t* base) { return NesHasState(base); }
int  CorePad(const PadMap& m, const RPadState& s, bool* menu) { return NesOfPad(m, s, menu); }
int  CoreOfNes(int nes) { return nes; }
const wchar_t* CoreSelectName() { return L"Выбор"; }
void CoreSettings(const char*) {}

bool CorePicture(CorePic* p)   // the 224 rows shown (the 8 overscan ones top and bottom cut)
{
    const unsigned char* px = NesPixels(&p->pitch, &p->pal);
    if (!px)
        return false;
    p->px = px + kNesTop * p->pitch;
    p->w = kNesW;
    p->h = kNesRows;
    return true;
}
