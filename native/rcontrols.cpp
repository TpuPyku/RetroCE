// rcontrols.cpp - RetroCE's own code, MIT licence (LICENSE-MIT): the controls, the gate, the lists, the pacing, the sound's ring (rcontrols.h)
#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "rcontrols.h"

// ---- the gamepad

void PadMapDefaults(PadMap* m)
{
    m->a = ButtonMask("1,4");
    m->b = ButtonMask("2,5");
    m->select = ButtonMask("11");
    m->start = ButtonMask("12");
    m->menu = ButtonMask("home,13");
    m->mdA = ButtonMask("1");
    m->mdB = ButtonMask("2");
    m->mdC = ButtonMask("5");
    m->mdX = ButtonMask("4");
    m->mdY = ButtonMask("7");
    m->mdZ = ButtonMask("8");
    m->mdMode = ButtonMask("11");
    m->mdStart = ButtonMask("12");
}

unsigned long ButtonMask(const char* list)
{
    unsigned long mask = 0;
    const char* p = list;
    while (*p) {
        p += strspn(p, " ,");
        if (!strncmp(p, "home", 4)) {
            mask |= 1UL << RPAD_HOME;
            p += 4;
            continue;
        }
        char* end;
        long n = strtol(p, &end, 10);
        if (end == p)
            break;
        if (n >= 1 && n <= RPAD_HOME)   // (buttons 1..31; bit 31 - Home)
            mask |= 1UL << (n - 1);
        p = end;
    }
    return mask;
}

struct ButtonBit { unsigned long PadMap::*field; int bit; };

static int Bits(const PadMap& m, const RPadState& s, const ButtonBit* t, int n, const int* dirs, bool* menu)
{
    int out = 0;
    for (int i = 0; i < n; i++)
        if (s.buttons & m.*t[i].field)
            out |= t[i].bit;
    unsigned d = RPadDirs(s, kStickDead);
    for (int i = 0; i < 4; i++)
        if (d & 1 << i)   // (RPD_UP, DOWN, LEFT, RIGHT)
            out |= dirs[i];
    *menu = (s.buttons & m.menu) != 0;
    return out;
}

int NesOfPad(const PadMap& m, const RPadState& s, bool* menu)
{
    static const ButtonBit kNes[] = {
        { &PadMap::a, NES_A }, { &PadMap::b, NES_B }, { &PadMap::select, NES_SELECT }, { &PadMap::start, NES_START },
    };
    static const int kDirs[4] = { NES_UP, NES_DOWN, NES_LEFT, NES_RIGHT };
    return Bits(m, s, kNes, 4, kDirs, menu);
}

int MdOfPad(const PadMap& m, const RPadState& s, bool* menu)
{
    static const ButtonBit kMd[] = {
        { &PadMap::mdA, PMD_A }, { &PadMap::mdB, PMD_B }, { &PadMap::mdC, PMD_C }, { &PadMap::mdX, PMD_X },
        { &PadMap::mdY, PMD_Y }, { &PadMap::mdZ, PMD_Z }, { &PadMap::mdMode, PMD_MODE }, { &PadMap::start, PMD_START },
    };
    static const int kDirs[4] = { PMD_UP, PMD_DOWN, PMD_LEFT, PMD_RIGHT };
    return Bits(m, s, kMd, 8, kDirs, menu);
}

int PadPlayers(const bool* on, int nslots, int* slots)
{
    int n = 0;
    for (int i = 0; i < nslots; i++)
        if (on[i])
            slots[n++] = i;
    return n;
}

int MdOfNes(int nes)
{
    static const struct { int nes, md; } kMap[] = {
        { NES_A, PMD_A }, { NES_B, PMD_B }, { NES_SELECT, PMD_C }, { NES_START, PMD_START }, { NES_UP, PMD_UP },
        { NES_DOWN, PMD_DOWN }, { NES_LEFT, PMD_LEFT }, { NES_RIGHT, PMD_RIGHT },
    };
    int md = 0;
    for (int i = 0; i < 8; i++)
        if (nes & kMap[i].nes)
            md |= kMap[i].md;
    return md;
}

unsigned long Unstuck(unsigned long* stuck, unsigned long buttons)
{
    *stuck &= buttons;
    return buttons & ~*stuck;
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

// ---- the gate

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

bool GateStep(GateState* s, int dtMs)
{
    s->gate = s->confirmed ? GATE_PLAY : GATE_ASK;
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
    ListMove m = dir & NES_UP ? LIST_UP : dir & NES_DOWN ? LIST_DOWN : dir & NES_LEFT ? LIST_LEFT : LIST_RIGHT;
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
    else if (nes & (NES_LEFT | NES_RIGHT))
        m = Repeat(k, nes & (NES_LEFT | NES_RIGHT), dtMs);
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

int FramesDue(unsigned long* owedUs, unsigned long dtMs, unsigned long frameUs)
{
    *owedUs += dtMs * 1000;
    int n = (int)(*owedUs / frameUs);
    if (n > kMaxCatchUp) {
        *owedUs %= frameUs;
        return kMaxCatchUp;
    }
    *owedUs -= n * frameUs;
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
    int w43 = screenH * 4 / 3;
    *w = aspect ? (w43 * 2 * 415 + 459) / (2 * 459) : w43;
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

static const char* KeyLine(const char* text, const char* key, const char** eq)   // the key's line, its '='; NULL
{
    size_t kl = strlen(key);
    for (const char* p = text; *p; ) {
        p += strspn(p, " \t\r\n");
        const char* e = LineEnd(p);
        *eq = p + kl;
        if (!strncmp(p, key, kl) && *(*eq += strspn(*eq, " ")) == '=')
            return p;
        p = e;
    }
    return NULL;
}

bool IniValue(const char* text, const char* key, char* out, int cap)
{
    const char* eq;
    out[0] = 0;
    if (!KeyLine(text, key, &eq))
        return false;
    CopyValue(eq + 1, LineEnd(eq), out, cap);
    return true;
}

bool IniSet(char* text, int cap, const char* key, const char* value)
{
    const char* eq;
    char* at = (char*)KeyLine(text, key, &eq);
    size_t len = strlen(text), cut = 0;
    char line[160];
    if (at) {
        cut = strcspn(at, "\r\n");
        _snprintf(line, sizeof(line), "%s=%s", key, value);
    } else {   // (added; after a last line with no line end: one first)
        at = text + len;
        _snprintf(line, sizeof(line), "%s%s=%s\r\n", len && text[len - 1] != '\n' ? "\r\n" : "", key, value);
    }
    line[sizeof(line) - 1] = 0;
    size_t put = strlen(line);
    if (len - cut + put >= (size_t)cap)
        return false;
    memmove(at + put, at + cut, len - (at - text) - cut + 1);
    memcpy(at, line, put);
    return true;
}

static bool EndsWith(const char* s, const char* const* ends, int n)
{
    size_t len = strlen(s);
    for (int i = 0; i < n; i++) {
        size_t e = strlen(ends[i]);
        if (len > e && !strcmp(s + len - e, ends[i]))
            return true;
    }
    return false;
}

bool IsSegaRom(const char* lowerName)
{
    static const char* const kSega[] = { ".md", ".bin", ".gen", ".smd", ".sms", ".gg" };
    return EndsWith(lowerName, kSega, 6);
}

bool IsRomName(const char* lowerName)
{
    static const char* const kNes[] = { ".nes" };
    return EndsWith(lowerName, kNes, 1) || IsSegaRom(lowerName);
}
