// padhid.cpp - RetroCE: a HID gamepad's report decoded through the OS's HID parser (padhid.h)
#include <string.h>
#include "padhid.h"

enum { kHidpOk = 0x00110000, kPageDesktop = 1, kPageSim = 2, kPageButton = 9, kPageConsumer = 0x0C };

int PadValueTo(USHORT page, USHORT usage)
{
    static const struct { USHORT page, usage; int to; } kTo[] = {
        { kPageDesktop, 0x30, VPA_X }, { kPageDesktop, 0x31, VPA_Y }, { kPageDesktop, 0x32, VPA_Z },
        { kPageDesktop, 0x33, VPA_RX }, { kPageDesktop, 0x34, VPA_RY }, { kPageDesktop, 0x35, VPA_RZ },
        { kPageDesktop, 0x39, kPadHat }, { kPageSim, 0xC4, VPA_ACCEL }, { kPageSim, 0xC5, VPA_BRAKE },
    };
    for (int i = 0; i < sizeof(kTo) / sizeof(kTo[0]); i++)
        if (kTo[i].page == page && kTo[i].usage == usage)
            return kTo[i].to;
    return -2;
}

static void AddValue(PadLayout* lay, const PadHidValueCaps& c)
{
    int last = c.IsRange ? c.UsageMax : c.UsageMin;
    for (int u = c.UsageMin; u <= last && lay->nvalues < kPadMaxValues; u++) {
        int to = PadValueTo(c.UsagePage, (USHORT)u);
        if (to == -2)
            continue;
        PadValue& v = lay->values[lay->nvalues++];
        v.page = c.UsagePage;
        v.usage = (USHORT)u;
        v.lmin = c.LogicalMin;
        v.lmax = c.LogicalMax;
        v.bits = c.BitSize;
        v.to = to;
    }
}

static const char* CapsWrong(const PadHidCaps& caps)   // NULL: a gamepad or a joystick we can read
{
    if (caps.UsagePage != kPageDesktop || (caps.Usage != 4 && caps.Usage != 5))
        return "not a gamepad or a joystick";
    if (caps.InputReportByteLength < 2 || caps.InputReportByteLength > kPadMaxReport)
        return "report length";
    return NULL;
}

bool PadLayoutMake(const PadHidApi& api, void* pp, PadLayout* lay, const char** why)
{
    PadHidCaps caps;
    memset(lay, 0, sizeof(*lay));
    lay->pp = pp;
    *why = "caps";
    if (api.getCaps(pp, &caps) != kHidpOk)
        return false;
    lay->usage = caps.Usage;
    lay->page = caps.UsagePage;
    lay->reportLen = caps.InputReportByteLength;
    *why = CapsWrong(caps);
    if (*why)
        return false;
    PadHidValueCaps vc[16];
    USHORT n = caps.NumberInputValueCaps > 16 ? 16 : caps.NumberInputValueCaps;
    *why = "value caps";
    if (n && api.getValueCaps(api.input, vc, &n, pp) != kHidpOk)
        return false;
    for (int i = 0; i < n; i++)
        AddValue(lay, vc[i]);
    *why = "";
    return true;
}

static LONG Signed(ULONG raw, const PadValue& v)   // a signed range's raw value sign-extended by its size
{
    if (v.lmin >= 0 || v.bits <= 0 || v.bits >= 32 || !(raw >> (v.bits - 1) & 1))
        return (LONG)raw;
    return (LONG)(raw | ~0UL << v.bits);
}

static void Buttons(const PadHidApi& api, const PadLayout& lay, const unsigned char* report, int len, VPadState* st)
{
    USHORT list[32];
    ULONG n = 32;
    if (api.getUsages(api.input, kPageButton, 0, list, &n, lay.pp, report, len) == kHidpOk)
        for (ULONG i = 0; i < n && i < 32; i++)
            if (list[i] >= 1 && list[i] <= VPAD_HOME)
                st->buttons |= 1UL << (list[i] - 1);
    n = 32;
    if (api.getUsages(api.input, kPageConsumer, 0, list, &n, lay.pp, report, len) == kHidpOk && n)
        st->buttons |= 1UL << VPAD_HOME;
}

void PadDecode(const PadHidApi& api, const PadLayout& lay, const unsigned char* report, int len, VPadState* st)
{
    memset(st, 0, sizeof(*st));
    st->hat = -1;
    Buttons(api, lay, report, len, st);
    for (int i = 0; i < lay.nvalues; i++) {
        const PadValue& v = lay.values[i];
        ULONG raw = 0;
        if (api.getUsageValue(api.input, v.page, 0, v.usage, &raw, lay.pp, report, len) != kHidpOk)
            continue;
        LONG val = Signed(raw, v);
        if (v.to == kPadHat) {
            st->hat = VPadHat(val, v.lmin, v.lmax);
            continue;
        }
        st->axis[v.to] = (short)VPadNorm(val, v.lmin, v.lmax);
        st->axesHave |= 1UL << v.to;
    }
}
