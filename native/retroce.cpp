// retroce.cpp - RetroCE: NES games (QuickNES) on the Lada Vesta's head unit, a VestaHome add-on with its own window.
// The player's own ROMs from the cards (ROMs folders), a USB gamepad through our driver VestaPad.dll (VestaCore vpad;
// RetroCE writes its registry key at every start: the unit forgets the registry each boot), the wheel's keys (A, B),
// the steering wheel (left / right), the touch bars beside the picture. Only while the car stands (DoomCE's gate).
// The battery saves and one state per game on the card beside the ROM (saves\). PC build (RetroCEPC.exe): the PC's
// gamepad through Windows' HID API published the same way (pcpad.cpp), the keyboard. Windows CE 6 ARM (COREDLL only)
// and the desktop, VS2005.
#include <windows.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "nesrun.h"
#include "rcontrols.h"
#include "sndout.h"
#include "vcan3shm.h"
#include "vgps.h"
#include "vhap.h"
#include "vlogdir.h"
#include "vlogfile.h"
#include "vpad.h"
#ifndef UNDER_CE
#include "pcpad.h"
#endif

enum { kW = 800, kH = 480, kIdleMs = 33 };

// ---- the log (only with VestaHome's logs switch on: \SDMMC\VestaLogs.on; the PC: always, beside the exe)

static wchar_t s_exeDir[MAX_PATH];

static void LogLine(const char* text)
{
#ifdef UNDER_CE
    if (GetFileAttributes(L"\\SDMMC\\VestaLogs.on") == 0xFFFFFFFF)
        return;
#endif
    wchar_t dir[MAX_PATH], w[400];
    MultiByteToWideChar(CP_UTF8, 0, text, -1, w, 400);
    w[399] = 0;
    if (LogDir(dir, s_exeDir))
        VLogAppend(dir, L"RetroCE", w, 256 * 1024);
}

static void Log(const char* fmt, ...)
{
    char a[400];
    va_list v;
    va_start(v, fmt);
    _vsnprintf(a, sizeof(a) - 1, fmt, v);
    va_end(v);
    a[sizeof(a) - 1] = 0;
    LogLine(a);
}

// ---- the settings: RetroCE.ini beside the exe (key=value lines; read only)

static char s_ini[2048];

static void IniLoad()
{
    wchar_t path[MAX_PATH];
    _snwprintf(path, MAX_PATH, L"%sRetroCE.ini", s_exeDir);
    HANDLE f = CreateFile(path, GENERIC_READ, FILE_SHARE_READ, NULL, OPEN_EXISTING, 0, NULL);
    DWORD got = 0;
    if (f != INVALID_HANDLE_VALUE) {
        ReadFile(f, s_ini, sizeof(s_ini) - 1, &got, NULL);
        CloseHandle(f);
    }
    s_ini[got] = 0;
}

static int IniInt(const char* key, int dflt)
{
    char v[32];
    return IniValue(s_ini, key, v, sizeof(v)) ? atoi(v) : dflt;
}

static unsigned long IniButtons(const char* key, unsigned long dflt)
{
    char v[64];
    unsigned long m = IniValue(s_ini, key, v, sizeof(v)) ? ButtonMask(v) : 0;
    return m ? m : dflt;
}

// ---- the state

enum Screen { SC_PICK, SC_NOROM, SC_GAME };

static HWND      s_wnd;
static HDC       s_mem;
static HBITMAP   s_bmp;
static DWORD*    s_px;               // the 800 x 480 picture, 0x00RRGGBB, top-down
static HFONT     s_big, s_mid, s_small, s_btn;
static Screen    s_scr;
static bool      s_shown, s_aspect;
static int       s_x0, s_pw;         // the NES picture on the screen
static short     s_xmap[kW], s_ymap[kH];
static GateState s_gate;
static bool      s_saidNo, s_running;
static DWORD     s_last;
static bool      s_barsDirty = true;

// the car's data
static int  s_wheel10;
static bool s_wheelKnown, s_speedKnown;
static int  s_kmh;
static int  s_wheelDead10 = 250;     // RetroCE.ini wheel_dead (degrees); wheel_dpad=0: the wheel steers nothing

// the controls
static PadMap   s_map;
static int      s_touchNes;          // held by the finger
static bool     s_touchMenu;
static int      s_keyNes;            // (the PC) the keyboard's
static bool     s_keyMenu;
static DWORD    s_tapA, s_tapB;      // the wheel's keys: A / B held until then
static ListKeys s_list;
static bool     s_padWas;            // the pad attached (the log, the hint)
static VPadShm  s_pad;

// the ROMs
enum { kMaxRoms = 256 };
struct Rom { wchar_t path[MAX_PATH]; wchar_t name[64]; };
static Rom* s_roms;
static int  s_nroms, s_sel, s_top, s_rom = -1;
static wchar_t s_save[MAX_PATH];     // the game's saves: <ROM's folder>saves\<name> (+ .sav / .st0)

// the pause menu
enum { MI_CONTINUE, MI_SAVE, MI_LOAD, MI_RESET, MI_OTHER, MI_EXIT, kMenuItems };
static bool s_menu;
static int  s_menuSel;
static const wchar_t* s_note;        // a line under the menu (saved, loaded, failed)

// the sound
static SRing s_ring;
static bool  s_sndOn = true, s_voiceOn;

// the time spent (the log every 10 s)
static DWORD s_emuUs, s_drawUs, s_frames, s_since;

// VestaHome
static void Receive(const wchar_t* cmd);
static VhapAddon s_addon = { NULL, NULL, L"id=RetroCE\tname=Ретро-игры\tver=0.1", Receive };
static LRESULT   s_reply;

// the PC's tries
#ifndef UNDER_CE
static bool    s_pcMoving, s_pcYes, s_pcBg;
static wchar_t s_shot[MAX_PATH];     // /shot file ms: a picture of the screen, then the end
static DWORD   s_shotMs, s_shotAt;
#endif

// ---- the driver's registry key: written at every start (the unit's registry is new each boot); USBHID.DLL reads it
// when a HID device is plugged - a pad plugged before this needs plugging again. RetroCE.ini pad_driver=0: removed.

static const wchar_t* const kPadKeys[] = {
    L"Drivers\\HID\\LoadClients\\Default\\Default\\1_5\\VestaPad",   // a gamepad
    L"Drivers\\HID\\LoadClients\\Default\\Default\\1_4\\VestaPad",   // a joystick
};

static void DriverKeys()
{
#ifdef UNDER_CE
    wchar_t dll[MAX_PATH];
    _snwprintf(dll, MAX_PATH, L"%sVestaPad.dll", s_exeDir);
    bool on = IniInt("pad_driver", 1) != 0 && GetFileAttributes(dll) != 0xFFFFFFFF;
    for (int i = 0; i < 2; i++) {
        HKEY k;
        DWORD how;
        if (!on) {
            RegDeleteKey(HKEY_LOCAL_MACHINE, kPadKeys[i]);
            continue;
        }
        if (RegCreateKeyEx(HKEY_LOCAL_MACHINE, kPadKeys[i], 0, NULL, 0, 0, NULL, &k, &how) != ERROR_SUCCESS)
            continue;
        RegSetValueEx(k, L"DLL", 0, REG_SZ, (const BYTE*)dll, (DWORD)(wcslen(dll) + 1) * 2);
        RegCloseKey(k);
    }
    Log("pad driver: %s %S", on ? "on" : "off", dll);
#endif
}

// ---- the ROMs: <volume>\ROMs\ and its folders, the exe's ROMs\ (the PC: only it)

static void AddRom(const wchar_t* dir, const wchar_t* file)
{
    char lower[MAX_PATH];
    WideCharToMultiByte(CP_ACP, 0, file, -1, lower, MAX_PATH, NULL, NULL);
    _strlwr(lower);
    if (!IsRomName(lower) || s_nroms >= kMaxRoms)
        return;
    Rom& r = s_roms[s_nroms++];
    _snwprintf(r.path, MAX_PATH, L"%s%s", dir, file);
    r.path[MAX_PATH - 1] = 0;
    wcsncpy(r.name, file, 63);
    r.name[63] = 0;
    wchar_t* dot = wcsrchr(r.name, L'.');
    if (dot)
        *dot = 0;
}

static void ScanDir(const wchar_t* dir, int depth)   // dir with its '\'
{
    wchar_t pat[MAX_PATH], sub[MAX_PATH];
    _snwprintf(pat, MAX_PATH, L"%s*", dir);
    WIN32_FIND_DATA fd;
    HANDLE h = FindFirstFile(pat, &fd);
    if (h == INVALID_HANDLE_VALUE)
        return;
    do {
        if (!(fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY)) {
            AddRom(dir, fd.cFileName);
        } else if (depth > 0 && fd.cFileName[0] != L'.' && _wcsicmp(fd.cFileName, L"saves")) {
            _snwprintf(sub, MAX_PATH, L"%s%s\\", dir, fd.cFileName);
            ScanDir(sub, depth - 1);
        }
    } while (FindNextFile(h, &fd));
    FindClose(h);
}

static int RomOrder(const void* a, const void* b)
{
    return _wcsicmp(((const Rom*)a)->name, ((const Rom*)b)->name);
}

static void FindRoms()
{
    static const wchar_t* const kVolumes[] = { L"\\SDMemory", L"\\USBDevice", L"\\SDMMC", L"\\StorageFlash" };
    wchar_t dir[MAX_PATH];
    if (!s_roms)
        s_roms = (Rom*)malloc(sizeof(Rom) * kMaxRoms);
    s_nroms = 0;
    if (!s_roms)
        return;
#ifdef UNDER_CE
    for (int i = 0; i < 4; i++) {
        _snwprintf(dir, MAX_PATH, L"%s\\ROMs\\", kVolumes[i]);
        ScanDir(dir, 1);
    }
#else
    (void)kVolumes;
#endif
    _snwprintf(dir, MAX_PATH, L"%sROMs\\", s_exeDir);
    ScanDir(dir, 1);
    qsort(s_roms, s_nroms, sizeof(Rom), RomOrder);
    Log("roms: %d", s_nroms);
}

static void SavePath(const Rom& r)   // <the ROM's folder>saves\<name>, the folder made
{
    wcscpy(s_save, r.path);
    wchar_t* slash = wcsrchr(s_save, L'\\');
    wcscpy(slash ? slash + 1 : s_save, L"saves");
    CreateDirectory(s_save, NULL);
    wcscat(s_save, L"\\");
    wcscat(s_save, r.name);
}

// ---- the picture

static void Scale()   // the screen's columns and rows to the NES's
{
    PictureRect(kW, kH, s_aspect, &s_x0, &s_pw);
    for (int x = 0; x < s_pw; x++)
        s_xmap[x] = (short)((x * 2 + 1) * kNesW / (s_pw * 2));
    for (int y = 0; y < kH; y++)
        s_ymap[y] = (short)((y * 2 + 1) * kNesRows / (kH * 2) + kNesTop);
}

static void Fill(int x, int y, int w, int h, DWORD c);

static void DrawNes()
{
    long pitch;
    const unsigned long* rgb;
    const unsigned char* src = NesPixels(&pitch, &rgb);
#ifndef UNDER_CE
    GdiFlush();
#endif
    if (!src) {
        Fill(s_x0, 0, s_pw, kH, 0);
        return;
    }
    for (int y = 0; y < kH; y++) {
        DWORD* row = s_px + y * kW + s_x0;
        if (y && s_ymap[y] == s_ymap[y - 1]) {
            memcpy(row, row - kW, s_pw * 4);
            continue;
        }
        const unsigned char* line = src + s_ymap[y] * pitch;
        for (int x = 0; x < s_pw; x++)
            row[x] = rgb[line[s_xmap[x]]];
    }
}

static void Paint(int x, int y, int w, int h, bool veil, DWORD c)   // a colour, or the picture darker by half
{
    for (int r = y; r < y + h; r++) {
        DWORD* p = s_px + r * kW + x;
        for (int i = 0; i < w; i++)
            p[i] = veil ? p[i] >> 1 & 0x7F7F7F : c;
    }
}

static void Fill(int x, int y, int w, int h, DWORD c)
{
    Paint(x, y, w, h, false, c);
}

static void Veil(int x, int y, int w, int h)
{
    Paint(x, y, w, h, true, 0);
}

static HFONT Font(int h, bool bold)
{
    LOGFONT lf;
    memset(&lf, 0, sizeof(lf));
    lf.lfHeight = -h;
    lf.lfWeight = bold ? FW_BOLD : FW_NORMAL;
    lf.lfCharSet = DEFAULT_CHARSET;
    wcscpy(lf.lfFaceName, L"Tahoma");
    return CreateFontIndirect(&lf);
}

static void Text(const wchar_t* s, int x, int y, int w, int h, HFONT f, COLORREF color, UINT align)
{
    RECT r = { x, y, x + w, y + h };
#ifndef UNDER_CE
    GdiFlush();
#endif
    SelectObject(s_mem, f);
    SetBkMode(s_mem, TRANSPARENT);
    SetTextColor(s_mem, color);
    DrawText(s_mem, s, -1, &r, align | DT_NOPREFIX);
}

static void Button(int x, int y, int w, int h, const wchar_t* label, DWORD bg, HFONT f)
{
    Fill(x + 3, y + 3, w - 6, h - 6, bg);
    Text(label, x, y, w, h, f, RGB(255, 255, 255), DT_CENTER | DT_VCENTER | DT_SINGLELINE);
}

// a button with a drawn triangle pointing to (ax, ay): CE's Tahoma has no arrow glyphs (boxes in the emulator)
static void ArrowButton(int x, int y, int w, int h, int ax, int ay, DWORD bg)
{
    const int s = (w < h ? w : h) / 4, cx = x + w / 2, cy = y + h / 2;
    Fill(x + 3, y + 3, w - 6, h - 6, bg);
    for (int i = 0; i < s; i++) {
        const int px = cx + ax * (s / 2 - i), py = cy + ay * (s / 2 - i);
        if (ax)
            Fill(px, py - i, 1, 2 * i + 1, 0xFFFFFF);
        else
            Fill(px - i, py, 2 * i + 1, 1, 0xFFFFFF);
    }
}

static void Bars()   // the touch bars beside the picture (drawn when changed)
{
    if (!s_barsDirty)
        return;
    s_barsDirty = false;
    const int h = kH / kBarRows, rx = s_x0 + s_pw, rw = kW - rx;
    Fill(0, 0, s_x0, kH, 0);
    Fill(rx, 0, rw, kH, 0);
    Button(0, 0, s_x0, h, L"Меню", 0x303030, s_btn);
    ArrowButton(0, h, s_x0, h, 0, -1, 0x404040);
    ArrowButton(0, h * 2, s_x0 / 2, h, -1, 0, 0x404040);
    ArrowButton(s_x0 / 2, h * 2, s_x0 - s_x0 / 2, h, 1, 0, 0x404040);
    ArrowButton(0, h * 3, s_x0, h, 0, 1, 0x404040);
    Button(rx, 0, rw, h, L"Старт", 0x404040, s_btn);
    Button(rx, h, rw, h, L"Выбор", 0x404040, s_btn);
    Button(rx, h * 2, rw, h, L"B", 0x7A2A10, s_mid);
    Button(rx, h * 3, rw, h, L"A", 0x7A2A10, s_mid);
}

#ifndef UNDER_CE
static void SaveShot(const wchar_t* path)   // (the PC) the screen as a 32-bit BMP
{
    BITMAPFILEHEADER fh;
    BITMAPINFOHEADER ih;
    memset(&fh, 0, sizeof(fh));
    memset(&ih, 0, sizeof(ih));
    ih.biSize = sizeof(ih);
    ih.biWidth = kW;
    ih.biHeight = -kH;
    ih.biPlanes = 1;
    ih.biBitCount = 32;
    fh.bfType = 0x4D42;
    fh.bfOffBits = sizeof(fh) + sizeof(ih);
    fh.bfSize = fh.bfOffBits + kW * kH * 4;
    HANDLE f = CreateFile(path, GENERIC_WRITE, 0, NULL, CREATE_ALWAYS, 0, NULL);
    DWORD put;
    if (f == INVALID_HANDLE_VALUE)
        return;
    GdiFlush();
    WriteFile(f, &fh, sizeof(fh), &put, NULL);
    WriteFile(f, &ih, sizeof(ih), &put, NULL);
    WriteFile(f, s_px, kW * kH * 4, &put, NULL);
    CloseHandle(f);
}

static void ShotDue()
{
    if (!s_shot[0] || GetTickCount() - s_shotAt < s_shotMs)
        return;
    SaveShot(s_shot);
    Log("shot: %S", s_shot);
    s_shot[0] = 0;
    PostMessage(s_wnd, WM_CLOSE, 0, 0);
}
#endif

static void Blit()   // (the PC: its /shot taken when due)
{
    HDC dc = GetDC(s_wnd);
    BitBlt(dc, 0, 0, kW, kH, s_mem, 0, 0, SRCCOPY);
    ReleaseDC(s_wnd, dc);
#ifndef UNDER_CE
    ShotDue();
#endif
}

// ---- the sound: on the unit through the MCU's voice channel as a navigator's prompt (DoomCE's way, its 2026-12-20
// fix: held only while the game runs in front; hidden, paused, the menu - silence and the channel let go)

static void VoiceChannel(bool on)
{
    HWND h = FindWindow(NULL, L"RadioCommWindow");
    if (h)
        PostMessage(h, 0x101D, on ? 1 : 0, 0);
    else if (s_addon.vh && IsWindow(s_addon.vh))
        VhapSend(s_addon.vh, s_wnd, L"voice\ton=%d", on ? 1 : 0);
}

static void Sound(bool live)
{
    live = live && s_sndOn;
    SndMute(!live);
    if (live != s_voiceOn) {
        s_voiceOn = live;
        VoiceChannel(live);
    }
}

// ---- the car's data: the steering wheel, the speed (DoomCE's)

static bool GpsRead(GpsState* st)   // VestaHome's (or another program's) GPS from the shared memory "VestaGPS"
{
    static HANDLE map;
    static const GpsShm* shm;
    if (!shm) {
        map = CreateFileMapping(INVALID_HANDLE_VALUE, NULL, PAGE_READWRITE, 0, sizeof(GpsShm), VGPS_SHM_NAME);
        if (!map)
            return false;
        if (GetLastError() != ERROR_ALREADY_EXISTS) {   // (nobody publishes: not made by us)
            CloseHandle(map);
            map = NULL;
            return false;
        }
        shm = (const GpsShm*)MapViewOfFile(map, FILE_MAP_READ, 0, 0, 0);
        if (!shm)
            return false;
    }
    for (int i = 0; i < 5 && shm->magic == VGPS_MAGIC; i++) {
        LONG seq = shm->seq;
        if (seq & 1)
            continue;
        *st = shm->state;
        if (shm->seq == seq)
            return true;
    }
    return false;
}

static void ReadCar(DWORD now)
{
#ifdef UNDER_CE
    VCan3 c;
    DWORD age;
    bool can = VCan3ShmGet(&c, &age) && age < 1000;
    s_wheelKnown = can && c.hasWheel && c.wheel;
    s_wheel10 = s_wheelKnown ? (c.wheel - 32767) * 10 / 15 : 0;
    s_speedKnown = can && c.hasCar;
    s_kmh = s_speedKnown ? (c.carKmh100 + 50) / 100 : 0;
    GpsState g;
    if (GpsRead(&g)) {
        if (!s_wheelKnown && g.angTick && now - g.angTick < 1000) {   // the CAN panel's "@ANG" on the GPS port
            s_wheelKnown = true;
            s_wheel10 = g.angle10;
        }
        if (!s_speedKnown && g.carTick && now - g.carTick < 2000) {
            s_speedKnown = true;
            s_kmh = g.carSpeed;
        }
        if (g.valid && now - g.fixTick < 3000 && g.speedKmh > 5 && g.speedKmh > s_kmh) {   // the GPS sees it move
            s_kmh = (int)g.speedKmh;
            s_speedKnown = true;
        }
    }
#else
    (void)now;
    s_wheelKnown = false;
    s_speedKnown = true;
    s_kmh = s_pcMoving ? 20 : 0;
#endif
}

// ---- the input: the pad, the wheel, its keys, the touch, the keyboard

static unsigned long s_stuck;      // the pad's buttons down since it came (Unstuck)

static void PadRead()   // the pad's state; attached / gone logged once each
{
    bool now = VPadRead(&s_pad);
    if (now != s_padWas) {
        s_padWas = now;
        s_stuck = now ? s_pad.st.buttons : 0;
        if (now)
            Log("pad: %04lX:%04lX, %lu reports, buttons down %08lX", s_pad.vid, s_pad.pid, s_pad.reports, s_stuck);
        else
            Log("pad: none");
    }
    s_pad.st.buttons = Unstuck(&s_stuck, s_pad.st.buttons);
}

static int Input(bool* menu)
{
    DWORD now = GetTickCount();
    PadRead();
    bool padMenu = false;
    int nes = s_padWas ? NesOfPad(s_map, s_pad.st, &padMenu) : 0;
    if (s_wheelKnown && s_wheelDead10 > 0)
        nes |= NesOfWheel(s_wheel10, s_wheelDead10);
    nes |= (long)(s_tapA - now) > 0 ? NES_A : 0;
    nes |= (long)(s_tapB - now) > 0 ? NES_B : 0;
    *menu = padMenu || s_touchMenu || s_keyMenu;
    return nes | s_touchNes | s_keyNes;
}

// ---- the screens: the ROMs, none, the gate's pause, the menu

enum { kRowY = 90, kRowH = 52, kRows = 6, kRowW = 520, kExitW = 110, kExitH = 70, kPageX = 690 };

static void Notice(const wchar_t* title, const wchar_t* text)   // a screen of a title and a line, «Выход»
{
    Fill(0, 0, kW, kH, 0x101010);
    Button(0, 0, kExitW, kExitH, L"Выход", 0x303030, s_btn);
    Text(title, 0, 120, kW, 70, s_big, RGB(255, 210, 80), DT_CENTER | DT_VCENTER | DT_SINGLELINE);
    Text(text, 60, 210, kW - 120, 200, s_mid, RGB(230, 230, 230), DT_CENTER | DT_TOP | DT_WORDBREAK);
}

static void PadHint(int y)
{
    Text(s_padWas ? L"Геймпад подключён" : L"Геймпад не найден: вставьте его в USB ГУ (уже вставлен — выньте и "
         L"вставьте снова)", 20, y, kW - 40, 30, s_small, s_padWas ? RGB(140, 255, 160) : RGB(180, 180, 180),
         DT_CENTER | DT_TOP | DT_SINGLELINE);
}

static void DrawPick()
{
    Fill(0, 0, kW, kH, 0x101010);
    Button(0, 0, kExitW, kExitH, L"Выход", 0x303030, s_btn);
    Text(L"Во что играем?", 0, 12, kW, 60, s_big, RGB(255, 210, 80), DT_CENTER | DT_VCENTER | DT_SINGLELINE);
    s_top = ListTop(s_sel, s_nroms, kRows, s_top);
    for (int i = 0; i < kRows && s_top + i < s_nroms; i++) {
        int at = s_top + i;
        Button((kW - kRowW) / 2, kRowY + i * kRowH, kRowW, kRowH, s_roms[at].name, at == s_sel ? 0x2A5A90 : 0x303030,
               s_mid);
    }
    if (s_nroms > kRows) {
        ArrowButton(kPageX, kRowY, kW - kPageX, kRowH * 3, 0, -1, 0x303030);
        ArrowButton(kPageX, kRowY + kRowH * 3, kW - kPageX, kRowH * 3, 0, 1, 0x303030);
    }
    PadHint(kH - 40);
}

static void DrawNoRom()
{
    Notice(L"Нет игр", L"Положите свои игры NES (*.nes) в папку ROMs на карте памяти или USB-диске "
           L"(\\SDMemory\\ROMs, \\USBDevice\\ROMs) и откройте снова");
    PadHint(kH - 40);
}

static void DrawPause()
{
    static const wchar_t* const kWhy[][2] = {
        { L"", L"" },
        { L"Машина стоит,\nручник поднят?", L"Играть можно только на стоянке" },
        { L"Только на стоянке", L"Машина едет: игра на паузе" },
    };
    if (NesOpened())
        DrawNes();
    Fill(0, 0, s_x0, kH, 0);
    Fill(s_x0 + s_pw, 0, kW - s_x0 - s_pw, kH, 0);
    Veil(0, 0, kW, kH);
    Veil(0, 0, kW, kH);
    s_barsDirty = true;
    Button(0, 0, kExitW, kExitH, L"Выход", 0x303030, s_btn);
    int g = s_gate.gate;
    if (g == GATE_PLAY) {
        Text(L"Поехали!", 0, 150, kW, 80, s_big, RGB(140, 255, 160), DT_CENTER | DT_VCENTER | DT_SINGLELINE);
        return;
    }
    Text(kWhy[g][0], 0, 40, kW, 130, s_big, RGB(255, 210, 80), DT_CENTER | DT_TOP);
    Text(g == GATE_ASK && s_saidNo ? L"Остановитесь и поднимите ручник, тогда — «Да»" : kWhy[g][1], 40, 180, kW - 80,
         40, s_mid, RGB(230, 230, 230), DT_CENTER | DT_TOP | DT_WORDBREAK);
    if (g == GATE_ASK) {   // «Нет» left ("previous", B), «Да» right ("next", A)
        Button(8, 360, 160, 112, L"Нет", 0x8A2020, s_big);
        Button(kW - 168, 360, 160, 112, L"Да", 0x208A30, s_big);
    }
    Text(L"Геймпад USB, или кнопки руля: «следующий трек» — A, «предыдущий» — B, руль — влево/вправо. "
         L"На экране: крестовина слева, A, B, «Старт», «Выбор» справа, «Меню» — сохранить, загрузить, выйти",
         60, 240, kW - 120, 110, s_small, RGB(200, 200, 200), DT_CENTER | DT_TOP | DT_WORDBREAK);
}

static const wchar_t* const kMenuText[kMenuItems] = {
    L"Продолжить", L"Сохранить игру", L"Загрузить игру", L"Сброс", L"Другая игра", L"Выход"
};
enum { kMenuX = 230, kMenuY = 40, kMenuW = 340, kMenuH = 58 };

static void DrawMenu()
{
    DrawNes();
    Veil(s_x0, 0, s_pw, kH);
    Veil(s_x0, 0, s_pw, kH);
    s_barsDirty = true;
    Bars();
    for (int i = 0; i < kMenuItems; i++) {
        bool off = i == MI_LOAD && !NesHasState(s_save);
        Button(kMenuX, kMenuY + i * kMenuH, kMenuW, kMenuH, kMenuText[i], i == s_menuSel ? 0x2A5A90 : 0x303030,
               s_mid);
        if (off)
            Veil(kMenuX, kMenuY + i * kMenuH, kMenuW, kMenuH);
    }
    if (s_note)
        Text(s_note, s_x0, kMenuY + kMenuItems * kMenuH + 8, s_pw, 30, s_small, RGB(230, 230, 230),
             DT_CENTER | DT_TOP | DT_SINGLELINE);
}

// ---- the game started, ended

static void SaveBattery()
{
    if (NesOpened() && NesSaveBattery(s_save))
        Log("saved the battery memory");
}

static void StartRom(int i)
{
    char err[120];
    if (!NesOpen(s_roms[i].path, err, sizeof(err))) {
        Log("rom %S: %s", s_roms[i].path, err);
        Notice(L"Игра не открылась", s_roms[i].name);
        Blit();
        Sleep(2000);
        return;
    }
    s_rom = i;
    SavePath(s_roms[i]);
    NesLoadBattery(s_save);
    Log("rom %S, battery %d", s_roms[i].path, NesHasBattery() ? 1 : 0);
    s_scr = SC_GAME;
    s_menu = false;
    s_barsDirty = true;
    GateInit(&s_gate);
#ifndef UNDER_CE
    GateAnswer(&s_gate, s_pcYes);
#endif
}

static void EndRom()
{
    SaveBattery();
    NesClose();
    s_rom = -1;
    s_scr = s_nroms ? SC_PICK : SC_NOROM;
}

static void Quit();
static void Answer(bool yes);

static void MenuDo(int item)
{
    s_note = NULL;
    switch (item) {
    case MI_CONTINUE: s_menu = false; s_barsDirty = true; break;
    case MI_SAVE:     s_note = NesSaveState(s_save) ? L"Игра сохранена" : L"Не сохранилось"; break;
    case MI_LOAD:
        if (NesHasState(s_save)) {
            bool ok = NesLoadState(s_save);
            s_menu = !ok;
            s_note = ok ? NULL : L"Не загрузилось";
            s_barsDirty = true;
        }
        break;
    case MI_RESET:    NesReset(); s_menu = false; s_barsDirty = true; break;
    case MI_OTHER:    EndRom(); break;
    default:          Quit(); break;
    }
    Log("menu: %d", item);
}

static ListMove ListInput(int* sel, int n, int nes, bool menuKey, int dtMs)   // the cursor moved; chosen / back out
{
    ListMove m = ListStep(&s_list, nes, menuKey, dtMs);
    *sel = ListMoveSel(*sel, n, m);
    return m;
}

static void MenuStep(int nes, bool menuKey, int dtMs)
{
    ListMove m = ListInput(&s_menuSel, kMenuItems, nes, menuKey, dtMs);
    if (m == LIST_CHOOSE || m == LIST_BACK)
        MenuDo(m == LIST_BACK ? MI_CONTINUE : s_menuSel);
}

static void PickStep(int nes, bool menuKey, int dtMs)
{
    if (ListInput(&s_sel, s_nroms, nes, menuKey, dtMs) == LIST_CHOOSE && s_nroms)
        StartRom(s_sel);
}

// ---- the frame

// Another window over the game (VestaHome, a player): it stands, its sound and the MCU's voice channel let go - held,
// the MCU gives the volume knob to the navigator's voice and sends no wheel keys (DoomCE, HU 2026-12-20)
static bool InFront()
{
#ifdef UNDER_CE
    return GetForegroundWindow() == s_wnd;
#else
    return true;
#endif
}

static DWORD Us()   // a clock in microseconds (the performance counter; wraps after ~71 min - only differences used)
{
    static LARGE_INTEGER f;
    LARGE_INTEGER c;
    if (!f.QuadPart && !QueryPerformanceFrequency(&f))
        f.QuadPart = 1;
    if (f.QuadPart == 1 || !QueryPerformanceCounter(&c))
        return GetTickCount() * 1000;
    return (DWORD)(c.QuadPart / f.QuadPart * 1000000 + c.QuadPart % f.QuadPart * 1000000 / f.QuadPart);
}

static void CountFrame(DWORD emuUs, DWORD drawUs)   // the log: frames a second, the CPU's time, every 10 s of play
{
    DWORD now = GetTickCount();
    s_frames++;
    s_emuUs += emuUs;
    s_drawUs += drawUs;
    if (!s_since)
        s_since = now;
    DWORD span = now - s_since;
    if (span < 10000)
        return;
    Log("fps %lu.%lu, CPU: emulation %lu ms a second, picture %lu ms a second, sound queued %d", s_frames * 10000 /
        span / 10, s_frames * 10000 / span % 10, s_emuUs / span, s_drawUs / span, SRingCount(&s_ring));
    s_frames = s_emuUs = s_drawUs = 0;
    s_since = now;
}

static void RunFrames(int n, int nes)   // n NES frames, the last one drawn; their sound into the ring
{
    static short snd[2048];
    for (int i = 0; i < n; i++) {
        NesFrame(nes, i == n - 1);
        int got = NesSamples(snd, 2048);
        SndLock();
        if (SRingCount(&s_ring) < kRingLen / 2)   // (more than ~90 ms queued: this frame's dropped - no lag)
            SRingPut(&s_ring, snd, got);
        SndUnlock();
    }
}

static void Play(int dtMs, int nes)
{
    static unsigned long owed;
    int n = FramesDue(&owed, dtMs);
    if (!n) {
        DWORD rest = (kFrameUs - owed) / 1000;
        Sleep(rest > 1 ? rest - 1 : 1);
        return;
    }
    DWORD t0 = Us();
    RunFrames(n, nes);
    DWORD t1 = Us();
    DrawNes();
    Bars();
    Blit();
    CountFrame(t1 - t0, Us() - t1);
}

static void Paused(int nes, bool menuKey, int dtMs)   // the gate's question: the pad's A - «Да», B - «Нет»
{
    ListMove m = ListStep(&s_list, nes, menuKey, dtMs);
    if (s_gate.gate == GATE_ASK && (m == LIST_CHOOSE || m == LIST_BACK))
        Answer(m == LIST_CHOOSE);
    Sound(false);
    DrawPause();
    Blit();
    Sleep(kIdleMs);
}

static void MenuFrame(int nes, bool menuKey, int dtMs)
{
    Sound(false);
    MenuStep(nes, menuKey, dtMs);
    if (s_menu && s_scr == SC_GAME) {
        DrawMenu();
        Blit();
        Sleep(kIdleMs);
    }
}

static void GameFrame(int dtMs)
{
    GateIn gi = { s_speedKnown, s_kmh, false };
    bool menuKey;
    int nes = Input(&menuKey);
    s_running = GateStep(&s_gate, gi, dtMs) && InFront();
    if (s_gate.gate == GATE_MOVING)
        s_saidNo = false;
    if (!s_running) {
        Paused(nes, menuKey, dtMs);
        return;
    }
    if (!s_menu && menuKey && !(s_list.last & 0x100)) {   // (the menu key's press: the menu, from the next frame)
        s_menu = true;
        s_menuSel = 0;
        s_note = NULL;
        SaveBattery();
        s_list.last = nes | 0x100;
        return;
    }
    if (s_menu) {
        MenuFrame(nes, menuKey, dtMs);
        return;
    }
    s_list.last = nes | (menuKey ? 0x100 : 0);
    Sound(true);
    Play(dtMs, nes);
}

static void Frame()
{
    DWORD now = GetTickCount();
    int dtMs = s_last ? (int)(now - s_last) : kIdleMs;
    s_last = now;
    ReadCar(now);
    if (s_scr == SC_GAME && NesOpened()) {
        GameFrame(dtMs);
        return;
    }
    Sound(false);
    bool menuKey;
    int nes = Input(&menuKey);
    if (s_scr == SC_PICK) {
        PickStep(nes, menuKey, dtMs);
        if (s_scr == SC_PICK)
            DrawPick();
    } else {
        DrawNoRom();
    }
    Blit();
    Sleep(kIdleMs);
}

// ---- the window and VestaHome

static void Send(const wchar_t* fmt, ...)
{
    va_list a;
    va_start(a, fmt);
    VhapSendV(s_addon.vh, s_addon.self, fmt, a);
    va_end(a);
}

static void Show(bool on)
{
    s_shown = on;
    if (!on) {
        Sound(false);
        SaveBattery();
    }
    bool front = true;
    int how = SW_SHOW;
#ifndef UNDER_CE
    front = !s_pcBg;
    how = front ? SW_SHOW : SW_SHOWMINNOACTIVE;
#endif
    ShowWindow(s_wnd, on ? how : SW_HIDE);
    if (on) {
        if (front)
            SetForegroundWindow(s_wnd);
        s_last = 0;
        s_barsDirty = true;
        GateInit(&s_gate);   // (asked again)
#ifndef UNDER_CE
        GateAnswer(&s_gate, s_pcYes);
#endif
    }
}

static void Shutdown()
{
    static bool done;
    if (done)
        return;
    done = true;
    SaveBattery();
    Sound(false);
    SndClose();
#ifndef UNDER_CE
    PcPadStop();
#endif
    if (s_addon.vh && IsWindow(s_addon.vh))
        Send(L"back");
    Log("end");
}

static void Quit()
{
    Shutdown();
    DestroyWindow(s_wnd);
}

static void Answer(bool yes)
{
    GateAnswer(&s_gate, yes);
    s_saidNo = !yes;
}

static void Key(int code, int st, int kind)   // the wheel's keys: 9 next (A), 8 previous (B); the others the unit's
{
    if (code != kKeyNext && code != kKeyPrev)
        return;
    s_reply = 2;   // (taken, the press and the letting go: VestaHome changes no track)
    if (st != 1 || kind != 1)   // the unit sends a short press only as its letting go (DoomCE, HU 2026-12-20)
        return;
    if (s_scr == SC_GAME && !s_running && s_gate.gate == GATE_ASK) {
        Answer(code == kKeyNext);
        return;
    }
    if (s_scr == SC_PICK || (s_scr == SC_GAME && s_menu)) {   // the lists: "next" - down, "previous" - choose
        if (code == kKeyNext && s_scr == SC_PICK)
            s_sel = ListMoveSel(s_sel, s_nroms, LIST_DOWN);
        else if (code == kKeyNext)
            s_menuSel = ListMoveSel(s_menuSel, kMenuItems, LIST_DOWN);
        else if (s_scr == SC_PICK && s_nroms)
            StartRom(s_sel);
        else if (s_scr == SC_GAME)
            MenuDo(s_menuSel);
        return;
    }
    DWORD until = GetTickCount() + kTapMs;
    if (code == kKeyNext)
        s_tapA = until;
    else
        s_tapB = until;
}

static void Receive(const wchar_t* cmd)
{
    wchar_t v[16];
    if (!wcsncmp(cmd, L"welcome", 7)) {
        Send(L"screen\tid=game\ttitle=Ретро-игры\ticon=game\tnav=1\town=1");
        Send(L"window\tscreen=game\thwnd=%08X", (unsigned)(UINT_PTR)s_wnd);
        Send(L"subscribe\twhat=keys");
    } else if (!wcsncmp(cmd, L"quit", 4)) {
        Shutdown();
        ExitProcess(0);
    } else if (!wcsncmp(cmd, L"screen.open", 11)) {
        Show(true);
    } else if (!wcsncmp(cmd, L"screen.close", 12)) {
        Show(false);
    } else if (!wcsncmp(cmd, L"key\t", 4) && s_shown) {
        int code = VhapField(cmd, L"code", v, 16) ? _wtoi(v) : -1;
        int st = VhapField(cmd, L"st", v, 16) ? _wtoi(v) : -1;
        int kind = VhapField(cmd, L"kind", v, 16) ? _wtoi(v) : -1;
        Key(code, st, kind);
    }
}

static bool ExitTap(int x, int y)
{
    return x < kExitW && y < kExitH;
}

static void PickTap(int x, int y)
{
    if (ExitTap(x, y)) {
        Quit();
        return;
    }
    if (s_scr != SC_PICK)
        return;
    if (x >= kPageX && s_nroms > kRows) {   // a page up / down
        int step = y < kRowY + kRowH * 3 ? -kRows : kRows;
        s_sel = s_sel + step < 0 ? 0 : s_sel + step >= s_nroms ? s_nroms - 1 : s_sel + step;
        return;
    }
    int i = (y - kRowY) / kRowH;
    if (y >= kRowY && i < kRows && x >= (kW - kRowW) / 2 && x < (kW + kRowW) / 2 && s_top + i < s_nroms) {
        s_sel = s_top + i;
        StartRom(s_sel);
    }
}

static void PauseTap(int x, int y)
{
    if (ExitTap(x, y))
        Quit();
    else if (s_gate.gate == GATE_ASK && y > 360 && x < 168)
        Answer(false);
    else if (s_gate.gate == GATE_ASK && y > 360 && x > kW - 168)
        Answer(true);
}

static void MenuTap(int x, int y)
{
    int i = (y - kMenuY) / kMenuH;
    if (x >= kMenuX && x < kMenuX + kMenuW && y >= kMenuY && i < kMenuItems) {
        s_menuSel = i;
        MenuDo(i);
    } else if (x < s_x0 && y < kH / kBarRows) {
        MenuDo(MI_CONTINUE);   // «Меню» again
    }
}

static void TouchDown(int x, int y)
{
    if (s_scr != SC_GAME)
        PickTap(x, y);
    else if (!s_running)
        PauseTap(x, y);
    else if (s_menu)
        MenuTap(x, y);
    else
        s_touchNes = TouchNes(x, y, s_x0, s_pw, kW, kH, &s_touchMenu);
}

static void TouchUp()
{
    s_touchNes = 0;
    s_touchMenu = false;
}

#ifndef UNDER_CE
static int NesOfVk(WPARAM k, bool* menu)   // (the PC) the keyboard as the NES pad
{
    static const struct { WPARAM vk; int nes; } kKeys[] = {
        { VK_UP, NES_UP }, { VK_DOWN, NES_DOWN }, { VK_LEFT, NES_LEFT }, { VK_RIGHT, NES_RIGHT }, { 'X', NES_A },
        { 'Z', NES_B }, { VK_RETURN, NES_START }, { VK_TAB, NES_SELECT }, { VK_SHIFT, NES_SELECT },
    };
    *menu = k == VK_ESCAPE;
    for (int i = 0; i < sizeof(kKeys) / sizeof(kKeys[0]); i++)
        if (kKeys[i].vk == k)
            return kKeys[i].nes;
    return 0;
}

static void PcKey(WPARAM k, bool down, LPARAM lp)
{
    bool menu;
    int nes = NesOfVk(k, &menu);
    s_keyNes = down ? s_keyNes | nes : s_keyNes & ~nes;
    if (menu)
        s_keyMenu = down;
    if (!down || (lp & 0x40000000))
        return;
    if (k == VK_OEM_6)
        Key(kKeyNext, 1, 1);   // ']': the wheel's "next"
    else if (k == VK_OEM_4)
        Key(kKeyPrev, 1, 1);   // '[': the wheel's "previous"
    else if (k == VK_F11)
        s_pcMoving = !s_pcMoving;
    else if (!s_running && s_scr == SC_GAME && (k == 'Y' || k == 'N'))
        Answer(k == 'Y');
}
#endif

static LRESULT CALLBACK WndProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp)
{
    if (msg == WM_COPYDATA) {
        s_reply = TRUE;
        VhapAddonMsg(&s_addon, msg, wp, lp);
        return s_reply;
    }
    if (VhapAddonMsg(&s_addon, msg, wp, lp))
        return 0;
    switch (msg) {
    case WM_LBUTTONDOWN:
        TouchDown((short)LOWORD(lp), (short)HIWORD(lp));
        return 0;
    case WM_LBUTTONUP:
        TouchUp();
        return 0;
#ifndef UNDER_CE
    case WM_KEYDOWN:
    case WM_KEYUP:
        PcKey(wp, msg == WM_KEYDOWN, lp);
        return 0;
    case WM_CLOSE:
        Shutdown();
        DestroyWindow(hwnd);
        return 0;
#endif
    case WM_ERASEBKGND:
        return 1;
    case WM_PAINT: {
        PAINTSTRUCT ps;
        HDC dc = BeginPaint(hwnd, &ps);
        BitBlt(dc, 0, 0, kW, kH, s_mem, 0, 0, SRCCOPY);
        EndPaint(hwnd, &ps);
        return 0;
    }
    case WM_DESTROY:
        PostQuitMessage(0);
        return 0;
    }
    return DefWindowProc(hwnd, msg, wp, lp);
}

static bool Surface()   // the 32-bit picture drawn into
{
    BITMAPINFO bi;
    memset(&bi, 0, sizeof(bi));
    bi.bmiHeader.biSize = sizeof(bi.bmiHeader);
    bi.bmiHeader.biWidth = kW;
    bi.bmiHeader.biHeight = -kH;
    bi.bmiHeader.biPlanes = 1;
    bi.bmiHeader.biBitCount = 32;
    bi.bmiHeader.biCompression = BI_RGB;
    void* bits = NULL;
    HDC dc = GetDC(NULL);
    s_bmp = CreateDIBSection(dc, &bi, DIB_RGB_COLORS, &bits, NULL, 0);
    s_mem = CreateCompatibleDC(dc);
    ReleaseDC(NULL, dc);
    if (!s_bmp || !s_mem)
        return false;
    SelectObject(s_mem, s_bmp);
    s_px = (DWORD*)bits;
    memset(s_px, 0, kW * kH * 4);
    s_big = Font(48, true);
    s_mid = Font(24, true);
    s_small = Font(18, false);
    s_btn = Font(18, true);
    return true;
}

static void Settings()
{
    PadMapDefaults(&s_map);
    s_map.a = IniButtons("pad_a", s_map.a);
    s_map.b = IniButtons("pad_b", s_map.b);
    s_map.select = IniButtons("pad_select", s_map.select);
    s_map.start = IniButtons("pad_start", s_map.start);
    s_map.menu = IniButtons("pad_menu", s_map.menu);
    s_wheelDead10 = IniInt("wheel_dpad", 1) ? IniInt("wheel_dead", 25) * 10 : 0;
    s_sndOn = IniInt("sound", 1) != 0;
#ifdef UNDER_CE
    s_aspect = IniInt("aspect", 1) != 0;   // (the unit's pixels: always, unless told)
#endif
}

static void Args(const wchar_t* cmd)   // /aspect; the PC's tries: /yes /moving /bg /rom name /shot file ms
{
    s_aspect = wcsstr(cmd, L"/aspect") != NULL;
#ifndef UNDER_CE
    const wchar_t* p;
    s_pcYes = wcsstr(cmd, L"/yes") != NULL;
    s_pcMoving = wcsstr(cmd, L"/moving") != NULL;
    s_pcBg = wcsstr(cmd, L"/bg") != NULL;
    if ((p = wcsstr(cmd, L"/shot ")) != NULL) {
        swscanf(p + 6, L"%259s %lu", s_shot, &s_shotMs);
        if (!wcschr(s_shot, L'\\') && !wcschr(s_shot, L':')) {
            wchar_t t[MAX_PATH];
            _snwprintf(t, MAX_PATH, L"%s%s", s_exeDir, s_shot);
            wcscpy(s_shot, t);
        }
        s_shotAt = GetTickCount();
    }
#endif
}

static void ChooseRom(const wchar_t* cmd)   // the list; the PC's /rom name: that one at once
{
    FindRoms();
    s_scr = s_nroms ? SC_PICK : SC_NOROM;
    const wchar_t* p = wcsstr(cmd, L"/rom ");
    wchar_t name[64];
    if (!p || swscanf(p + 5, L"%63s", name) != 1)
        return;
    for (int i = 0; i < s_nroms; i++)
        if (!_wcsicmp(s_roms[i].name, name))
            StartRom(i);
}

static void Loop()
{
    MSG m;
    for (;;) {
        if (s_shown && !IsWindowVisible(s_wnd)) {   // hidden by VestaHome itself (MUTE twice): no screen.close then
            Log("hidden");
            Show(false);
        }
        if (!s_shown) {   // hidden: nothing to draw, wait; shown again without screen.open (VestaHome's tile) - on
            if (!PeekMessage(&m, NULL, 0, 0, PM_REMOVE)) {
                Sleep(200);
                if (IsWindowVisible(s_wnd))
                    Show(true);
                continue;
            }
            if (m.message == WM_QUIT)
                return;
            TranslateMessage(&m);
            DispatchMessage(&m);
            continue;
        }
        bool quit = false;
        while (PeekMessage(&m, NULL, 0, 0, PM_REMOVE)) {
            if (m.message == WM_QUIT)
                quit = true;
            TranslateMessage(&m);
            DispatchMessage(&m);
        }
        if (quit)
            return;
        Frame();
    }
}

#ifdef UNDER_CE
int WINAPI WinMain(HINSTANCE inst, HINSTANCE, LPWSTR cmd, int)
#else
int WINAPI wWinMain(HINSTANCE inst, HINSTANCE, LPWSTR cmd, int)
#endif
{
    HWND other = FindWindow(L"RetroCE_Wnd", NULL);
    if (other) {   // one copy: the running one in front
        SetForegroundWindow(other);
        return 0;
    }
    DWORD n = GetModuleFileName(NULL, s_exeDir, MAX_PATH);
    while (n && s_exeDir[n - 1] != L'\\')
        n--;
    s_exeDir[n] = 0;
    IniLoad();
    Args(cmd);
    Settings();
    Log("start %S", cmd);
    DriverKeys();
    Scale();
    GateInit(&s_gate);
    WNDCLASS wc;
    memset(&wc, 0, sizeof(wc));
    wc.lpfnWndProc = WndProc;
    wc.hInstance = inst;
    wc.lpszClassName = L"RetroCE_Wnd";
    RegisterClass(&wc);
#ifdef UNDER_CE
    s_wnd = CreateWindow(L"RetroCE_Wnd", L"RetroCE", WS_POPUP, 0, 0, kW, kH, NULL, NULL, inst, NULL);
#else
    RECT r = { 0, 0, kW, kH };
    AdjustWindowRect(&r, WS_OVERLAPPED | WS_CAPTION | WS_SYSMENU, FALSE);
    s_wnd = CreateWindow(L"RetroCE_Wnd", L"RetroCE (PC)", WS_OVERLAPPED | WS_CAPTION | WS_SYSMENU, 40, 40,
                         r.right - r.left, r.bottom - r.top, NULL, NULL, inst, NULL);
    PcPadStart(Log);
#endif
    if (!s_wnd || !Surface())
        return 1;
    SndOpen(&s_ring);
    s_addon.self = s_wnd;
    ChooseRom(cmd);
    // an add-on in VestaHome's folder waits to be opened; anywhere else it is a program of its own
    bool addon = wcsstr(s_exeDir, L"\\VHPlugins\\") != NULL && FindWindow(L"VestaHome_Wnd", NULL);
    VhapHello(&s_addon);
    SetTimer(s_wnd, VHAP_TIMER_FIND, 3000, NULL);
    if (!addon)
        Show(true);
    Loop();
    Shutdown();
    return 0;
}
