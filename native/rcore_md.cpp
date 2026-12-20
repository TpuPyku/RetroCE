// rcore_md.cpp - RetroCE's own code, MIT licence (LICENSE-MIT): rcore.h over the Sega Mega Drive / Genesis, Master
// System and Game Gear (md/mdrun.h - PicoDrive; RetroMD.exe as a whole is under PicoDrive's licence: free, not for
// sale, no commercial use - md/COPYING)
#include <stdlib.h>
#include "rcore.h"
#include "md/mdrun.h"

static bool s_six = true;   // the 6-button pad (RetroCE.ini md_6btn=0: the 3-button one, for an old game that minds)

bool CoreOpen(const wchar_t* path, char* err, int errCap) { return MdOpen(path, s_six, err, errCap); }
void CoreClose() { MdClose(); }
bool CoreOpened() { return MdOpened(); }
int  CoreFrameUs() { return MdFrameUs(); }
void CoreFrame(int pad1, int pad2, bool draw) { MdFrame(pad1, pad2, draw); }
int  CoreSamples(short* out, int cap) { return MdSamples(out, cap); }
void CoreReset() { MdReset(); }
bool CoreHasBattery() { return MdHasBattery(); }
bool CoreSaveBattery(const wchar_t* base) { return MdSaveBattery(base); }
void CoreLoadBattery(const wchar_t* base) { MdLoadBattery(base); }
bool CoreSaveState(const wchar_t* base) { return MdSaveState(base); }
bool CoreLoadState(const wchar_t* base) { return MdLoadState(base); }
bool CoreHasState(const wchar_t* base) { return MdHasState(base); }
int  CorePad(const PadMap& m, const RPadState& s, bool* menu) { return MdOfPad(m, s, menu); }
int  CoreOfNes(int nes) { return MdOfNes(nes); }
const wchar_t* CoreSelectName() { return L"C"; }

void CoreSettings(const char* ini)
{
    char v[8];
    s_six = !IniValue(ini, "md_6btn", v, sizeof(v)) || atoi(v) != 0;
}

bool CorePicture(CorePic* p)
{
    const unsigned short* px = MdPixels(&p->w, &p->h, &p->pitch);
    if (!px)
        return false;
    p->px = px;
    p->pal = NULL;
    return true;
}
