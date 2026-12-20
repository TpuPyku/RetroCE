// pcpad.cpp - RetroCE (the PC build only): the PC's USB gamepad read through Windows' HID API and published exactly as
// the unit's driver VestaPad.dll does (VestaCore vpad: the shared memory VestaPad) - the game reads it the same way on
// both. The decoding is the driver's own (padhid.cpp), here over hid.dll. Every HID gamepad or joystick, a vpad slot
// each like the driver (the lowest free one: pad 1, pad 2 in plug order); looked for every 2 s (plugged later), a reader
// thread per pad till it is unplugged (its slot then freed: connected 0, no buttons).
#ifndef UNDER_CE
#include <windows.h>
#include <setupapi.h>
#include <stdio.h>
#include <string.h>
#include "padhid.h"
#include "pcpad.h"

typedef void    (WINAPI* HidGuidFn)(GUID*);
typedef BOOLEAN (WINAPI* HidPreparsedFn)(HANDLE, void**);
typedef BOOLEAN (WINAPI* HidFreeFn)(void*);
struct HidAttr { ULONG size; USHORT vid, pid, ver; };
typedef BOOLEAN (WINAPI* HidAttrFn)(HANDLE, HidAttr*);

static HMODULE        s_hid;
static PadHidApi      s_api;
static HidGuidFn      s_guid;
static HidPreparsedFn s_prep;
static HidFreeFn      s_free;
static HidAttrFn      s_attr;
static void (*s_log)(const char* fmt, ...);
static HANDLE         s_thr;
static volatile bool  s_quit;
enum { kSlots = 2 };
struct Slot { HANDLE thread; wchar_t path[MAX_PATH]; };
static Slot             s_slot[kSlots];   // (path[0]: free)
static CRITICAL_SECTION s_lock;

static bool Api()
{
    s_hid = LoadLibrary(L"hid.dll");
    if (!s_hid)
        return false;
    s_api.getCaps = (PadGetCaps)GetProcAddress(s_hid, "HidP_GetCaps");
    s_api.getValueCaps = (PadGetValueCaps)GetProcAddress(s_hid, "HidP_GetValueCaps");
    s_api.getUsages = (PadGetUsages)GetProcAddress(s_hid, "HidP_GetUsages");
    s_api.getUsageValue = (PadGetUsageValue)GetProcAddress(s_hid, "HidP_GetUsageValue");
    s_api.input = 0;   // (the desktop's HidP_Input)
    s_guid = (HidGuidFn)GetProcAddress(s_hid, "HidD_GetHidGuid");
    s_prep = (HidPreparsedFn)GetProcAddress(s_hid, "HidD_GetPreparsedData");
    s_free = (HidFreeFn)GetProcAddress(s_hid, "HidD_FreePreparsedData");
    s_attr = (HidAttrFn)GetProcAddress(s_hid, "HidD_GetAttributes");
    return s_api.getCaps && s_api.getValueCaps && s_api.getUsages && s_api.getUsageValue && s_guid && s_prep &&
           s_free && s_attr;
}

struct Pad { HANDLE h; void* pp; PadLayout lay; HidAttr attr; int slot; };

static bool TryOpen(const wchar_t* path, Pad* pad)   // a gamepad or a joystick there: opened
{
    pad->h = CreateFile(path, GENERIC_READ | GENERIC_WRITE, FILE_SHARE_READ | FILE_SHARE_WRITE, NULL, OPEN_EXISTING,
                        FILE_FLAG_OVERLAPPED, NULL);
    if (pad->h == INVALID_HANDLE_VALUE)
        return false;
    const char* why;
    pad->attr.size = sizeof(pad->attr);
    if (s_prep(pad->h, &pad->pp)) {
        if (PadLayoutMake(s_api, pad->pp, &pad->lay, &why) && s_attr(pad->h, &pad->attr))
            return true;
        s_free(pad->pp);
    }
    CloseHandle(pad->h);
    return false;
}

static bool Claimed(const wchar_t* path)
{
    for (int i = 0; i < kSlots; i++)
        if (!_wcsicmp(s_slot[i].path, path))
            return true;
    return false;
}

static bool Find(Pad* pad, wchar_t* path)   // a pad no slot reads
{
    GUID g;
    s_guid(&g);
    HDEVINFO set = SetupDiGetClassDevs(&g, NULL, NULL, DIGCF_PRESENT | DIGCF_DEVICEINTERFACE);
    if (set == INVALID_HANDLE_VALUE)
        return false;
    bool found = false;
    SP_DEVICE_INTERFACE_DATA d;
    d.cbSize = sizeof(d);
    for (DWORD i = 0; !found && SetupDiEnumDeviceInterfaces(set, NULL, &g, i, &d); i++) {
        union { SP_DEVICE_INTERFACE_DETAIL_DATA_W det; char room[1024]; } u;
        u.det.cbSize = sizeof(u.det);
        if (SetupDiGetDeviceInterfaceDetailW(set, &d, &u.det, sizeof(u), NULL, NULL) && !Claimed(u.det.DevicePath)) {
            found = TryOpen(u.det.DevicePath, pad);
            wcsncpy(path, u.det.DevicePath, MAX_PATH - 1);
            path[MAX_PATH - 1] = 0;
        }
    }
    SetupDiDestroyDeviceInfoList(set);
    return found;
}

static void Read(Pad* pad, VPadShm* shm)   // the reports until unplugged (or the end)
{
    OVERLAPPED ov;
    memset(&ov, 0, sizeof(ov));
    ov.hEvent = CreateEvent(NULL, TRUE, FALSE, NULL);
    VPadShm st;
    memset(&st, 0, sizeof(st));
    st.connected = 1;
    st.vid = pad->attr.vid;
    st.pid = pad->attr.pid;
    unsigned char rep[kPadMaxReport];
    while (!s_quit) {
        DWORD got = 0;
        ResetEvent(ov.hEvent);
        if (!ReadFile(pad->h, rep, pad->lay.reportLen, NULL, &ov) && GetLastError() != ERROR_IO_PENDING)
            break;
        if (WaitForSingleObject(ov.hEvent, 300) != WAIT_OBJECT_0) {
            CancelIo(pad->h);
            continue;
        }
        if (!GetOverlappedResult(pad->h, &ov, &got, FALSE) || (int)got != pad->lay.reportLen)
            break;
        PadDecode(s_api, pad->lay, rep, got, &st.st);
        st.reports++;
        st.tick = GetTickCount();
        st.rawLen = got < VPAD_RAW ? got : VPAD_RAW;
        memcpy(st.raw, rep, st.rawLen);
        VPadPut(shm, st);
        if (st.reports <= 3)
            s_log("pad %d report %lu: %02X %02X %02X %02X %02X %02X - buttons %08lX hat %d x %d y %d", pad->slot + 1, st.reports, rep[0],
                rep[1], rep[2], rep[3], rep[4], rep[5], st.st.buttons, st.st.hat, st.st.axis[VPA_X], st.st.axis[VPA_Y]);
    }
    CloseHandle(ov.hEvent);
    st.connected = 0;
    memset(&st.st, 0, sizeof(st.st));
    st.st.hat = -1;
    VPadPut(shm, st);
}

static DWORD WINAPI Reader(LPVOID arg)   // one pad in its slot, till unplugged
{
    Pad pad = *(Pad*)arg;
    LocalFree(arg);
    HANDLE map;
    VPadShm* shm = VPadPublishSlot(pad.slot, &map);
    s_log("pad %d: %04X:%04X usage %d:%d, report %d bytes, %d values", pad.slot + 1, pad.attr.vid, pad.attr.pid,
        pad.lay.page, pad.lay.usage, pad.lay.reportLen, pad.lay.nvalues);
    for (int i = 0; i < pad.lay.nvalues; i++)
        s_log("  value %X:%X %ld..%ld -> %d", pad.lay.values[i].page, pad.lay.values[i].usage, pad.lay.values[i].lmin,
            pad.lay.values[i].lmax, pad.lay.values[i].to);
    if (shm) {
        Read(&pad, shm);
        UnmapViewOfFile(shm);
        CloseHandle(map);
    }
    s_free(pad.pp);
    CloseHandle(pad.h);
    s_log("pad %d: gone", pad.slot + 1);
    EnterCriticalSection(&s_lock);
    s_slot[pad.slot].path[0] = 0;
    LeaveCriticalSection(&s_lock);
    return 0;
}

static int FreeSlot()   // (under the lock) the lowest slot without a pad; -1 none
{
    for (int i = 0; i < kSlots; i++)
        if (!s_slot[i].path[0])
            return i;
    return -1;
}

static void Scan()   // the pads plugged since: a slot and a reader each
{
    for (;;) {
        Pad pad;
        wchar_t path[MAX_PATH];
        EnterCriticalSection(&s_lock);
        int slot = FreeSlot();
        bool found = slot >= 0 && Find(&pad, path);
        if (found)
            wcscpy(s_slot[slot].path, path);
        LeaveCriticalSection(&s_lock);
        if (!found)
            return;
        pad.slot = slot;
        Pad* arg = (Pad*)LocalAlloc(LPTR, sizeof(Pad));
        if (arg)
            *arg = pad;
        if (s_slot[slot].thread)
            CloseHandle(s_slot[slot].thread);
        s_slot[slot].thread = arg ? CreateThread(NULL, 0, Reader, arg, 0, NULL) : NULL;
        if (!s_slot[slot].thread) {
            LocalFree(arg);
            s_free(pad.pp);
            CloseHandle(pad.h);
            s_slot[slot].path[0] = 0;
            return;
        }
    }
}

static DWORD WINAPI Run(LPVOID)
{
    while (!s_quit) {
        Scan();
        Sleep(2000);
    }
    for (int i = 0; i < kSlots; i++)
        if (s_slot[i].thread) {
            WaitForSingleObject(s_slot[i].thread, 1000);
            CloseHandle(s_slot[i].thread);
        }
    return 0;
}

void PcPadStart(void (*log)(const char* fmt, ...))
{
    s_log = log;
    InitializeCriticalSection(&s_lock);
    if (!Api()) {
        s_log("pad: no hid.dll");
        return;
    }
    s_thr = CreateThread(NULL, 0, Run, NULL, 0, NULL);
}

void PcPadStop()
{
    if (!s_thr)
        return;
    s_quit = true;
    WaitForSingleObject(s_thr, 4000);
    CloseHandle(s_thr);
    s_thr = NULL;
}
#endif
