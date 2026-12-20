// padhid.h - RetroCE: a HID gamepad's input report into VestaCore's VPadState through the OS's HID parser (the HidP_
// functions: hidparse.dll on the unit - the driver VestaPad.dll; hid.dll on the PC - RetroCEPC's own reader). From the
// pad's caps once (PadLayoutMake): which values are which axes and the hat, their logical ranges; then per report
// (PadDecode): the buttons of page 9 (and any consumer key: VPAD_HOME) and the values. No fixed layout: any pad the OS
// can parse (the user's PXN-9613 is the one tested: its recorded reports, test_retroce).
#ifndef PADHID_H
#define PADHID_H

#include <windows.h>
#include "vpad.h"

// The HidP_ structures, as the desktop's hidpi.h has them (Windows CE's hidparse.dll fills the same: HIDP_CAPS
// 0x40 bytes, the value caps' LogicalMin 0x28, LogicalMax 0x2C, UsageMin 0x38 - checked in its code, docs/vestapad.md)
struct PadHidCaps {
    USHORT Usage, UsagePage, InputReportByteLength, OutputReportByteLength, FeatureReportByteLength;
    USHORT Reserved[17];
    USHORT NumberLinkCollectionNodes, NumberInputButtonCaps, NumberInputValueCaps, NumberInputDataIndices;
    USHORT NumberOutputButtonCaps, NumberOutputValueCaps, NumberOutputDataIndices;
    USHORT NumberFeatureButtonCaps, NumberFeatureValueCaps, NumberFeatureDataIndices;
};
struct PadHidValueCaps {
    USHORT UsagePage;
    UCHAR  ReportID, IsAlias;
    USHORT BitField, LinkCollection, LinkUsage, LinkUsagePage;
    UCHAR  IsRange, IsStringRange, IsDesignatorRange, IsAbsolute, HasNull, Reserved;
    USHORT BitSize, ReportCount, Reserved2[5];
    ULONG  UnitsExp, Units;
    LONG   LogicalMin, LogicalMax, PhysicalMin, PhysicalMax;
    USHORT UsageMin, UsageMax, StringMin, StringMax, DesignatorMin, DesignatorMax, DataIndexMin, DataIndexMax;
};

typedef LONG (WINAPI* PadGetCaps)(void* pp, PadHidCaps* caps);
typedef LONG (WINAPI* PadGetValueCaps)(int type, PadHidValueCaps* caps, USHORT* n, void* pp);
typedef LONG (WINAPI* PadGetUsages)(int type, USHORT page, USHORT link, USHORT* list, ULONG* n, void* pp,
                                    const void* report, ULONG len);
typedef LONG (WINAPI* PadGetUsageValue)(int type, USHORT page, USHORT link, USHORT usage, ULONG* v, void* pp,
                                        const void* report, ULONG len);

struct PadHidApi {
    PadGetCaps       getCaps;
    PadGetValueCaps  getValueCaps;
    PadGetUsages     getUsages;
    PadGetUsageValue getUsageValue;
    int              input;   // HidP_Input: 1 on CE (hidparse checks 1..3), 0 on the desktop
};

enum { kPadMaxValues = 10, kPadMaxReport = 64, kPadHat = -1 };

struct PadValue {
    USHORT page, usage;
    LONG   lmin, lmax;
    int    bits;              // its size (a signed range: the raw value sign-extended)
    int    to;                // a VPadAxis, or kPadHat
};

struct PadLayout {
    void*    pp;              // the preparsed data (the OS's)
    int      reportLen;
    USHORT   usage, page;     // the top collection: 1:5 gamepad, 1:4 joystick
    int      nvalues;
    PadValue values[kPadMaxValues];
};

// The usage's place: a VPadAxis, kPadHat, or -2 (not one we read)
int PadValueTo(USHORT page, USHORT usage);

// The pad's layout from its caps: false - not a gamepad or a joystick, its report too long, the parser failed (why: a
// short reason for the log)
bool PadLayoutMake(const PadHidApi& api, void* pp, PadLayout* lay, const char** why);

// One input report (its whole length, the report ID byte first) into st
void PadDecode(const PadHidApi& api, const PadLayout& lay, const unsigned char* report, int len, VPadState* st);

#endif
