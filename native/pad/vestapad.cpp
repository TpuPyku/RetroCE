// vestapad.cpp - VestaPad.dll: the USB gamepad's driver for the head unit (Windows CE 6). A HID class client: the OS's
// USBHID.DLL loads it for a gamepad (usage 1:5) or joystick (1:4) when RetroCE has written its registry key
// (HKLM\Drivers\HID\LoadClients\Default\Default\1_5\VestaPad "DLL"; the registry is new each boot, so RetroCE writes
// it at every start - a pad plugged in before that needs plugging again). It runs inside the OS (the device manager):
// it must never block, crash or leak - on any doubt the attach is refused (the OS then leaves the pad alone). One
// reader thread takes the interrupt reports (a cancel event ends it), decodes them through the OS's HID parser
// (hidparse.dll, loaded at run time: the DLL imports COREDLL only) and publishes the state (VestaCore vpad: the shared
// memory VestaPad + the event VestaPadEvent). The log (only with \SDMMC\VestaLogs.on, only on removable media):
// the attach, the caps, the first reports - the first test on the unit tells everything. The interface (HID_FUNCS,
// the entry points' arguments, HidP_Input = 1) checked against the unit's own MOUHID.DLL and USBHID.DLL:
// docs/vestapad.md.
#include <windows.h>
#include <stdio.h>
#include "vpadhid.h"
#include "vpad.h"
#include "vlogdir.h"
#include "vlogfile.h"

// ---- the OS's side (CE 6 hiddi.h; offsets checked in USBHID.DLL: dwCount 0x1C, lpGetInterruptReport at +0x0C)
typedef DWORD (*HidGetReportFn)(HANDLE dev, int type, PCHAR buf, DWORD cb, PDWORD got, DWORD timeout);
typedef DWORD (*HidSetReportFn)(HANDLE dev, int type, PCHAR buf, DWORD cb, DWORD timeout);
typedef DWORD (*HidGetInterruptReportFn)(HANDLE dev, PCHAR buf, DWORD cb, PDWORD got, HANDLE cancel, DWORD timeout);
struct HidFuncs {
    DWORD                   dwCount;   // its size in bytes (0x1C)
    HidGetReportFn          getReport;
    HidSetReportFn          setReport;
    HidGetInterruptReportFn getInterruptReport;
    void*                   getString;
    void*                   getQueueSize;
    void*                   setQueueSize;
};
struct HidDriverSettings {   // (CE 6's; read only for the log)
    DWORD vendor, product, release, iface, collection, usagePage, usage;
};
enum { kHidCloseDevice = 1, kCtxSig = 0x44415056 /* VPAD */, kLogReports = 12, kEndWaitMs = 3000 };

// ---- the log

static void Log(const char* fmt, ...)
{
    if (GetFileAttributes(L"\\SDMMC\\VestaLogs.on") == 0xFFFFFFFF)
        return;
    char a[300];
    wchar_t w[300], dir[MAX_PATH];
    va_list v;
    va_start(v, fmt);
    _vsnprintf(a, sizeof(a) - 1, fmt, v);
    va_end(v);
    a[sizeof(a) - 1] = 0;
    MultiByteToWideChar(CP_ACP, 0, a, -1, w, 300);
    w[299] = 0;
    if (LogDir(dir, NULL))
        VLogAppend(dir, L"VestaPad", w, 128 * 1024);
}

static void LogBytes(const char* what, const unsigned char* b, int n)
{
    char hex[3 * kPadMaxReport + 1];
    int at = 0;
    for (int i = 0; i < n && i < kPadMaxReport; i++)
        at += _snprintf(hex + at, sizeof(hex) - at, "%02X ", b[i]);
    hex[at] = 0;
    Log("%s: %s", what, hex);
}

// ---- the HID parser

static HMODULE   s_self, s_parser;
static PadHidApi s_api;
static LONG      s_slots[VPAD_SLOTS];   // 1: the slot's pad attached (pad 1, pad 2... in attach order)

static bool ParserLoad()
{
    if (s_parser)
        return true;
    HMODULE m = LoadLibrary(L"hidparse.dll");
    if (!m)
        return false;
    s_api.getCaps = (PadGetCaps)GetProcAddress(m, L"HidP_GetCaps");
    s_api.getValueCaps = (PadGetValueCaps)GetProcAddress(m, L"HidP_GetValueCaps");
    s_api.getUsages = (PadGetUsages)GetProcAddress(m, L"HidP_GetUsages");
    s_api.getUsageValue = (PadGetUsageValue)GetProcAddress(m, L"HidP_GetUsageValue");
    s_api.input = 1;   // (CE's HidP_Input: hidparse checks 1, 2, 3 - MOUHID.DLL passes 1)
    if (!s_api.getCaps || !s_api.getValueCaps || !s_api.getUsages || !s_api.getUsageValue) {
        FreeLibrary(m);
        return false;
    }
    s_parser = m;
    return true;
}

// ---- one attached pad

struct Pad {
    DWORD           sig;
    HANDLE          dev;
    int             slot;      // the VestaCore vpad slot (its shared memory), -1 none
    const HidFuncs* funcs;
    PadLayout       lay;
    HANDLE          cancel, thread, map, event;
    VPadShm*        shm;
    VPadShm         st;
    unsigned char   report[kPadMaxReport];
};

static void Publish(Pad* p, int got)
{
    p->st.reports++;
    p->st.tick = GetTickCount();
    p->st.rawLen = got < VPAD_RAW ? got : VPAD_RAW;
    memcpy(p->st.raw, p->report, p->st.rawLen);
    VPadPut(p->shm, p->st);
    SetEvent(p->event);
    if (p->st.reports > kLogReports)
        return;
    LogBytes("report", p->report, got);
    Log("  buttons %08lX hat %d x %d y %d z %d rz %d", p->st.st.buttons, p->st.st.hat, p->st.st.axis[VPA_X],
        p->st.st.axis[VPA_Y], p->st.st.axis[VPA_Z], p->st.st.axis[VPA_RZ]);
}

static bool Decoded(Pad* p, int got)   // false: the parser failed on it (the reader ends: refused, not crashed)
{
    __try {
        PadDecode(s_api, p->lay, p->report, got, &p->st.st);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        Log("decode: an exception, the reader ends");
        return false;
    }
    return true;
}

static DWORD WINAPI Reader(LPVOID arg)
{
    Pad* p = (Pad*)arg;
    DWORD err = 0;
    for (;;) {
        DWORD got = 0;
        err = p->funcs->getInterruptReport(p->dev, (PCHAR)p->report, p->lay.reportLen, &got, p->cancel, INFINITE);
        if (err != ERROR_SUCCESS)
            break;
        if ((int)got != p->lay.reportLen)   // (the parser wants the whole report)
            continue;
        if (!Decoded(p, got))
            break;
        Publish(p, got);
    }
    Log("reader: pad %d ended (%lu), %lu reports", p->slot + 1, err, p->st.reports);
    p->st.connected = 0;
    memset(&p->st.st, 0, sizeof(p->st.st));   // (no stale buttons for the slot's next reader)
    p->st.st.hat = -1;
    VPadPut(p->shm, p->st);
    SetEvent(p->event);
    return 0;
}

static void Free(Pad* p)
{
    if (p->shm)
        UnmapViewOfFile(p->shm);
    if (p->map)
        CloseHandle(p->map);
    if (p->event)
        CloseHandle(p->event);
    if (p->cancel)
        CloseHandle(p->cancel);
    p->sig = 0;
    if (p->slot >= 0)
        InterlockedExchange(&s_slots[p->slot], 0);
    LocalFree(p);
}

static int SlotTake()   // the first free slot taken; -1: all busy
{
    for (int i = 0; i < VPAD_SLOTS; i++)
        if (!InterlockedExchange(&s_slots[i], 1))
            return i;
    return -1;
}

static bool Checked(HANDLE dev, const HidFuncs* funcs, void* pp, void** notify, const char** why)
{
    *why = "no arguments";
    if (!dev || !funcs || !pp || !notify)
        return false;
    *why = "HID_FUNCS too short";
    if (funcs->dwCount < sizeof(HidFuncs) || !funcs->getInterruptReport)
        return false;
    *why = "no hidparse.dll";
    return ParserLoad();
}

static void LogLayout(const PadLayout& lay)
{
    Log("caps: usage %d:%d, input %d bytes, %d values", lay.page, lay.usage, lay.reportLen, lay.nvalues);
    for (int i = 0; i < lay.nvalues; i++)
        Log("  value %X:%X %ld..%ld bits %d -> %d", lay.values[i].page, lay.values[i].usage, lay.values[i].lmin,
            lay.values[i].lmax, lay.values[i].bits, lay.values[i].to);
}

static Pad* Make(HANDLE dev, const HidFuncs* funcs, const HidDriverSettings* set, void* pp, const char** why)
{
    Pad* p = (Pad*)LocalAlloc(LPTR, sizeof(Pad));
    *why = "no memory";
    if (!p)
        return NULL;
    p->sig = kCtxSig;
    p->slot = SlotTake();
    p->dev = dev;
    p->funcs = funcs;
    bool ok = false;
    __try {
        ok = PadLayoutMake(s_api, pp, &p->lay, why);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        *why = "the parser's exception";
    }
    if (ok)
        LogLayout(p->lay);
    p->cancel = ok ? CreateEvent(NULL, TRUE, FALSE, NULL) : NULL;
    p->event = p->cancel ? CreateEvent(NULL, FALSE, FALSE, VPAD_EVENT_NAME) : NULL;
    p->shm = p->event && p->slot >= 0 ? VPadPublishSlot(p->slot, &p->map) : NULL;
    if (ok && !p->shm)
        *why = p->slot < 0 ? "all pad slots busy" : "no events or shared memory";
    if (!p->shm) {
        Free(p);
        return NULL;
    }
    p->st.connected = 1;
    p->st.vid = set ? set->vendor : 0;
    p->st.pid = set ? set->product : 0;
    p->st.st.hat = -1;
    VPadPut(p->shm, p->st);
    return p;
}

extern "C" BOOL HIDDeviceAttach(HANDLE dev, const HidFuncs* funcs, const HidDriverSettings* set, void* pp,
                                void** notify, DWORD)
{
    const char* why;
    if (set)
        Log("attach: %04lX:%04lX if %lu usage %lu:%lu", set->vendor, set->product, set->iface, set->usagePage,
            set->usage);
    if (!Checked(dev, funcs, pp, notify, &why)) {
        Log("refused: %s", why);
        return FALSE;
    }
    Pad* p = Make(dev, funcs, set, pp, &why);
    if (p)
        p->thread = CreateThread(NULL, 0, Reader, p, 0, NULL);
    if (p && !p->thread) {
        why = "no thread";
        p->st.connected = 0;
        VPadPut(p->shm, p->st);
        Free(p);
        p = NULL;
    }
    if (!p) {
        Log("refused: %s", why);
        return FALSE;
    }
    *notify = p;
    Log("attached: pad %d", p->slot + 1);
    return TRUE;
}

extern "C" BOOL HIDDeviceNotifications(DWORD msg, WPARAM, void* param)
{
    Pad* p = (Pad*)param;
    if (msg != kHidCloseDevice || !p || p->sig != kCtxSig)
        return FALSE;
    SetEvent(p->cancel);
    if (WaitForSingleObject(p->thread, kEndWaitMs) != WAIT_OBJECT_0) {
        // the reader still in the OS's call: its memory and this DLL kept (a leak, not a crash)
        wchar_t self[MAX_PATH];
        Log("close: the reader did not end, kept");
        if (GetModuleFileName(s_self, self, MAX_PATH))
            LoadLibrary(self);
        return TRUE;
    }
    CloseHandle(p->thread);
    Log("closed: pad %d", p->slot + 1);
    Free(p);
    return TRUE;
}

BOOL WINAPI DllMain(HANDLE module, DWORD why, LPVOID)
{
    if (why == DLL_PROCESS_ATTACH) {
        s_self = (HMODULE)module;
        DisableThreadLibraryCalls(s_self);
    }
    return TRUE;
}
