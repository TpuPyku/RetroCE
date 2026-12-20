// pcpad.h - RetroCE (the PC build): the PC's USB gamepad published as the unit's driver does (pcpad.cpp)
#ifndef PCPAD_H
#define PCPAD_H

void PcPadStart(void (*log)(const char* fmt, ...));   // its own thread; the log: the pad's caps, its first reports
void PcPadStop();

#endif
