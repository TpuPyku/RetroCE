// rpad.h - RetroCE's own code, MIT licence (LICENSE-MIT). The USB gamepads as our driver VestaPad.dll (and the PC
// build's reader) publish them: a named shared memory per pad slot - VestaPad (pad 1), VestaPad2 (pad 2)... - in the
// layout of VestaCore's vpad.h (the writer's side), read here by both windows, RetroCE.exe and RetroMD.exe.
#ifndef RPAD_H
#define RPAD_H

#include <windows.h>

enum {
    RPAD_MAGIC = 0x44415056,   // 'VPAD'
    RPAD_RAW = 32,
    RPAD_HOME = 31,            // the button bit of a consumer-page key (the PXN-9613's Home)
    RPAD_SLOTS = 4,
    RPAD_PLAYERS = 2           // the pads the games read: player 1, player 2
};

enum RPadAxis { RPA_X, RPA_Y, RPA_Z, RPA_RX, RPA_RY, RPA_RZ, RPA_ACCEL, RPA_BRAKE, RPA_COUNT };

struct RPadState {
    unsigned long buttons;     // bit i: HID button i + 1; bit RPAD_HOME: a consumer key
    int           hat;         // -1 released, 0 up ... 7 up-left (clockwise)
    unsigned long axesHave;    // bit per RPadAxis present
    short         axis[RPA_COUNT];
};

struct RPadShm {
    unsigned long magic;
    volatile long seq;         // odd while being written
    unsigned long connected;
    unsigned long vid, pid;
    unsigned long reports;
    unsigned long tick;
    RPadState     st;
    unsigned long rawLen;
    unsigned char raw[RPAD_RAW];
};

// ---- pure (test_retroce)
enum { RPD_UP = 1, RPD_DOWN = 2, RPD_LEFT = 4, RPD_RIGHT = 8 };
unsigned RPadDirs(const RPadState& s, int dead);         // the hat, else the left stick past dead (of 127)
bool     RPadCopy(const RPadShm* shm, RPadShm* out);     // the seqlock's copy (false: torn 5 times, or none)
void     RPadSlotName(int slot, wchar_t* out);           // VestaPad, VestaPad2... (out: 16 wchar_t)

// ---- the OS: the slot's memory opened once its writer made it; false - no pad there now
bool RPadRead(int slot, RPadShm* out);

#endif
