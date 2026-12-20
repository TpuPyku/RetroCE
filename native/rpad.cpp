// rpad.cpp - RetroCE's own code, MIT licence (LICENSE-MIT): the gamepads' shared state read (rpad.h)
#include <string.h>
#include "rpad.h"

unsigned RPadDirs(const RPadState& s, int dead)
{
    static const unsigned char kHat[8] = {
        RPD_UP, RPD_UP | RPD_RIGHT, RPD_RIGHT, RPD_DOWN | RPD_RIGHT, RPD_DOWN, RPD_DOWN | RPD_LEFT, RPD_LEFT,
        RPD_UP | RPD_LEFT
    };
    unsigned d = s.hat >= 0 && s.hat < 8 ? kHat[s.hat] : 0;
    if (s.axesHave & 1 << RPA_X)
        d |= s.axis[RPA_X] < -dead ? RPD_LEFT : s.axis[RPA_X] > dead ? RPD_RIGHT : 0;
    if (s.axesHave & 1 << RPA_Y)
        d |= s.axis[RPA_Y] < -dead ? RPD_UP : s.axis[RPA_Y] > dead ? RPD_DOWN : 0;
    return d;
}

bool RPadCopy(const RPadShm* shm, RPadShm* out)
{
    for (int i = 0; i < 5 && shm->magic == RPAD_MAGIC; i++) {
        long seq = shm->seq;
        if (seq & 1)
            continue;
        memcpy(out, (const void*)shm, sizeof(RPadShm));
        if (shm->seq == seq)
            return true;
    }
    return false;
}

void RPadSlotName(int slot, wchar_t* out)
{
    wcscpy(out, L"VestaPad");
    if (slot > 0 && slot < 9) {
        out[8] = (wchar_t)(L'1' + slot);
        out[9] = 0;
    }
}

static const RPadShm* Open(int slot)   // the slot's view; NULL while nobody publishes there
{
    wchar_t name[16];
    RPadSlotName(slot, name);
    HANDLE map = CreateFileMapping(INVALID_HANDLE_VALUE, NULL, PAGE_READWRITE, 0, sizeof(RPadShm), name);
    if (!map)
        return NULL;
    const RPadShm* view = GetLastError() == ERROR_ALREADY_EXISTS ?   // (not made by a reader)
        (const RPadShm*)MapViewOfFile(map, FILE_MAP_READ, 0, 0, 0) : NULL;
    CloseHandle(map);   // (a view keeps the mapping)
    return view;
}

bool RPadRead(int slot, RPadShm* out)
{
    static const RPadShm* shm[RPAD_SLOTS];
    if (slot < 0 || slot >= RPAD_SLOTS)
        return false;
    if (!shm[slot])
        shm[slot] = Open(slot);
    return shm[slot] && RPadCopy(shm[slot], out) && out->connected;
}
