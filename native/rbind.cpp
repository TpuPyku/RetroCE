// rbind.cpp - RetroCE's own code, MIT licence (LICENSE-MIT): the gamepad's buttons set on the screen (rbind.h)
#include <stdio.h>
#include <string.h>
#include "rbind.h"

static const BindRow kNesRows[] = {
    { "A", "pad_a", &PadMap::a }, { "B", "pad_b", &PadMap::b }, { "Start", "pad_start", &PadMap::start },
    { "Select", "pad_select", &PadMap::select }, { "Menu", "pad_menu", &PadMap::menu },
};
static const BindRow kMdRows[] = {
    { "A", "md_a", &PadMap::mdA }, { "B", "md_b", &PadMap::mdB }, { "C", "md_c", &PadMap::mdC },
    { "X", "md_x", &PadMap::mdX }, { "Y", "md_y", &PadMap::mdY }, { "Z", "md_z", &PadMap::mdZ },
    { "Mode", "md_mode", &PadMap::mdMode }, { "Start", "md_start", &PadMap::mdStart },
    { "Menu", "pad_menu", &PadMap::menu },
};

int BindRows(int console, const BindRow** rows)
{
    if (console == CON_MD) {
        *rows = kMdRows;
        return sizeof(kMdRows) / sizeof(kMdRows[0]);
    }
    *rows = kNesRows;
    return sizeof(kNesRows) / sizeof(kNesRows[0]);
}

void MaskText(unsigned long mask, char* out, int cap)
{
    int n = 0;
    out[0] = 0;
    for (int bit = 0; bit <= RPAD_HOME; bit++) {
        if (!(mask & 1UL << bit))
            continue;
        char one[8];
        if (bit == RPAD_HOME)
            strcpy(one, "home");
        else
            sprintf(one, "%d", bit + 1);
        int len = (int)strlen(one) + (n ? 1 : 0);
        if (n + len >= cap)
            return;
        sprintf(out + n, n ? ",%s" : "%s", one);
        n += len;
    }
}

static void ReadRows(PadMap* m, const char* text, int console)
{
    const BindRow* r;
    int n = BindRows(console, &r);
    for (int i = 0; i < n; i++) {
        char v[64];
        unsigned long mask = IniValue(text, r[i].key, v, sizeof(v)) ? ButtonMask(v) : 0;
        if (mask)
            m->*r[i].field = mask;
    }
}

void PadMapRead(PadMap* m, const char* text)
{
    char v[8];
    ReadRows(m, text, CON_NES);
    if (IniValue(text, "pad_start", v, sizeof(v)) && !IniValue(text, "md_start", v, sizeof(v)))
        m->mdStart = m->start;   // (an ini from before md_start: Sega's Start was pad_start)
    ReadRows(m, text, CON_MD);
}

bool PadMapWrite(const PadMap& m, int console, char* text, int cap)
{
    const BindRow* r;
    int n = BindRows(console, &r);
    for (int i = 0; i < n; i++) {
        char v[96];
        MaskText(m.*r[i].field, v, sizeof(v));
        if (!IniSet(text, cap, r[i].key, v))
            return false;
    }
    return true;
}

bool PadMapFor(PadMap* m, const char* global, const char* game)
{
    PadMapDefaults(m);
    PadMapRead(m, global);
    if (!game || !*game)
        return false;
    PadMapRead(m, game);
    return true;
}

void BindSet(PadMap* m, int console, int row, int bit)
{
    const BindRow* r;
    int n = BindRows(console, &r);
    unsigned long mask = 1UL << bit, old = m->*r[row].field;
    for (int i = 0; i < n; i++) {
        unsigned long& f = m->*r[i].field;
        if (i == row || !(f & mask))
            continue;
        f &= ~mask;
        if (!f)
            f = old & ~mask;   // (left with none: this row's old buttons - a swap)
    }
    m->*r[row].field = mask;
}

void BindReset(PadMap* m, int console)
{
    PadMap d;
    PadMapDefaults(&d);
    const BindRow* r;
    int n = BindRows(console, &r);
    for (int i = 0; i < n; i++)
        m->*r[i].field = d.*r[i].field;
}

void BindWaitStart(BindWait* w, unsigned long buttons)
{
    w->held = buttons;
    w->leftMs = kBindMs;
}

int BindWaitStep(BindWait* w, unsigned long buttons, int dtMs)
{
    w->held &= buttons;
    unsigned long fresh = buttons & ~w->held;
    for (int bit = 0; bit <= RPAD_HOME; bit++)
        if (fresh & 1UL << bit)
            return bit;
    w->leftMs -= dtMs;
    return w->leftMs > 0 ? BIND_WAIT : BIND_TIMEOUT;
}
