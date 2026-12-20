// test_retroce.cpp - RetroCE's pure parts: the controls (rcontrols.h) and the gamepad's reports decoded (padhid.h)
// through a made-up HID parser that knows the PXN-9613's layout (PROJECT.md «Геймпад на ГУ»), fed with its reports
// recorded on the PC (test/pxn9613.txt). test_retroce.bat (run from native\).
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include "tcheck.h"
#include "rcontrols.h"
#include "padhid.h"

// ---- the gamepad's map

static VPadState Pad(unsigned long buttons, int hat)
{
    VPadState s;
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
    CHECK(m.menu == (1UL << VPAD_HOME | 1UL << 12));
    CHECK(ButtonMask("1,4") == 9);
    CHECK(ButtonMask(" 2 , 5 ") == 18);
    CHECK(ButtonMask("home") == 1UL << VPAD_HOME);
    CHECK(ButtonMask("home,13") == (1UL << VPAD_HOME | 1UL << 12));
    CHECK(ButtonMask("0,32,x") == 0);          // out of 1..31, not a number: nothing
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
    VPadState st = Pad(0, -1);
    st.axis[VPA_X] = 100;
    st.axis[VPA_Y] = -100;
    CHECK(NesOfPad(m, st, &menu) == (NES_RIGHT | NES_UP));   // the left stick as the d-pad
    CHECK(NesOfPad(m, Pad(1UL << VPAD_HOME, -1), &menu) == 0 && menu);
    CHECK(NesOfPad(m, Pad(1UL << 12 | 1, -1), &menu) == NES_A && menu);
}

static void TestUnstuck()
{
    unsigned long stuck = 1UL << VPAD_HOME | 1;
    CHECK(Unstuck(&stuck, 1UL << VPAD_HOME | 3) == 2);          // held since the attach: not seen, the new one is
    CHECK(Unstuck(&stuck, 1UL << VPAD_HOME) == 0 && stuck == 1UL << VPAD_HOME);   // button 1 let go: free
    CHECK(Unstuck(&stuck, 1) == 1);                               // pressed again: seen
    CHECK(Unstuck(&stuck, 0) == 0 && stuck == 0);
    CHECK(Unstuck(&stuck, 1UL << VPAD_HOME) == 1UL << VPAD_HOME); // Home let go once: seen from now on
}

static void TestWheel()
{
    CHECK(NesOfWheel(0, 250) == 0);
    CHECK(NesOfWheel(250, 250) == 0);
    CHECK(NesOfWheel(-250, 250) == 0);
    CHECK(NesOfWheel(251, 250) == NES_LEFT);    // + = left (the CAN's)
    CHECK(NesOfWheel(-251, 250) == NES_RIGHT);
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
    GateIn moving = { true, 3, false };
    GateIn stands = { true, 2, false };
    GateIn unknown = { false, 0, false };
    CHECK(GateOf(moving) == GATE_MOVING);
    CHECK(GateOf(stands) == GATE_ASK);
    stands.confirmed = true;
    CHECK(GateOf(stands) == GATE_PLAY);
    unknown.confirmed = true;
    CHECK(GateOf(unknown) == GATE_PLAY);       // no speed at all: the answer alone
    GateState g;
    GateInit(&g);
    stands.confirmed = false;
    CHECK(!GateStep(&g, stands, 100) && g.gate == GATE_ASK);
    GateAnswer(&g, true);
    CHECK(!GateStep(&g, stands, 500));         // a second before it runs
    CHECK(GateStep(&g, stands, 500) && g.gate == GATE_PLAY);
    CHECK(!GateStep(&g, moving, 33) && g.gate == GATE_MOVING && !g.confirmed);   // moving: asked again
    CHECK(!GateStep(&g, stands, 2000) && g.gate == GATE_ASK);
    GateAnswer(&g, false);
    CHECK(!GateStep(&g, stands, 2000));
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
    CHECK(FramesDue(&owed, 16) == 0 && owed == 16000);
    CHECK(FramesDue(&owed, 1) == 1 && owed == 361);
    owed = 0;
    CHECK(FramesDue(&owed, 50) == 3 && owed == 50000 - 3 * kFrameUs);
    owed = 0;
    CHECK(FramesDue(&owed, 1000) == kMaxCatchUp && owed < (unsigned long)kFrameUs);   // the rest dropped
    owed = 0;
    int n = 0;
    for (int i = 0; i < 1000; i++)
        n += FramesDue(&owed, 10);              // 10 s: 600.99 frames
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
    CHECK(!IsRomName("nes") && !IsRomName(".nes") && !IsRomName("mario.smd") && !IsRomName("mario.nes.txt"));
}

// ---- the gamepad's reports: a made-up HidP parser of the PXN-9613's layout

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

static void TestPadLayout()
{
    PadLayout lay;
    const char* why;
    CHECK(!PadLayoutMake(kFake, &s_dummy, &lay, &why) && !strcmp(why, "not a gamepad or a joystick"));
    CHECK(PadLayoutMake(kFake, NULL, &lay, &why) && lay.reportLen == 10 && lay.usage == 5);
    CHECK(lay.nvalues == 7);
    CHECK(lay.values[0].to == kPadHat && lay.values[0].lmax == 7);
    CHECK(lay.values[4].to == VPA_X && lay.values[1].to == VPA_RZ);
    CHECK(lay.values[5].to == VPA_BRAKE && lay.values[6].to == VPA_ACCEL);
    CHECK(PadValueTo(1, 0x38) == -2 && PadValueTo(2, 0xBB) == -2 && PadValueTo(1, 0x34) == VPA_RY);
}

static void TestPadReports()
{
    PadLayout lay;
    const char* why;
    PadLayoutMake(kFake, NULL, &lay, &why);
    FILE* f = fopen("test\\pxn9613.txt", "r");
    CHECK(f != NULL);
    if (!f)
        return;
    int n = 0, hats = 0, buttons = 0, brake = 0, accel = 0, stick = 0;
    unsigned long seen = 0;
    VPadState st;
    while (NextReport(f)) {
        PadDecode(kFake, lay, s_rep, 10, &st);
        if (n == 0)   // the first: at rest (the right stick's Rz 0x89 - its play)
            CHECK(st.buttons == 0 && st.hat == -1 && st.axis[VPA_X] == 0 && st.axis[VPA_RZ] == 9 &&
                  st.axis[VPA_BRAKE] == -128 && st.axesHave == 0xE7);
        n++;
        seen |= st.buttons;
        hats += st.hat >= 0;
        brake += st.axis[VPA_BRAKE] == 127;
        accel += st.axis[VPA_ACCEL] == 127;
        stick += st.axis[VPA_Y] <= -12;
    }
    fclose(f);
    CHECK(n == 415);
    CHECK(hats == 4);                         // the d-pad: up, right, down, left once each (0 2 4 6)
    // the buttons pressed: 1 2 4 5 (the four), 7 8 (LB RB), 9 10 (RT LT digital), 11 12 (Select Start), 14 15 (the
    // sticks), Home (the consumer key)
    CHECK(seen == (1UL | 2UL | 8UL | 16UL | 64UL | 128UL | 256UL | 512UL | 1UL << 10 | 1UL << 11 | 1UL << 13 |
                   1UL << 14 | 1UL << VPAD_HOME));
    CHECK(brake == 3 && accel == 5);          // the triggers pulled all the way
    CHECK(stick > 0);
    s_rep[2] = 0x80;                          // Home: the consumer key
    PadDecode(kFake, lay, s_rep, 10, &st);
    CHECK(st.buttons & 1UL << VPAD_HOME);
}

int main()
{
    TestPadMap();
    TestUnstuck();
    TestWheel();
    TestTouch();
    TestGate();
    TestList();
    TestPacing();
    TestRing();
    TestMisc();
    TestPadLayout();
    TestPadReports();
    return Done("test_retroce");
}
