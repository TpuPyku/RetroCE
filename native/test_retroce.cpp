// test_retroce.cpp - RetroCE's pure parts: the controls (rcontrols.h), the buttons set on screen (rbind.h), the
// pads' slots (rpad.h) fed with the PXN-9613's reports decoded by VestaCore vpadhid through a made-up HID parser of
// its layout (PROJECT.md «Геймпад на ГУ»), recorded on the PC (test/pxn9613.txt). test_retroce.bat (from native\).
#include <stddef.h>
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include "tcheck.h"
#include "rcontrols.h"
#include "vpadhid.h"
#include "rbind.h"
#include "rlib.h"

// ---- the gamepad's map

static RPadState Pad(unsigned long buttons, int hat)
{
    RPadState s;
    memset(&s, 0, sizeof(s));
    s.buttons = buttons;
    s.hat = hat;
    s.axesHave = 3;
    return s;
}

static void TestPadMap()
{
    PadMap m;
    PadMapDefaults(&m);
    CHECK(m.a == (1UL | 8UL) && m.b == (2UL | 16UL));
    CHECK(m.select == 1UL << 10 && m.start == 1UL << 11);
    CHECK(m.menu == (1UL << RPAD_HOME | 1UL << 12));
    CHECK(ButtonMask("1,4") == 9);
    CHECK(ButtonMask(" 2 , 5 ") == 18);
    CHECK(ButtonMask("home") == 1UL << RPAD_HOME);
    CHECK(ButtonMask("home,13") == (1UL << RPAD_HOME | 1UL << 12));
    CHECK(ButtonMask("0,32,x") == 0);
    CHECK(ButtonMask("31") == 1UL << 30);          // out of 1..31, not a number: nothing
    CHECK(ButtonMask("") == 0);
    bool menu;
    CHECK(NesOfPad(m, Pad(0, -1), &menu) == 0 && !menu);
    CHECK(NesOfPad(m, Pad(1, -1), &menu) == NES_A);
    CHECK(NesOfPad(m, Pad(8, -1), &menu) == NES_A);          // button 4: A too
    CHECK(NesOfPad(m, Pad(2 | 16, -1), &menu) == NES_B);
    CHECK(NesOfPad(m, Pad(1UL << 10 | 1UL << 11, -1), &menu) == (NES_SELECT | NES_START));
    CHECK(NesOfPad(m, Pad(0, 0), &menu) == NES_UP);
    CHECK(NesOfPad(m, Pad(0, 3), &menu) == (NES_DOWN | NES_RIGHT));
    CHECK(NesOfPad(m, Pad(0, 6), &menu) == NES_LEFT);
    RPadState st = Pad(0, -1);
    st.axis[VPA_X] = 100;
    st.axis[VPA_Y] = -100;
    CHECK(NesOfPad(m, st, &menu) == (NES_RIGHT | NES_UP));   // the left stick as the d-pad
    CHECK(NesOfPad(m, Pad(1UL << RPAD_HOME, -1), &menu) == 0 && menu);
    CHECK(NesOfPad(m, Pad(1UL << 12 | 1, -1), &menu) == NES_A && menu);
}

static void TestUnstuck()
{
    unsigned long stuck = 1UL << RPAD_HOME | 1;
    CHECK(Unstuck(&stuck, 1UL << RPAD_HOME | 3) == 2);          // held since the attach: not seen, the new one is
    CHECK(Unstuck(&stuck, 1UL << RPAD_HOME) == 0 && stuck == 1UL << RPAD_HOME);   // button 1 let go: free
    CHECK(Unstuck(&stuck, 1) == 1);                               // pressed again: seen
    CHECK(Unstuck(&stuck, 0) == 0 && stuck == 0);
    CHECK(Unstuck(&stuck, 1UL << RPAD_HOME) == 1UL << RPAD_HOME); // Home let go once: seen from now on
}

// ---- the touch bars: 800 x 480, the picture 110..689

static void TestTouch()
{
    bool menu;
    CHECK(BarRow(0, 480) == 0 && BarRow(119, 480) == 0 && BarRow(120, 480) == 1 && BarRow(479, 480) == 3);
    CHECK(BarRow(-5, 480) == 0 && BarRow(900, 480) == 3);
    CHECK(TouchNes(50, 50, 110, 580, 800, 480, &menu) == 0 && menu);           // «Меню»
    CHECK(TouchNes(50, 150, 110, 580, 800, 480, &menu) == NES_UP && !menu);
    CHECK(TouchNes(20, 300, 110, 580, 800, 480, &menu) == NES_LEFT);
    CHECK(TouchNes(90, 300, 110, 580, 800, 480, &menu) == NES_RIGHT);          // (the row's right half)
    CHECK(TouchNes(50, 400, 110, 580, 800, 480, &menu) == NES_DOWN);
    CHECK(TouchNes(750, 50, 110, 580, 800, 480, &menu) == NES_START && !menu);
    CHECK(TouchNes(750, 150, 110, 580, 800, 480, &menu) == NES_SELECT);
    CHECK(TouchNes(750, 300, 110, 580, 800, 480, &menu) == NES_B);
    CHECK(TouchNes(750, 400, 110, 580, 800, 480, &menu) == NES_A);
    CHECK(TouchNes(400, 300, 110, 580, 800, 480, &menu) == 0 && !menu);        // the picture: nothing
    CHECK(TouchNes(690, 300, 110, 580, 800, 480, &menu) == NES_B);             // the right bar's first column
    CHECK(TouchNes(109, 300, 110, 580, 800, 480, &menu) == NES_RIGHT);         // the left bar's last
}

// ---- the gate

static void TestGate()
{
    GateState g;   // the passengers' question (the user 2026-12-20: driving too, no speed)
    GateInit(&g);
    CHECK(!GateStep(&g, 100) && g.gate == GATE_ASK);
    GateAnswer(&g, true);
    CHECK(!GateStep(&g, 500));                 // a second before it runs
    CHECK(GateStep(&g, 500) && g.gate == GATE_PLAY);
    CHECK(GateStep(&g, 60000));                // on and on, moving or not
    GateAnswer(&g, false);
    CHECK(!GateStep(&g, 2000) && g.gate == GATE_ASK);
    GateInit(&g);                              // shown again: asked again
    CHECK(!GateStep(&g, 2000) && g.gate == GATE_ASK);
}

// ---- the lists

static void TestList()
{
    ListKeys k = { 0, 0 };
    CHECK(ListStep(&k, 0, false, 16) == LIST_NONE);
    CHECK(ListStep(&k, NES_DOWN, false, 16) == LIST_DOWN);     // the press
    CHECK(ListStep(&k, NES_DOWN, false, 300) == LIST_NONE);    // held: not yet
    CHECK(ListStep(&k, NES_DOWN, false, 120) == LIST_DOWN);    // the first repeat at 400 ms
    CHECK(ListStep(&k, NES_DOWN, false, 90) == LIST_NONE);
    CHECK(ListStep(&k, NES_DOWN, false, 20) == LIST_DOWN);     // then every 120 ms (at 520)
    CHECK(ListStep(&k, 0, false, 16) == LIST_NONE);
    CHECK(ListStep(&k, NES_UP, false, 16) == LIST_UP);
    CHECK(ListStep(&k, NES_UP | NES_A, false, 16) == LIST_CHOOSE);   // A's edge, the held up aside
    CHECK(ListStep(&k, 0, false, 16) == LIST_NONE);
    CHECK(ListStep(&k, NES_START, false, 16) == LIST_CHOOSE);
    CHECK(ListStep(&k, 0, false, 16) == LIST_NONE);
    CHECK(ListStep(&k, NES_B, false, 16) == LIST_BACK);
    CHECK(ListStep(&k, NES_B, false, 16) == LIST_NONE);        // held: once
    CHECK(ListStep(&k, 0, true, 16) == LIST_BACK);             // the menu key
    CHECK(ListMoveSel(0, 5, LIST_DOWN) == 1 && ListMoveSel(4, 5, LIST_DOWN) == 0);
    CHECK(ListMoveSel(0, 5, LIST_UP) == 4 && ListMoveSel(2, 5, LIST_CHOOSE) == 2);
    CHECK(ListMoveSel(0, 0, LIST_DOWN) == 0);
    CHECK(ListTop(0, 20, 6, 0) == 0 && ListTop(5, 20, 6, 0) == 0);
    CHECK(ListTop(6, 20, 6, 0) == 1);           // down past the page: scrolled one
    CHECK(ListTop(3, 20, 6, 5) == 3);           // up above it
    CHECK(ListTop(19, 20, 6, 0) == 14);
    CHECK(ListTop(2, 3, 6, 4) == 0);            // a short list: from the top
}

// ---- the pacing, the ring

static void TestPacing()
{
    unsigned long owed = 0;
    CHECK(FramesDue(&owed, 16, kFrameUs) == 0 && owed == 16000);
    CHECK(FramesDue(&owed, 1, kFrameUs) == 1 && owed == 361);
    owed = 0;
    CHECK(FramesDue(&owed, 50, kFrameUs) == 3 && owed == 50000 - 3 * kFrameUs);
    owed = 0;
    CHECK(FramesDue(&owed, 1000, kFrameUs) == kMaxCatchUp && owed < (unsigned long)kFrameUs);   // the rest dropped
    owed = 0;
    int n = 0;
    for (int i = 0; i < 1000; i++)
        n += FramesDue(&owed, 10, kFrameUs);              // 10 s: 600.99 frames
    CHECK(n == 600);
}

static void TestRing()
{
    static SRing r;
    short in[5000], out[16];
    for (int i = 0; i < 5000; i++)
        in[i] = (short)i;
    SRingInit(&r);
    CHECK(SRingCount(&r) == 0);
    CHECK(SRingTake(&r, out, 4) == 0 && out[0] == 0 && out[3] == 0);   // empty: silence
    SRingPut(&r, in, 10);
    CHECK(SRingCount(&r) == 10);
    CHECK(SRingTake(&r, out, 4) == 4 && out[0] == 0 && out[3] == 3);
    CHECK(SRingTake(&r, out, 16) == 6 && out[0] == 4 && out[5] == 9 && out[6] == 0);
    SRingPut(&r, in, 5000);                     // more than it holds: the newest kept
    CHECK(SRingCount(&r) == kRingLen - 1);
    CHECK(SRingTake(&r, out, 1) == 1 && out[0] == 5000 - (kRingLen - 1));
}

// ---- the picture, the settings, the ROMs

static void TestMisc()
{
    int x0, w;
    PictureRect(800, 480, false, &x0, &w);
    CHECK(w == 640 && x0 == 80);
    PictureRect(800, 480, true, &x0, &w);
    CHECK(w == 579 && x0 == 110);
    char v[16];
    CHECK(IniValue("a=1\r\npad_a = x\r\npad_b=2,5 \r\n", "pad_b", v, 16) && !strcmp(v, "2,5"));
    CHECK(!IniValue("pad_bb=1\n", "pad_b", v, 16) && v[0] == 0);
    CHECK(IsRomName("mario.nes") && IsRomName("a.nes"));
    CHECK(!IsRomName("nes") && !IsRomName(".nes") && !IsRomName("mario.nes.txt") && !IsRomName("a.zip"));
    CHECK(IsRomName("sonic.md") && IsRomName("s.bin") && IsRomName("s.gen") && IsRomName("s.smd") &&
          IsRomName("alex.sms") && IsRomName("g.gg"));
    CHECK(IsSegaRom("sonic.md") && IsSegaRom("alex.sms") && !IsSegaRom("mario.nes") && !IsSegaRom(".md"));
    unsigned long pal = 0;
    CHECK(FramesDue(&pal, 20, 20000) == 1 && pal == 0);   // a PAL game's 50 Hz
}

// ---- the gamepad's reports: a made-up HidP parser of the PXN-9613's layout (VestaCore vpadhid decodes; its own
// test_vpadhid checks the decoding - here the recorded reports only feed the slots)

static unsigned char s_rep[10];
static int s_dummy;

static LONG WINAPI FakeCaps(void* pp, PadHidCaps* c)
{
    memset(c, 0, sizeof(*c));
    c->UsagePage = 1;
    c->Usage = (USHORT)(pp == &s_dummy ? 2 : 5);   // (s_dummy: a mouse)
    c->InputReportByteLength = 10;
    c->NumberInputValueCaps = 7;
    return 0x00110000;
}

static void Vc(PadHidValueCaps* c, USHORT page, USHORT usage, int bits, LONG lmax)
{
    memset(c, 0, sizeof(*c));
    c->UsagePage = page;
    c->UsageMin = c->UsageMax = usage;
    c->BitSize = (USHORT)bits;
    c->LogicalMax = lmax;
}

static LONG WINAPI FakeValueCaps(int type, PadHidValueCaps* c, USHORT* n, void*)
{
    if (type != 1 || *n < 7)
        return 0;
    Vc(&c[0], 1, 0x39, 4, 7);   // the order Windows gave (test/pxn9613.txt)
    Vc(&c[1], 1, 0x35, 8, 255);
    Vc(&c[2], 1, 0x32, 8, 255);
    Vc(&c[3], 1, 0x31, 8, 255);
    Vc(&c[4], 1, 0x30, 8, 255);
    Vc(&c[5], 2, 0xC5, 8, 255);
    Vc(&c[6], 2, 0xC4, 8, 255);
    *n = 7;
    return 0x00110000;
}

static LONG WINAPI FakeUsages(int, USHORT page, USHORT, USHORT* list, ULONG* n, void*, const void* r, ULONG len)
{
    const unsigned char* b = (const unsigned char*)r;
    unsigned bits = b[1] | b[2] << 8;
    ULONG k = 0;
    if (len != 10)
        return 0;
    for (int i = 0; i < 15 && page == 9; i++)
        if (bits >> i & 1)
            list[k++] = (USHORT)(i + 1);
    if (page == 0x0C && bits >> 15)
        list[k++] = 0x223;
    *n = k;
    return 0x00110000;
}

static LONG WINAPI FakeValue(int, USHORT page, USHORT, USHORT usage, ULONG* v, void*, const void* r, ULONG)
{
    const unsigned char* b = (const unsigned char*)r;
    static const struct { USHORT page, usage; int at; } kAt[] = {
        { 1, 0x30, 4 }, { 1, 0x31, 5 }, { 1, 0x32, 6 }, { 1, 0x35, 7 }, { 2, 0xC5, 8 }, { 2, 0xC4, 9 },
    };
    if (page == 1 && usage == 0x39) {
        *v = b[3] & 15;
        return 0x00110000;
    }
    for (int i = 0; i < 6; i++)
        if (kAt[i].page == page && kAt[i].usage == usage) {
            *v = b[kAt[i].at];
            return 0x00110000;
        }
    return 0;
}

static const PadHidApi kFake = { FakeCaps, FakeValueCaps, FakeUsages, FakeValue, 1 };

static bool NextReport(FILE* f)   // the fixture's next report line into s_rep
{
    char line[200];
    while (fgets(line, sizeof(line), f)) {
        if (line[0] < '0' || line[0] > '9')
            continue;
        char* p = strchr(line, ' ');
        for (int i = 0; i < 10 && p; i++)
            s_rep[i] = (unsigned char)strtoul(p, &p, 16);
        return true;
    }
    return false;
}

// ---- the Mega Drive's pad, the players, the slots' shared layout

static void TestMdPad()
{
    PadMap m;
    PadMapDefaults(&m);
    bool menu;
    CHECK(MdOfPad(m, Pad(1, -1), &menu) == PMD_A && !menu);
    CHECK(MdOfPad(m, Pad(2 | 16, -1), &menu) == (PMD_B | PMD_C));
    CHECK(MdOfPad(m, Pad(8 | 64 | 128, -1), &menu) == (PMD_X | PMD_Y | PMD_Z));
    CHECK(MdOfPad(m, Pad(1UL << 10 | 1UL << 11, 2), &menu) == (PMD_MODE | PMD_START | PMD_RIGHT));
    CHECK(MdOfPad(m, Pad(1UL << RPAD_HOME, 6), &menu) == PMD_LEFT && menu);
    CHECK(MdOfNes(NES_A | NES_B | NES_SELECT | NES_START) == (PMD_A | PMD_B | PMD_C | PMD_START));
    CHECK(MdOfNes(NES_UP | NES_DOWN | NES_LEFT | NES_RIGHT) == (PMD_UP | PMD_DOWN | PMD_LEFT | PMD_RIGHT));
    CHECK(MdOfNes(0) == 0);
}

static void TestPlayers()
{
    bool on[4] = { true, true, false, false };
    int slots[4];
    CHECK(PadPlayers(on, 2, slots) == 2 && slots[0] == 0 && slots[1] == 1);
    on[0] = false;   // pad 1 pulled out: pad 2 plays as player 1
    CHECK(PadPlayers(on, 2, slots) == 1 && slots[0] == 1);
    on[1] = false;
    CHECK(PadPlayers(on, 2, slots) == 0);
    wchar_t n[16];
    RPadSlotName(0, n);
    CHECK(!wcscmp(n, L"VestaPad"));
    RPadSlotName(1, n);
    CHECK(!wcscmp(n, L"VestaPad2"));
}

static void TestRead()   // a slot read by name: none while nobody publishes, then the publisher's state
{
    RPadShm out;
    CHECK(!RPadRead(-1, &out) && !RPadRead(RPAD_SLOTS, &out));
    CHECK(!RPadRead(3, &out));
    HANDLE map = NULL;
    VPadShm* shm = VPadPublishSlot(3, &map);
    CHECK(shm != NULL);
    if (!shm)
        return;
    VPadShm in;
    memset(&in, 0, sizeof(in));
    in.connected = 1;
    in.st.buttons = 0x21;
    VPadPut(shm, in);
    CHECK(RPadRead(3, &out) && out.st.buttons == 0x21);
    in.connected = 0;
    VPadPut(shm, in);
    CHECK(!RPadRead(3, &out));
}

static void TestSlots()   // the recorded reports through two slots: the driver's writer, our reader, two players
{
    CHECK(sizeof(RPadShm) == sizeof(VPadShm) && offsetof(RPadShm, st) == offsetof(VPadShm, st) &&
          offsetof(RPadShm, raw) == offsetof(VPadShm, raw) && sizeof(RPadState) == sizeof(VPadState));
    PadLayout lay;
    const char* why;
    PadLayoutMake(kFake, NULL, &lay, &why);
    FILE* f = fopen("test\\pxn9613.txt", "r");
    CHECK(f != NULL);
    if (!f)
        return;
    static VPadShm shm[2];
    VPadShm in[2];
    memset(shm, 0, sizeof(shm));
    memset(in, 0, sizeof(in));
    PadMap m;
    PadMapDefaults(&m);
    int n = 0, same = 0, frees = 0;
    while (NextReport(f)) {
        int s = n & 1;   // the reports dealt to pad 1 and pad 2 in turn
        in[s].connected = 1;
        PadDecode(kFake, lay, s_rep, 10, &in[s].st);
        VPadPut(&shm[s], in[s]);
        RPadShm out;
        bool menu, menu2;
        if (RPadCopy((const RPadShm*)&shm[s], &out) && out.connected &&
            NesOfPad(m, out.st, &menu) == NesOfPad(m, *(const RPadState*)&in[s].st, &menu2))
            same++;
        n++;
    }
    fclose(f);
    CHECK(same == n && n == 415);
    in[1].connected = 0;   // pad 2 pulled out: its slot cleared (the driver's reader end)
    memset(&in[1].st, 0, sizeof(in[1].st));
    in[1].st.hat = -1;
    VPadPut(&shm[1], in[1]);
    RPadShm out;
    frees = RPadCopy((const RPadShm*)&shm[1], &out) && !out.connected && out.st.buttons == 0 && out.st.hat == -1;
    CHECK(frees == 1);
}

// ---- the buttons set on the screen (rbind.h)

static void TestIniSet()
{
    char t[64] = "a=1\r\npad_a = 1,4\r\npad_ab=7\r\n";
    char v[16];
    CHECK(IniSet(t, 64, "pad_a", "3"));
    CHECK(!strcmp(t, "a=1\r\npad_a=3\r\npad_ab=7\r\n"));
    CHECK(IniSet(t, 64, "pad_b", "2"));                                    // not there: added
    CHECK(!strcmp(t, "a=1\r\npad_a=3\r\npad_ab=7\r\npad_b=2\r\n"));
    char u[16] = "x=1";                                                     // (no line end at the end)
    CHECK(IniSet(u, 16, "y", "22") && !strcmp(u, "x=1\r\ny=22\r\n"));
    CHECK(!IniSet(u, 16, "zz", "333") && !strcmp(u, "x=1\r\ny=22\r\n"));   // no room: unchanged
    CHECK(IniSet(u, 16, "y", "4") && IniValue(u, "y", v, 16) && !strcmp(v, "4") && IniValue(u, "x", v, 16));
    char e[16] = "";
    CHECK(IniSet(e, 16, "k", "v") && !strcmp(e, "k=v\r\n"));
}

static void TestMaskText()
{
    char s[64];
    MaskText(9, s, 64);
    CHECK(!strcmp(s, "1,4"));
    MaskText(1UL << RPAD_HOME | 1UL << 12, s, 64);
    CHECK(!strcmp(s, "13,home"));
    MaskText(0, s, 64);
    CHECK(s[0] == 0);
    MaskText(0x7FFFFFFF, s, 8);                                             // cut, never past cap
    CHECK(strlen(s) < 8);
    for (unsigned long m = 1; m < 1UL << 31; m = m * 3 + 1) {
        MaskText(m, s, 64);
        CHECK(ButtonMask(s) == m);
    }
}

static void TestBindRows()
{
    const BindRow* r;
    CHECK(BindRows(CON_NES, &r) == 5 && !strcmp(r[0].key, "pad_a") && !strcmp(r[4].key, "pad_menu"));
    CHECK(BindRows(CON_MD, &r) == 9 && !strcmp(r[0].key, "md_a") && !strcmp(r[7].key, "md_start") &&
          !strcmp(r[8].name, "Menu"));
}

static void TestPadMapText()
{
    PadMap m, d;
    PadMapDefaults(&d);
    m = d;
    PadMapRead(&m, "pad_a=3\r\nmd_z=9\r\npad_b=x\r\n");                     // a bad value: kept
    CHECK(m.a == 4 && m.mdZ == 256 && m.b == d.b && m.start == d.start && m.mdStart == d.start);
    m = d;
    PadMapRead(&m, "pad_start=10\r\n");                                     // an old ini: Sega's Start - pad_start
    CHECK(m.start == 512 && m.mdStart == 512);
    m = d;
    PadMapRead(&m, "pad_start=10\r\nmd_start=6\r\n");
    CHECK(m.start == 512 && m.mdStart == 32);
    char t[512] = "sound=0\r\npad_a=7\r\n";
    m = d;
    m.a = 1;
    m.mdC = 1UL << RPAD_HOME;
    CHECK(PadMapWrite(m, CON_NES, t, 512));
    char v[32];
    CHECK(IniValue(t, "sound", v, 32) && !strcmp(v, "0"));                  // the other keys kept
    CHECK(IniValue(t, "pad_a", v, 32) && !strcmp(v, "1") && IniValue(t, "pad_menu", v, 32) && !strcmp(v, "13,home"));
    CHECK(!IniValue(t, "md_c", v, 32));                                     // only that console's
    CHECK(PadMapWrite(m, CON_MD, t, 512) && IniValue(t, "md_c", v, 32) && !strcmp(v, "home"));
    PadMap back = d;
    PadMapRead(&back, t);
    CHECK(!memcmp(&back, &m, sizeof(m)));                                   // the round trip
    char tiny[20] = "";
    CHECK(!PadMapWrite(m, CON_MD, tiny, 20));
}

static void TestPadMapFor()
{
    PadMap m, d;
    PadMapDefaults(&d);
    CHECK(!PadMapFor(&m, "", NULL) && !memcmp(&m, &d, sizeof(m)));
    CHECK(!PadMapFor(&m, "pad_a=3\r\n", "") && m.a == 4);                   // the game's empty: the global one
    CHECK(PadMapFor(&m, "pad_a=3\r\npad_b=6\r\n", "pad_a=2\r\n") && m.a == 2 && m.b == 32);
}

static void TestBindSet()
{
    PadMap m, d;
    PadMapDefaults(&d);
    m = d;
    BindSet(&m, CON_NES, 0, 2);                                             // A <- button 3 (free)
    CHECK(m.a == 4 && m.b == d.b);
    BindSet(&m, CON_NES, 1, 2);                                             // B <- 3: A left empty gets B's 2,5
    CHECK(m.b == 4 && m.a == 18);
    BindSet(&m, CON_NES, 0, 1);                                             // A <- 2: taken from 2,5, A had it
    CHECK(m.a == 2 && m.b == 4);
    m = d;
    BindSet(&m, CON_NES, 4, 0);                                             // Menu <- 1: A keeps its 4
    CHECK(m.menu == 1 && m.a == 8 && m.mdA == d.mdA);                       // (the other console's untouched)
    BindSet(&m, CON_MD, 7, RPAD_HOME);                                      // Sega's Start <- Home (Menu, now 1: kept)
    CHECK(m.mdStart == 1UL << RPAD_HOME && m.menu == 1 && m.start == d.start);
    m = d;
    BindSet(&m, CON_MD, 0, 0);                                              // its own button again: nothing
    CHECK(!memcmp(&m, &d, sizeof(m)));
    BindSet(&m, CON_MD, 2, 7);
    BindSet(&m, CON_NES, 0, 6);
    BindReset(&m, CON_MD);
    CHECK(m.mdC == d.mdC && m.mdZ == d.mdZ && m.a == 64);                   // the NES's kept
    BindReset(&m, CON_NES);
    CHECK(!memcmp(&m, &d, sizeof(m)));
}

static void TestBindWait()
{
    BindWait w;
    BindWaitStart(&w, 1);                                                   // button 1 held when asked
    CHECK(BindWaitStep(&w, 1, 30) == BIND_WAIT);
    CHECK(BindWaitStep(&w, 1 | 8, 30) == 3);                                // button 4 pressed
    BindWaitStart(&w, 1);
    CHECK(BindWaitStep(&w, 0, 30) == BIND_WAIT);                            // let go
    CHECK(BindWaitStep(&w, 1, 30) == 0);                                    // pressed again: it counts
    BindWaitStart(&w, 0);
    CHECK(BindWaitStep(&w, 1UL << RPAD_HOME, 30) == RPAD_HOME);
    BindWaitStart(&w, 0);
    CHECK(BindWaitStep(&w, 0, kBindMs - 1) == BIND_WAIT);
    CHECK(BindWaitStep(&w, 0, 1) == BIND_TIMEOUT);
}

// ---- the library (rlib.h)

static bool TitleIs(const wchar_t* name, const wchar_t* want)
{
    wchar_t t[80];
    LibTitle(name, t, 80);
    return !wcscmp(t, want);
}

static void TestLibNames()
{
    CHECK(LibConsole("contra (usa).nes") == LC_NES && LibConsole("a.sms") == LC_SMS && LibConsole("a.gg") == LC_GG);
    CHECK(LibConsole("a.bin") == LC_MD && LibConsole("a.md") == LC_MD);
    CHECK(TitleIs(L"Castlevania (USA)", L"Castlevania"));
    CHECK(TitleIs(L"Contra (U) [!]", L"Contra") && TitleIs(L"thwaite", L"thwaite"));
    CHECK(TitleIs(L"Addams Family, The (USA)", L"The Addams Family"));
    CHECK(TitleIs(L"Flintstones, The - The Surprise at Dinosaur Peak! (USA)", L"The Flintstones - The Surprise at Dinosaur Peak!"));
    CHECK(TitleIs(L"Boy and His Blob, A (USA)", L"A Boy and His Blob"));
    CHECK(TitleIs(L"Hello, Animals", L"Hello, Animals"));                   // (", An" inside a word)
    CHECK(TitleIs(L"(1990) Game", L"(1990) Game"));                         // nothing before the bracket: whole
}

static void TestLibGrid()
{
    int tab;
    CHECK(LibMove(0, 5, LIST_DOWN, &tab) == 2 && !tab && LibMove(2, 5, LIST_UP, &tab) == 0);
    CHECK(LibMove(3, 5, LIST_DOWN, &tab) == 4 && LibMove(4, 5, LIST_DOWN, &tab) == 4);   // the last, short row
    CHECK(LibMove(0, 5, LIST_UP, &tab) == 0 && LibMove(1, 5, LIST_UP, &tab) == 1);
    CHECK(LibMove(0, 5, LIST_RIGHT, &tab) == 1 && !tab && LibMove(1, 5, LIST_LEFT, &tab) == 0 && !tab);
    CHECK(LibMove(1, 5, LIST_RIGHT, &tab) == 1 && tab == 1);
    CHECK(LibMove(4, 5, LIST_RIGHT, &tab) == 4 && tab == 1);                // no game beside it
    CHECK(LibMove(2, 5, LIST_LEFT, &tab) == 2 && tab == -1);
    CHECK(LibTop(0, 20, 3) == 0 && LibTop(6, 20, 0) == 1 && LibTop(19, 20, 0) == 7 && LibTop(3, 6, 1) == 0);
    ListKeys k = { 0, 0 };
    CHECK(ListStep(&k, NES_RIGHT, false, 16) == LIST_RIGHT && ListStep(&k, NES_RIGHT, false, 16) == LIST_NONE);
    CHECK(ListStep(&k, 0, false, 16) == LIST_NONE && ListStep(&k, NES_LEFT, false, 16) == LIST_LEFT);
}

static void TestLibCover()
{
    char p[1200];
    CHECK(LibCoverPath(LC_NES, "Nuts & Milk (Japan)", "Nuts & Milk", 0, false, p, sizeof(p)));
    CHECK(!strcmp(p, "/libretro-thumbnails/Nintendo_-_Nintendo_Entertainment_System/master/Named_Boxarts/"
                     "Nuts%20_%20Milk%20%28Japan%29.png"));
    CHECK(LibCoverPath(LC_GG, "Sonic", "Sonic", 1, true, p, sizeof(p)));
    CHECK(!strcmp(p, "/gh/libretro-thumbnails/Sega_-_Game_Gear@master/Named_Boxarts/Sonic%20%28USA%29.png"));
    CHECK(!LibCoverPath(LC_NES, "Contra (USA)", "Contra", 1, false, p, sizeof(p)));   // asked by its own name
    CHECK(!LibCoverPath(LC_NES, "a", "a", kLibNames, false, p, sizeof(p)) && !LibCoverPath(LC_NES, "a", "a", 0, false, p, 20));
}

static void TestLibWiki()
{
    char p[2000];
    LibWikiPath("Double Dragon II - The Revenge", false, p, sizeof(p));
    CHECK(strstr(p, "gsrsearch=Double%20Dragon%20II%20The%20Revenge%20%D0%B8%D0%B3%D1%80%D0%B0&") != NULL);
    wchar_t t[300];
    // the search's order is "index", not the array's; a genre's article and a series yield to the game's own
    static const char* const kJson = "{\"query\":{\"pages\":["
        "{\"title\":\"Metroidvania\",\"index\":1,\"extract\":\"Metroidvania (Metroid + Castlevania) is a video game genre\"},"
        "{\"title\":\"Castlevania\",\"index\":2,\"extract\":\"Castlevania is a series of video game titles\"},"
        "{\"title\":\"Castlevania (game)\",\"index\":3,\"extract\":\"Castlevania\\nis a 1986  game by Konami\"},"
        "{\"title\":\"Castlevania (2010 game)\",\"index\":4,\"extract\":\"Castlevania is a 2010 game\"},"
        "{\"title\":\"Castlevania\",\"index\":0,\"extract\":\"Castlevania is a village\"}]}}";
    CHECK(LibWikiPick(kJson, L"Castlevania", true, t, 300) && !wcscmp(t, L"Castlevania is a 1986 game by Konami"));
    CHECK(!LibWikiPick(kJson, L"Contra", true, t, 300) && !LibWikiPick("{\"batchcomplete\":true}", L"Contra", true, t, 300));
    CHECK(LibWikiPick("{\"query\":{\"pages\":[{\"title\":\"Contra\",\"index\":1,\"extract\":\"Contra \\u2014 "
                      "\\u0438\\u0433\\u0440\\u0430\"}]}}", L"Contra", false, t, 300) && t[7] == 0x2014);
    CHECK(LibWikiPick("{\"query\":{\"pages\":[{\"title\":\"Contra\",\"index\":1,\"extract\":\"Contra (jp. "
                      "\\u9B42 (\\u6597) x), a game (1987) (\\u9B42) is\"}]}}", L"Contra", true, t, 300));
    CHECK(!wcscmp(t, L"Contra, a game (1987) is"));
}

int main()
{
    TestLibNames();
    TestLibGrid();
    TestLibCover();
    TestLibWiki();
    TestPadMap();
    TestMdPad();
    TestPlayers();
    TestSlots();
    TestRead();
    TestUnstuck();
    TestTouch();
    TestGate();
    TestList();
    TestPacing();
    TestRing();
    TestMisc();
    TestIniSet();
    TestMaskText();
    TestBindRows();
    TestPadMapText();
    TestPadMapFor();
    TestBindSet();
    TestBindWait();
    return Done("test_retroce");
}
