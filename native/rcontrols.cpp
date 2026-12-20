// rcontrols.cpp - RetroCE: the controls, the gate, the lists, the pacing, the sound's ring (rcontrols.h)
#include <stddef.h>
#include <stdlib.h>
#include <string.h>
#include "rcontrols.h"
#include "vaspect.h"

// ---- the gamepad

void PadMapDefaults(PadMap* m)
{
    m->a = ButtonMask("1,4");
    m->b = ButtonMask("2,5");
    m->select = ButtonMask("11");
    m->start = ButtonMask("12");
    m->menu = ButtonMask("home,13");
}

unsigned long ButtonMask(const char* list)
{
    unsigned long mask = 0;
    const char* p = list;
    while (*p) {
        p += strspn(p, " ,");
        if (!strncmp(p, "home", 4)) {
            mask |= 1UL << VPAD_HOME;
            p += 4;
            continue;
        }
        char* end;
        long n = strtol(p, &end, 10);
        if (end == p)
            break;
        if (n >= 1 && n < VPAD_HOME)
            mask |= 1UL << (n - 1);
        p = end;
    }
    return mask;
}

int NesOfPad(const PadMap& m, const VPadState& s, bool* menu)
{
    static const struct { unsigned dir; int nes; } kDirs[] = {
        { VPD_UP, NES_UP }, { VPD_DOWN, NES_DOWN }, { VPD_LEFT, NES_LEFT }, { VPD_RIGHT, NES_RIGHT },
    };
    unsigned long b = s.buttons;
    int nes = (b & m.a ? NES_A : 0) | (b & m.b ? NES_B : 0) | (b & m.select ? NES_SELECT : 0) |
              (b & m.start ? NES_START : 0);
    unsigned d = VPadDirs(s, kStickDead);
    for (int i = 0; i < 4; i++)
        if (d & kDirs[i].dir)
            nes |= kDirs[i].nes;
    *menu = (b & m.menu) != 0;
    return nes;
}

unsigned long Unstuck(unsigned long* stuck, unsigned long buttons)
{
    *stuck &= buttons;
    return buttons & ~*stuck;
}

int NesOfWheel(int wheel10, int dead10)
{
    return wheel10 > dead10 ? NES_LEFT : wheel10 < -dead10 ? NES_RIGHT : 0;
}

// ---- the touch bars

int BarRow(int y, int screenH)
{
    int row = y * kBarRows / screenH;
    return row < 0 ? 0 : row >= kBarRows ? kBarRows - 1 : row;
}

int TouchNes(int x, int y, int x0, int w, int screenW, int screenH, bool* menu)
{
    static const int kRight[kBarRows] = { NES_START, NES_SELECT, NES_B, NES_A };
    int row = BarRow(y, screenH);
    *menu = false;
    if (x >= x0 + w)
        return x < screenW ? kRight[row] : 0;
    if (x >= x0)
        return 0;
    switch (row) {
    case 0:  *menu = true; return 0;
    case 1:  return NES_UP;
    case 2:  return x < x0 / 2 ? NES_LEFT : NES_RIGHT;
    default: return NES_DOWN;
    }
}

// ---- the gate (DoomCE's dcontrols.cpp, no wheel)

Gate GateOf(const GateIn& in)
{
    if (in.speedKnown && in.kmh >= kStandKmh)
        return GATE_MOVING;
    return in.confirmed ? GATE_PLAY : GATE_ASK;
}

void GateInit(GateState* s)
{
    s->gate = GATE_ASK;
    s->playMs = 0;
    s->confirmed = false;
}

void GateAnswer(GateState* s, bool yes)
{
    s->confirmed = yes;
}

bool GateStep(GateState* s, GateIn in, int dtMs)
{
    in.confirmed = s->confirmed;
    s->gate = GateOf(in);
    if (s->gate == GATE_MOVING)
        s->confirmed = false;
    if (s->gate != GATE_PLAY) {
        s->playMs = 0;
        return false;
    }
    s->playMs += dtMs;
    return s->playMs >= kResumeMs;
}

// ---- the lists

static ListMove Repeat(ListKeys* k, int dir, int dtMs)   // a held d-pad: the press, then repeats
{
    ListMove m = dir & NES_UP ? LIST_UP : LIST_DOWN;
    if (!(k->last & dir)) {
        k->heldMs = 0;
        return m;
    }
    int before = k->heldMs;
    k->heldMs += dtMs;
    if (k->heldMs < kRepeatFirstMs)
        return LIST_NONE;
    if (before < kRepeatFirstMs)
        return m;
    return (k->heldMs - kRepeatFirstMs) / kRepeatMs != (before - kRepeatFirstMs) / kRepeatMs ? m : LIST_NONE;
}

ListMove ListStep(ListKeys* k, int nes, bool menuKey, int dtMs)
{
    int down = nes & ~k->last;
    ListMove m = LIST_NONE;
    if (down & (NES_A | NES_START))
        m = LIST_CHOOSE;
    else if (down & NES_B || (menuKey && !(k->last & 0x100)))
        m = LIST_BACK;
    else if (nes & (NES_UP | NES_DOWN))
        m = Repeat(k, nes & (NES_UP | NES_DOWN), dtMs);
    k->last = nes | (menuKey ? 0x100 : 0);
    return m;
}

int ListMoveSel(int sel, int n, ListMove m)
{
    if (n <= 0)
        return 0;
    if (m == LIST_DOWN)
        return (sel + 1) % n;
    return m == LIST_UP ? (sel + n - 1) % n : sel;
}

int ListTop(int sel, int n, int rows, int top)
{
    if (n <= rows)
        return 0;
    if (sel < top)
        return sel;
    return sel >= top + rows ? sel - rows + 1 : top;
}

// ---- the pacing

int FramesDue(unsigned long* owedUs, unsigned long dtMs)
{
    *owedUs += dtMs * 1000;
    int n = (int)(*owedUs / kFrameUs);
    if (n > kMaxCatchUp) {
        *owedUs %= kFrameUs;
        return kMaxCatchUp;
    }
    *owedUs -= n * kFrameUs;
    return n;
}

// ---- the sound's ring

void SRingInit(SRing* r)
{
    r->head = r->tail = 0;
}

int SRingCount(const SRing* r)
{
    return (int)((r->head - r->tail) & (kRingLen - 1));
}

void SRingPut(SRing* r, const short* in, int n)
{
    for (int i = 0; i < n; i++) {
        r->s[r->head] = in[i];
        r->head = (r->head + 1) & (kRingLen - 1);
        if (r->head == r->tail)
            r->tail = (r->tail + 1) & (kRingLen - 1);   // (full: the oldest one dropped)
    }
}

int SRingTake(SRing* r, short* out, int n)
{
    int got = 0;
    while (got < n && r->tail != r->head) {
        out[got++] = r->s[r->tail];
        r->tail = (r->tail + 1) & (kRingLen - 1);
    }
    memset(out + got, 0, (n - got) * sizeof(short));
    return got;
}

// ---- the picture, the settings, the ROMs

void PictureRect(int screenW, int screenH, bool aspect, int* x0, int* w)
{
    *w = PxAspX(screenH * 4 / 3, aspect);
    *x0 = (screenW - *w) / 2;
}

static const char* LineEnd(const char* p)
{
    while (*p && *p != '\n')
        p++;
    return p;
}

static void CopyValue(const char* v, const char* end, char* out, int cap)   // to the line's end, no blanks round it
{
    v += strspn(v, " ");
    int n = 0;
    while (v + n < end && v[n] != '\r' && n < cap - 1)
        n++;
    while (n > 0 && v[n - 1] == ' ')
        n--;
    memcpy(out, v, n);
    out[n] = 0;
}

bool IniValue(const char* text, const char* key, char* out, int cap)
{
    size_t kl = strlen(key);
    out[0] = 0;
    for (const char* p = text; *p; ) {
        p += strspn(p, " \t\r\n");
        const char* e = LineEnd(p);
        const char* eq = p + kl + strspn(p + kl, " ");
        if (!strncmp(p, key, kl) && *eq == '=') {
            CopyValue(eq + 1, e, out, cap);
            return true;
        }
        p = e;
    }
    return false;
}

bool IsRomName(const char* lowerName)
{
    size_t n = strlen(lowerName);
    return n > 4 && !strcmp(lowerName + n - 4, ".nes");
}
