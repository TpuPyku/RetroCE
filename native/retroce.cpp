// retroce.cpp - RetroCE's own code, MIT licence (LICENSE-MIT). NES and Sega games on the Lada Vesta's head unit, a
// VestaHome add-on with its own window. Built twice: RetroCE.exe - the add-on, the list, the NES (with QuickNES and
// VestaCore: GPL as a whole) - and RetroMD.exe (RETRO_MD: the Sega consoles with PicoDrive, under its non-commercial
// licence), which RetroCE.exe starts for a Sega game: the cores' licences do not mix in one program.
// The player's own ROMs from the cards (ROMs folders), a USB gamepad through our driver VestaPad.dll (VestaCore vpad;
// RetroCE writes its registry key at every start: the unit forgets the registry each boot), the touch bars beside the
// picture. For the back seats, driving too (the user 2026-12-20): no speed gate, no steering wheel, no wheel keys (the
// driver's media keys stay the unit's); each time shown it asks "you are a passenger?" with the safety text.
// The battery saves and one state per game on the card beside the ROM (saves\). PC build (RetroCEPC.exe): the PC's
// gamepad through Windows' HID API published the same way (VestaCore vpadpc), the keyboard. Windows CE 6 ARM (COREDLL only)
// and the desktop, VS2005.
#include <windows.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "rbind.h"
#include "rcore.h"
#include "rfile.h"
#include "rpad.h"
#include "sndout.h"
#ifndef RETRO_MD
#include "vhap.h"
#include "vlogdir.h"
#include "vlogfile.h"
#include "vpadcfg.h"
#endif
#if !defined(UNDER_CE) && !defined(RETRO_MD)
#include "vpadpc.h"
#endif

enum { kW = 800, kH = 480, kIdleMs = 33 };

// ---- the log (only with VestaHome's logs switch on: \SDMMC\VestaLogs.on; the PC: always, beside the exe)

static wchar_t s_exeDir[MAX_PATH];

// ---- the two programs: RetroCE.exe starts RetroMD.exe for a Sega game (/child <its window> /path <the ROM>); the
// child hands it its log lines and the voice channel (WM_COPYDATA kRelay: "log\t...", "voice\ton=N"), RetroCE.exe tells
// it to show or hide (kMsgShow, wParam 1 / 0); the child's exit code: back to the list, or the end of both.
enum { kRelay = 0x524D4431, kMsgShow = WM_APP + 1, kExitList = 0, kExitQuit = 2 };
static HWND   s_wnd;
static int    s_exitCode = kExitList;
#ifdef RETRO_MD
static const wchar_t kClass[] = L"RetroMD_Wnd";
static HWND   s_parent;

static void Relay(const wchar_t* text)
{
    if (!s_parent || !IsWindow(s_parent))
        return;
    COPYDATASTRUCT cd;
    cd.dwData = kRelay;
    cd.cbData = (DWORD)(wcslen(text) + 1) * sizeof(wchar_t);
    cd.lpData = (void*)text;
    SendMessage(s_parent, WM_COPYDATA, (WPARAM)s_wnd, (LPARAM)&cd);
}
#else
static const wchar_t kClass[] = L"RetroCE_Wnd";
static HANDLE s_child;   // RetroMD.exe running a Sega game
#endif

static void LogLine(const char* text)
{
#ifdef UNDER_CE
    if (GetFileAttributes(L"\\SDMMC\\VestaLogs.on") == 0xFFFFFFFF)
        return;
#endif
    wchar_t w[400];
    MultiByteToWideChar(CP_UTF8, 0, text, -1, w, 400);
    w[399] = 0;
#ifdef RETRO_MD
    wchar_t r[420];
    _snwprintf(r, 420, L"log\tRetroMD: %s", w);
    r[419] = 0;
    Relay(r);
#else
    wchar_t dir[MAX_PATH];
    if (LogDir(dir, s_exeDir))
        VLogAppend(dir, L"RetroCE", w, 256 * 1024);
#endif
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

// ---- the settings: RetroCE.ini beside the exe (key=value lines); the screen «Кнопки» writes its keys there (the
// global binding) or into the game's saves\<name>.pad

static char s_ini[2048];

static void ReadText(const wchar_t* path, char* text, int cap)   // "" - none
{
    HANDLE f = CreateFile(path, GENERIC_READ, FILE_SHARE_READ, NULL, OPEN_EXISTING, 0, NULL);
    DWORD got = 0;
    if (f != INVALID_HANDLE_VALUE) {
        ReadFile(f, text, cap - 1, &got, NULL);
        CloseHandle(f);
    }
    text[got] = 0;
}

static void IniPath(wchar_t* path)
{
    _snwprintf(path, MAX_PATH, L"%sRetroCE.ini", s_exeDir);
}

static void IniLoad()
{
    wchar_t path[MAX_PATH];
    IniPath(path);
    ReadText(path, s_ini, sizeof(s_ini));
}

static int IniInt(const char* key, int dflt)
{
    char v[32];
    return IniValue(s_ini, key, v, sizeof(v)) ? atoi(v) : dflt;
}

// ---- the state

enum Screen { SC_PICK, SC_NOROM, SC_GAME };

static HDC       s_mem;
static HBITMAP   s_bmp;
static DWORD*    s_px;               // the 800 x 480 picture, 0x00RRGGBB, top-down
static HFONT     s_big, s_mid, s_small, s_btn;
static Screen    s_scr;
static bool      s_shown, s_aspect;
static int       s_x0, s_pw;         // the game's picture on the screen
static int       s_picW, s_picH;     // the game's own picture's size (the maps made for it)
static short     s_xmap[kW], s_ymap[kH];
static GateState s_gate;
static bool      s_saidNo, s_running;
static DWORD     s_last;
static bool      s_barsDirty = true;

// the car's data

// the controls
static PadMap   s_map;
static int      s_touchNes;          // held by the finger
static bool     s_touchMenu;
static int      s_keyNes;            // (the PC) the keyboard's
static bool     s_keyMenu;
static unsigned long s_keyPad;       // (the PC) the digit keys as a pad's buttons 1..10 (the binding's tries)
static ListKeys s_list;
static RPadShm  s_pads[RPAD_PLAYERS]; // pad 1, pad 2 (the driver's slots in attach order)
static bool     s_padOn[RPAD_PLAYERS];

// the ROMs
enum { kMaxRoms = 4096, kRomsStep = 256 };   // (the tester 2026-12-25: 256 cut a collection's list)
struct Rom { wchar_t path[MAX_PATH]; wchar_t name[64]; bool sega; };
static Rom* s_roms;
static int  s_romCap;                // the list's room: grown as they are found
static int  s_nroms, s_sel, s_top, s_rom = -1;
static wchar_t s_save[MAX_PATH];     // the game's saves: <ROM's folder>saves\<name> (+ .sav / .st0)

// the pause menu
enum { MI_CONTINUE, MI_SAVE, MI_LOAD, MI_RESET, MI_KEYS, MI_OTHER, MI_EXIT, kMenuItems };
static bool s_menu;
static int  s_menuSel;
static const wchar_t* s_note;        // a line under the menu (saved, loaded, failed)

// the screen «Кнопки» (rbind.h): from the list - the global binding of either console; from the pause menu - this
// game's console, for all games or this one only (its saves\<name>.pad)
#ifdef RETRO_MD
enum { kGameCon = CON_MD };
#else
enum { kGameCon = CON_NES };
#endif
static bool     s_keys, s_gameMap;   // shown; this game has its own binding
static int      s_keysCon, s_keysSel, s_wait = -1;   // the console; the cursor; the row waiting for a pad button
static BindWait s_bw;
static const wchar_t* s_keysNote;

// the sound
static SRing s_ring;
static bool  s_sndOn = true, s_voiceOn;

// the time spent (the log every 10 s)
static DWORD s_emuUs, s_drawUs, s_frames, s_since;

// VestaHome
#ifndef RETRO_MD
static void Receive(const wchar_t* cmd);
static VhapAddon s_addon = { NULL, NULL, L"id=RetroCE\tname=Ретро-игры\tver=0.3.2", Receive };
static LRESULT   s_reply;
#endif

// the PC's tries
#ifndef UNDER_CE
static bool    s_pcYes, s_pcBg;
static wchar_t s_shot[MAX_PATH];     // /shot file ms: a picture of the screen, then the end
static DWORD   s_shotMs, s_shotAt;
#endif

// ---- the driver's registry entry (VestaCore vpadcfg, the one entry every game shares): written at every start (the
// unit's registry is new each boot) for our own VestaPad.dll - RetroCE owns the driver; USBHID.DLL reads it when a HID
// device is plugged - a pad plugged before this needs plugging again. RetroCE.ini pad_driver=0: removed.

static void DriverKeys()
{
#if defined(UNDER_CE) && !defined(RETRO_MD)
    wchar_t dll[MAX_PATH];
    _snwprintf(dll, MAX_PATH, L"%sVestaPad.dll", s_exeDir);
    bool on = IniInt("pad_driver", 1) != 0 && GetFileAttributes(dll) != 0xFFFFFFFF;
    bool ok = VPadDriverSet(on ? dll : NULL);
    Log("pad driver: %s %S%s", on ? "on" : "off", dll, ok ? "" : " (the registry refused)");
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
    if (s_nroms == s_romCap) {
        Rom* more = (Rom*)realloc(s_roms, sizeof(Rom) * (s_romCap + kRomsStep));
        if (!more)
            return;
        s_roms = more;
        s_romCap += kRomsStep;
    }
    Rom& r = s_roms[s_nroms++];
    r.sega = IsSegaRom(lower);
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
    s_nroms = 0;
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

static void PadPath(wchar_t* path)   // the game's own binding: saves\<name>.pad
{
    _snwprintf(path, MAX_PATH, L"%s.pad", s_save);
    path[MAX_PATH - 1] = 0;
}

static void LoadMap(bool game)   // the binding in use: RetroCE.ini's (over the defaults), the game's own over it
{
    char own[1024] = "";
    wchar_t path[MAX_PATH];
    if (game) {
        PadPath(path);
        ReadText(path, own, sizeof(own));
    }
    s_gameMap = PadMapFor(&s_map, s_ini, own);
}

// ---- the picture

static void Scale(int w, int h)   // the screen's columns and rows to the game picture's (w x h)
{
    PictureRect(kW, kH, s_aspect, &s_x0, &s_pw);
    s_picW = w;
    s_picH = h;
    for (int x = 0; x < s_pw; x++)
        s_xmap[x] = (short)((x * 2 + 1) * w / (s_pw * 2));
    for (int y = 0; y < kH; y++)
        s_ymap[y] = (short)((y * 2 + 1) * h / (kH * 2));
}

static void Fill(int x, int y, int w, int h, DWORD c);

static void Row8(DWORD* row, const unsigned char* line, const unsigned long* pal)   // palette indices (the NES)
{
    for (int x = 0; x < s_pw; x++)
        row[x] = pal[line[s_xmap[x]]];
}

static void Row16(DWORD* row, const unsigned short* line)   // RGB565 (the Sega) to 0x00RRGGBB
{
    for (int x = 0; x < s_pw; x++) {
        DWORD v = line[s_xmap[x]];
        row[x] = (v & 0xF800) << 8 | (v & 0xE000) << 3 | (v & 0x07E0) << 5 | (v & 0x0600) >> 1 | (v & 0x1F) << 3 |
                 (v & 0x1C) >> 2;
    }
}

static void DrawPic()
{
    CorePic p;
#ifndef UNDER_CE
    GdiFlush();
#endif
    if (!CorePicture(&p)) {
        Fill(s_x0, 0, s_pw, kH, 0);
        return;
    }
    if (p.w != s_picW || p.h != s_picH)
        Scale(p.w, p.h);
    for (int y = 0; y < kH; y++) {
        DWORD* row = s_px + y * kW + s_x0;
        if (y && s_ymap[y] == s_ymap[y - 1]) {
            memcpy(row, row - kW, s_pw * 4);
            continue;
        }
        const unsigned char* line = (const unsigned char*)p.px + s_ymap[y] * p.pitch;
        if (p.pal)
            Row8(row, line, p.pal);
        else
            Row16(row, (const unsigned short*)line);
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
    Button(rx, h, rw, h, CoreSelectName(), 0x404040, s_btn);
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
#ifdef RETRO_MD
    else
        Relay(on ? L"voice\ton=1" : L"voice\ton=0");
#else
    else if (s_addon.vh && IsWindow(s_addon.vh))
        VhapSend(s_addon.vh, s_wnd, L"voice\ton=%d", on ? 1 : 0);
#endif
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

// ---- the input: the pad, the touch, the keyboard

static unsigned long s_stuck[RPAD_PLAYERS];   // each pad's buttons down since it came (Unstuck)

static void PadRead()   // the pads' states; attached / gone logged once each
{
    for (int i = 0; i < RPAD_PLAYERS; i++) {
        RPadShm& p = s_pads[i];
        bool now = RPadRead(i, &p);
        if (now != s_padOn[i]) {
            s_padOn[i] = now;
            s_stuck[i] = now ? p.st.buttons : 0;
            if (now)
                Log("pad %d: %04lX:%04lX, %lu reports, buttons down %08lX", i + 1, p.vid, p.pid, p.reports, s_stuck[i]);
            else
                Log("pad %d: none", i + 1);
        }
        p.st.buttons = now ? Unstuck(&s_stuck[i], p.st.buttons) : 0;
    }
}

static int PadCount()
{
    int n = 0;
    for (int i = 0; i < RPAD_PLAYERS; i++)
        n += s_padOn[i] ? 1 : 0;
    return n;
}

static unsigned long PadButtons()   // any pad's buttons (the PC: the digit keys' too)
{
    unsigned long b = s_keyPad;
    for (int i = 0; i < RPAD_PLAYERS; i++)
        b |= s_padOn[i] ? s_pads[i].st.buttons : 0;
    return b;
}

static void AddPad(const RPadState& st, int* nes, int* game, bool* menu)   // a pad into the lists' and a player's bits
{
    bool m = false;
    *nes |= NesOfPad(s_map, st, &m);
    *game |= CorePad(s_map, st, &m);
    *menu = *menu || m;
}

// The lists' NES bits (any pad, the touch, the keyboard); game: the players' pads in the system's bits - the pads
// attached in slot order (one left in slot 2 is player 1), the touch bars and the keyboard player 1's
static int Input(bool* menu, int* game)
{
    PadRead();
    int nes = s_touchNes | s_keyNes;
    *menu = s_touchMenu || s_keyMenu;
    game[0] = CoreOfNes(nes);
    game[1] = 0;
    int slots[RPAD_PLAYERS], n = PadPlayers(s_padOn, RPAD_PLAYERS, slots);
    for (int i = 0; i < n; i++)
        AddPad(s_pads[slots[i]].st, &nes, &game[i], menu);
#ifndef UNDER_CE
    RPadState keys;   // (the digit keys: player 1's pad)
    memset(&keys, 0, sizeof(keys));
    keys.buttons = s_keyPad;
    keys.hat = -1;
    AddPad(keys, &nes, &game[0], menu);
#endif
    return nes;
}

// ---- the screens: the ROMs, none, the gate's pause, the menu

enum { kRowY = 90, kRowH = 52, kRows = 6, kRowW = 520, kExitW = 110, kExitH = 70, kPageX = 690, kKeysBtnW = 130 };

static void Notice(const wchar_t* title, const wchar_t* text)   // a screen of a title and a line, «Выход»
{
    Fill(0, 0, kW, kH, 0x101010);
    Button(0, 0, kExitW, kExitH, L"Выход", 0x303030, s_btn);
    Text(title, 0, 120, kW, 70, s_big, RGB(255, 210, 80), DT_CENTER | DT_VCENTER | DT_SINGLELINE);
    Text(text, 60, 210, kW - 120, 200, s_mid, RGB(230, 230, 230), DT_CENTER | DT_TOP | DT_WORDBREAK);
}

static void PadHint(int y)
{
    int n = PadCount();
    wchar_t t[80];
    _snwprintf(t, 80, L"Геймпадов: %d (второй — игрок 2). Их кнопки — «Выбор» или «Кнопки» вверху", n);
    t[79] = 0;
    Text(n > 1 ? t : n ? L"Геймпад подключён. Его кнопки — «Выбор» на геймпаде или «Кнопки» вверху" : L"Геймпад не найден: вставьте его в USB (уже вставлен — выньте и вставьте снова)",
         20, y, kW - 40, 30, s_small, n ? RGB(140, 255, 160) : RGB(180, 180, 180),
         DT_CENTER | DT_TOP | DT_SINGLELINE);
}

static void DrawPick()
{
    Fill(0, 0, kW, kH, 0x101010);
    Button(0, 0, kExitW, kExitH, L"Выход", 0x303030, s_btn);
    Button(kW - kKeysBtnW, 0, kKeysBtnW, kExitH, L"Кнопки", 0x303030, s_btn);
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
    Notice(L"Нет игр", L"Положите свои игры в папку ROMs на карте памяти, USB-диске или во встроенной памяти "
           L"(\\SDMemory\\ROMs, \\USBDevice\\ROMs, \\SDMMC\\ROMs): Денди (*.nes) — в ROMs\\NES, Sega (*.md, *.bin, "
           L"*.gen, *.smd, *.sms, *.gg) — в ROMs\\SEGA. Потом откройте снова");
    Button(kW - kKeysBtnW, 0, kKeysBtnW, kExitH, L"Кнопки", 0x303030, s_btn);
    PadHint(kH - 40);
}

static void DrawPause()
{
    static const wchar_t* const kWhy[][2] = {
        { L"", L"" },
        { L"Вы пассажир?", L"Игра — для пассажиров. Водителю нельзя играть и смотреть на экран во время движения: "
                           L"это опасно и запрещено ПДД" },
    };
    if (CoreOpened())
        DrawPic();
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
    Text(s_saidNo ? L"Играть может только пассажир. Водитель — следите за дорогой" : kWhy[g][1], 40, 125, kW - 80,
         120, s_mid, RGB(230, 230, 230), DT_CENTER | DT_TOP | DT_WORDBREAK);
    if (g == GATE_ASK) {   // «Нет» left ("previous", B), «Да» right ("next", A)
        Button(8, 360, 160, 112, L"Нет", 0x8A2020, s_big);
        Button(kW - 168, 360, 160, 112, L"Да", 0x208A30, s_big);
    }
    Text(L"Геймпады USB: первый — игрок 1, второй — игрок 2. На экране: крестовина слева, A, B, «Старт», «Выбор» "
         L"(у Sega — C) справа, «Меню» — сохранить, загрузить, выйти",
         60, 262, kW - 120, 90, s_small, RGB(200, 200, 200), DT_CENTER | DT_TOP | DT_WORDBREAK);
}

static const wchar_t* const kMenuText[kMenuItems] = {
    L"Продолжить", L"Сохранить игру", L"Загрузить игру", L"Сброс", L"Кнопки геймпада", L"Другая игра", L"Выход"
};
enum { kMenuX = 230, kMenuY = 40, kMenuW = 340, kMenuH = 58 };

static void DrawMenu()
{
    DrawPic();
    Veil(s_x0, 0, s_pw, kH);
    Veil(s_x0, 0, s_pw, kH);
    s_barsDirty = true;
    Bars();
    for (int i = 0; i < kMenuItems; i++) {
        bool off = i == MI_LOAD && !CoreHasState(s_save);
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
    if (CoreOpened() && CoreSaveBattery(s_save))
        Log("saved the battery memory");
}

#ifndef RETRO_MD
static bool ChildEnds(HWND c, int ms)   // its window gone (its last log lines come as sent messages: taken meanwhile)
{
    DWORD t0 = GetTickCount();
    while (IsWindow(c) && GetTickCount() - t0 < (DWORD)ms) {
        MSG m;
        while (PeekMessage(&m, NULL, 0, 0, PM_REMOVE))
            DispatchMessage(&m);
        Sleep(20);
    }
    return !IsWindow(c);
}

// A RetroMD.exe left from before (lost behind us, hung): a new one would find it and end at once - no game opened till
// the reboot (the tester 2026-12-25). Asked to end, then ended.
static void ChildLeftEnd()
{
    HWND c = FindWindow(L"RetroMD_Wnd", NULL);
    if (!c)
        return;
    PostMessage(c, WM_CLOSE, 0, 0);
    bool ok = ChildEnds(c, 3000);
    DWORD pid = 0;
    if (!ok && GetWindowThreadProcessId(c, &pid) && pid) {
#ifdef UNDER_CE
        HANDLE p = OpenProcess(0, FALSE, pid);
#else
        HANDLE p = OpenProcess(PROCESS_TERMINATE, FALSE, pid);
#endif
        if (p) {
            TerminateProcess(p, 1);
            CloseHandle(p);
        }
        ok = ChildEnds(c, 1000);
    }
    Log("child: one left from before %s", !ok ? "does not end" : pid ? "ended by force" : "closed");
}

static void StartChild(int i)   // a Sega game: RetroMD.exe beside us runs it
{
    ChildLeftEnd();
    wchar_t exe[MAX_PATH], args[MAX_PATH + 80];
    PROCESS_INFORMATION pi;
#ifdef UNDER_CE
    _snwprintf(exe, MAX_PATH, L"%sRetroMD.exe", s_exeDir);
    _snwprintf(args, MAX_PATH + 80, L"/child %08X /path %s", (unsigned)(UINT_PTR)s_wnd, s_roms[i].path);
    BOOL ok = CreateProcess(exe, args, NULL, NULL, FALSE, 0, NULL, NULL, NULL, &pi);
#else
    STARTUPINFO si;
    memset(&si, 0, sizeof(si));
    si.cb = sizeof(si);
    _snwprintf(exe, MAX_PATH, L"%sRetroMDPC.exe", s_exeDir);
    _snwprintf(args, MAX_PATH + 80, L"\"%s\"%s%s%s /child %08X /path %s", exe, s_pcYes ? L" /yes" : L"",
               s_pcBg ? L" /bg" : L"", s_aspect ? L" /aspect" : L"", (unsigned)(UINT_PTR)s_wnd, s_roms[i].path);
    BOOL ok = CreateProcess(exe, args, NULL, NULL, FALSE, 0, NULL, NULL, &si, &pi);
#endif
    args[MAX_PATH + 79] = 0;
    if (!ok) {
        Log("child: %S not started (%lu)", exe, GetLastError());
        Notice(L"Игра не открылась", L"Нет RetroMD.exe рядом с RetroCE.exe");
        Blit();
        Sleep(2000);
        return;
    }
    CloseHandle(pi.hThread);
    s_child = pi.hProcess;
    s_rom = i;
    Sound(false);
    Log("child: %S", s_roms[i].path);
}
#endif

static void StartRom(int i)
{
    char err[120];
#ifndef RETRO_MD
    if (s_roms[i].sega) {
        StartChild(i);
        return;
    }
#endif
    if (!CoreOpen(s_roms[i].path, err, sizeof(err))) {
        Log("rom %S: %s", s_roms[i].path, err);
        Notice(L"Игра не открылась", s_roms[i].name);
        Blit();
        Sleep(2000);
        return;
    }
    s_rom = i;
    SavePath(s_roms[i]);
    CoreLoadBattery(s_save);
    LoadMap(true);
    Log("rom %S, battery %d, its own buttons %d", s_roms[i].path, CoreHasBattery() ? 1 : 0, s_gameMap ? 1 : 0);
    s_scr = SC_GAME;
    s_menu = false;
    s_barsDirty = true;
    GateInit(&s_gate);
#ifndef UNDER_CE
    GateAnswer(&s_gate, s_pcYes);
#endif
}

static void Quit();

static void EndRom()
{
    SaveBattery();
    CoreClose();
    s_rom = -1;
    s_scr = s_nroms ? SC_PICK : SC_NOROM;
    LoadMap(false);
#ifdef RETRO_MD
    Quit();   // (the child: back to RetroCE.exe's list - kExitList)
#endif
}

static void Answer(bool yes);
static void KeysOpen(int console);

static void MenuDo(int item)
{
    s_note = NULL;
    switch (item) {
    case MI_CONTINUE: s_menu = false; s_barsDirty = true; break;
    case MI_SAVE:     s_note = CoreSaveState(s_save) ? L"Игра сохранена" : L"Не сохранилось"; break;
    case MI_LOAD:
        if (CoreHasState(s_save)) {
            bool ok = CoreLoadState(s_save);
            s_menu = !ok;
            s_note = ok ? NULL : L"Не загрузилось";
            s_barsDirty = true;
        }
        break;
    case MI_RESET:    CoreReset(); s_menu = false; s_barsDirty = true; break;
    case MI_KEYS:     KeysOpen(kGameCon); break;
    case MI_OTHER:    EndRom(); break;
    default:          s_exitCode = kExitQuit; Quit(); break;
    }
    Log("menu: %d", item);
}

static ListMove ListInput(int* sel, int n, int nes, bool menuKey, int dtMs)   // the cursor moved; chosen / back out
{
    ListMove m = ListStep(&s_list, nes, menuKey, dtMs);
    *sel = ListMoveSel(*sel, n, m);
    return m;
}

// ---- the screen «Кнопки»: the console's rows (two columns past five), then «По умолчанию» and two choices - the
// console (from the list) or for all games / only this one (from the pause menu). A row chosen waits for a pad button.

enum { kKeysY = 76, kKeysH = 60, kKeysBarY = 404, kKeysBarH = 70, kKeysBarW = 250 };

static bool ExitTap(int x, int y);

static int KeysRows()
{
    const BindRow* r;
    return BindRows(s_keysCon, &r);
}

static void KeysRect(int i, RECT* rc)   // item i: a row, then the bar's three
{
    int n = KeysRows(), cols = n > 5 ? 2 : 1, per = (n + cols - 1) / cols, w = cols == 1 ? kRowW : 370;
    if (i >= n) {
        SetRect(rc, 10 + (i - n) * 265, kKeysBarY, 10 + (i - n) * 265 + kKeysBarW, kKeysBarY + kKeysBarH);
        return;
    }
    int x = cols == 1 ? (kW - kRowW) / 2 : 20 + i / per * 390, y = kKeysY + i % per * kKeysH;
    SetRect(rc, x, y, x + w, y + kKeysH);
}

static void KeysOpen(int console)
{
    s_keys = true;
    s_keysCon = console;
    s_keysSel = 0;
    s_wait = -1;
    s_keysNote = NULL;
}

static void KeysClose()
{
    s_keys = false;
    s_wait = -1;
    s_barsDirty = true;
}

static void KeysSave()   // the console's keys: into the game's .pad (its own binding) or RetroCE.ini
{
    wchar_t path[MAX_PATH];
    char own[1024] = "";
    char* text = s_gameMap ? own : s_ini;
    int cap = s_gameMap ? sizeof(own) : sizeof(s_ini);
    if (s_gameMap)
        PadPath(path);
    else
        IniPath(path);
    bool ok = PadMapWrite(s_map, s_keysCon, text, cap) && RFileWrite(path, text, (long)strlen(text));
    s_keysNote = ok ? NULL : L"Не сохранилось";
    Log("buttons: %s %s", s_gameMap ? "the game's" : "global", ok ? "saved" : "not saved");
}

static void KeysChoice(int which)   // the bar's 2nd / 3rd: the console (the list); all games / this one (a game)
{
    if (s_scr != SC_GAME) {
        s_keysCon = which ? CON_MD : CON_NES;
        return;
    }
    if (which == (s_gameMap ? 1 : 0))
        return;
    wchar_t path[MAX_PATH];
    PadPath(path);
    if (which) {
        s_gameMap = true;   // (the global binding copied as the game's own)
        KeysSave();
    } else {
        DeleteFile(path);
        LoadMap(true);
    }
}

static bool PadAny()
{
#ifdef UNDER_CE
    return PadCount() > 0;
#else
    return true;   // (the digit keys)
#endif
}

static void KeysDo(int item)
{
    int n = KeysRows();
    s_keysNote = NULL;
    if (item < n && !PadAny()) {
        s_keysNote = L"Геймпад не найден: вставьте его в USB";
    } else if (item < n) {
        s_wait = item;
        BindWaitStart(&s_bw, PadButtons());
    } else if (item == n) {
        BindReset(&s_map, s_keysCon);
        KeysSave();
    } else {
        KeysChoice(item - n - 1);
    }
}

static void KeysWait(int dtMs)   // a pad button pressed: the row's; none in kBindMs - given up
{
    int b = BindWaitStep(&s_bw, PadButtons(), dtMs);
    if (b == BIND_WAIT)
        return;
    if (b >= 0) {
        BindSet(&s_map, s_keysCon, s_wait, b);
        KeysSave();
    } else {
        s_keysNote = L"Время вышло: кнопка не нажата";
    }
    s_wait = -1;
    s_list.last = -1;   // (the button still held: not a press of the row's new meaning)
}

static void KeysStep(int nes, bool menuKey, int dtMs)
{
    if (s_wait >= 0) {
        ListStep(&s_list, nes, menuKey, dtMs);
        KeysWait(dtMs);
        return;
    }
    ListMove m = ListInput(&s_keysSel, KeysRows() + 3, nes, menuKey, dtMs);
    if (m == LIST_BACK)
        KeysClose();
    else if (m == LIST_CHOOSE)
        KeysDo(s_keysSel);
}

static void KeysTap(int x, int y)
{
    POINT pt = { x, y };
    RECT rc;
    if (s_wait >= 0) {
        s_wait = -1;
        s_keysNote = L"Отменено";
        return;
    }
    if (ExitTap(x, y)) {
        KeysClose();
        return;
    }
    for (int i = 0; i < KeysRows() + 3; i++) {
        KeysRect(i, &rc);
        if (PtInRect(&rc, pt)) {
            s_keysSel = i;
            KeysDo(i);
            return;
        }
    }
}

static void RowName(const char* name, wchar_t* out)   // A, B... ; Start, Select, Menu in Russian (out: 16)
{
    static const struct { const char* en; const wchar_t* ru; } kRu[] = {
        { "Start", L"Старт" }, { "Select", L"Выбор" }, { "Menu", L"Меню" },
    };
    MultiByteToWideChar(CP_ACP, 0, name, -1, out, 16);
    for (int i = 0; i < 3; i++)
        if (!strcmp(name, kRu[i].en))
            wcscpy(out, kRu[i].ru);
}

static void MaskName(unsigned long mask, wchar_t* out, int cap)   // "№ 1, 4", "№ 13, Home"
{
    char t[96];
    MaskText(mask, t, sizeof(t));
    int n = _snwprintf(out, cap, mask & ~(1UL << RPAD_HOME) ? L"№ " : L"");
    for (char* p = strtok(t, ","); p && n >= 0 && n < cap; p = strtok(NULL, ",")) {
        int k = _snwprintf(out + n, cap - n, L"%s%S", n > 2 ? L", " : L"", strcmp(p, "home") ? p : "Home");
        n = k < 0 ? cap : n + k;
    }
    out[cap - 1] = 0;
}

static void Frame3(const RECT& r, DWORD c)   // the pad's cursor: a frame round an item
{
    Fill(r.left, r.top, r.right - r.left, 3, c);
    Fill(r.left, r.bottom - 3, r.right - r.left, 3, c);
    Fill(r.left, r.top, 3, r.bottom - r.top, c);
    Fill(r.right - 3, r.top, 3, r.bottom - r.top, c);
}

static void KeysLine(const BindRow* rows)   // under the rows: the wait's prompt, a note or the hint
{
    wchar_t t[160], name[16];
    const wchar_t* line = t;
    if (s_wait >= 0) {
        RowName(rows[s_wait].name, name);
        _snwprintf(t, 160, L"Нажмите кнопку на геймпаде для «%s» (%d с). Коснитесь экрана — отмена", name,
                   (s_bw.leftMs + 999) / 1000);
        t[159] = 0;
    } else if (s_keysNote) {
        line = s_keysNote;
    } else {
        line = s_scr != SC_GAME ? L"Коснитесь строки и нажмите кнопку на геймпаде. Крестовина и стик — как были" :
               s_gameMap ? L"Эти кнопки — только для этой игры" : L"Эти кнопки — для всех игр";
    }
    Text(line, 10, kKeysY + 5 * kKeysH, kW - 20, kKeysBarY - kKeysY - 5 * kKeysH, s_small,
         s_wait >= 0 ? RGB(255, 210, 80) : RGB(200, 200, 200), DT_CENTER | DT_VCENTER | DT_SINGLELINE);
}

static void KeysItem(int i, const BindRow* rows, const RECT& r)   // a row: its name, its pad buttons
{
    wchar_t name[16], buttons[64];
    RowName(rows[i].name, name);
    MaskName(s_map.*rows[i].field, buttons, 64);
    Fill(r.left + 3, r.top + 3, r.right - r.left - 6, r.bottom - r.top - 6, i == s_wait ? 0x8A6A10 : 0x303030);
    Text(name, r.left + 20, r.top, 200, kKeysH, s_mid, RGB(255, 255, 255), DT_LEFT | DT_VCENTER | DT_SINGLELINE);
    Text(i == s_wait ? L"нажмите…" : buttons, r.left, r.top, r.right - r.left - 20, kKeysH, s_mid,
         RGB(170, 200, 255), DT_RIGHT | DT_VCENTER | DT_SINGLELINE);
}

static void DrawKeys()
{
    static const wchar_t* const kBar[2][3] = {
        { L"По умолчанию", L"Денди", L"Sega" }, { L"По умолчанию", L"Для всех игр", L"Только для этой игры" },
    };
    const BindRow* rows;
    int n = BindRows(s_keysCon, &rows), game = s_scr == SC_GAME ? 1 : 0;
    int on = game ? (s_gameMap ? 1 : 0) : s_keysCon == CON_MD ? 1 : 0;
    Fill(0, 0, kW, kH, 0x101010);
    Button(0, 0, kExitW, kExitH, L"Назад", 0x303030, s_btn);
    Text(s_keysCon == CON_MD ? L"Кнопки геймпада: Sega" : L"Кнопки геймпада: Денди", kExitW, 0, kW - 2 * kExitW,
         kExitH, s_mid, RGB(255, 210, 80), DT_CENTER | DT_VCENTER | DT_SINGLELINE);
    for (int i = 0; i < n + 3; i++) {
        RECT r;
        KeysRect(i, &r);
        if (i < n)
            KeysItem(i, rows, r);
        else
            Button(r.left, r.top, r.right - r.left, r.bottom - r.top, kBar[game][i - n],
                   i > n && i - n - 1 == on ? 0x208A30 : 0x303030, s_btn);
        if (i == s_keysSel && s_wait < 0)
            Frame3(r, 0xFFD050);
    }
    KeysLine(rows);
}

static void MenuStep(int nes, bool menuKey, int dtMs)
{
    ListMove m = ListInput(&s_menuSel, kMenuItems, nes, menuKey, dtMs);
    if (m == LIST_CHOOSE || m == LIST_BACK)
        MenuDo(m == LIST_BACK ? MI_CONTINUE : s_menuSel);
}

static int PickCon()   // the console of the game under the cursor
{
    return s_nroms && s_roms[s_sel].sega ? CON_MD : CON_NES;
}

static void PickStep(int nes, bool menuKey, int dtMs)
{
    bool keys = (nes & ~s_list.last & NES_SELECT) != 0;   // «Выбор»: the screen «Кнопки»
    if (ListInput(&s_sel, s_nroms, nes, menuKey, dtMs) == LIST_CHOOSE && s_nroms)
        StartRom(s_sel);
    else if (keys)
        KeysOpen(PickCon());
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

static void RunFrames(int n, const int* game)   // n frames, the last one drawn; their sound into the ring
{
    static short snd[2048];
    for (int i = 0; i < n; i++) {
        CoreFrame(game[0], game[1], i == n - 1);
        int got = CoreSamples(snd, 2048);
        SndLock();
        if (SRingCount(&s_ring) < kRingLen / 2)   // (more than ~90 ms queued: this frame's dropped - no lag)
            SRingPut(&s_ring, snd, got);
        SndUnlock();
    }
}

static void Play(int dtMs, const int* game)
{
    static unsigned long owed;
    unsigned long frameUs = CoreFrameUs();
    int n = FramesDue(&owed, dtMs, frameUs);
    if (!n) {
        DWORD rest = (frameUs - owed) / 1000;
        Sleep(rest > 1 ? rest - 1 : 1);
        return;
    }
    DWORD t0 = Us();
    RunFrames(n, game);
    DWORD t1 = Us();
    DrawPic();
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
    if (s_keys)
        KeysStep(nes, menuKey, dtMs);
    else
        MenuStep(nes, menuKey, dtMs);
    if (s_menu && s_scr == SC_GAME) {
        if (s_keys)
            DrawKeys();
        else
            DrawMenu();
        Blit();
        Sleep(kIdleMs);
    }
}

static void GameFrame(int dtMs)
{
    bool menuKey;
    int game[RPAD_PLAYERS];
    int nes = Input(&menuKey, game);
    s_running = GateStep(&s_gate, dtMs) && InFront();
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
    Play(dtMs, game);
}

#ifndef RETRO_MD
// Our window came in front of the running game (HU 2026-12-25: the second tap of a quick double one, 1 s after the
// game's window): the list takes no taps then and the game stands behind it - it looked hung. The game in front again.
static void ChildFront()
{
    HWND c = FindWindow(L"RetroMD_Wnd", NULL);
    if (c && IsWindowVisible(c) && GetForegroundWindow() == s_wnd && SetForegroundWindow(c))
        Log("child: in front again");
}

static void ChildFrame()   // RetroMD.exe runs a Sega game: its end awaited (back to the list, or the end of both)
{
    if (WaitForSingleObject(s_child, 0) != WAIT_OBJECT_0) {
        ChildFront();
        Sleep(kIdleMs * 2);
        return;
    }
    DWORD code = kExitList;
    GetExitCodeProcess(s_child, &code);
    CloseHandle(s_child);
    s_child = NULL;
    s_rom = -1;
    Log("child: ended (%lu)", code);
    IniLoad();   // (its screen «Кнопки» may have changed RetroCE.ini)
    LoadMap(false);
    if (code == kExitQuit) {
        Quit();
        return;
    }
    if (s_shown)
        SetForegroundWindow(s_wnd);
}
#endif

static void Frame()
{
    DWORD now = GetTickCount();
    int dtMs = s_last ? (int)(now - s_last) : kIdleMs;
    s_last = now;
#ifndef RETRO_MD
    if (s_child) {
        ChildFrame();
        return;
    }
#endif
    if (s_scr == SC_GAME && CoreOpened()) {
        GameFrame(dtMs);
        return;
    }
    Sound(false);
    bool menuKey;
    int game[RPAD_PLAYERS];
    int nes = Input(&menuKey, game);
    if (s_keys)
        KeysStep(nes, menuKey, dtMs);
    else
        PickStep(nes, menuKey, dtMs);   // (no games: only «Выбор» - the screen «Кнопки»)
    if (s_keys)
        DrawKeys();
    else if (s_scr == SC_PICK)
        DrawPick();
    else if (s_scr == SC_NOROM)
        DrawNoRom();
    Blit();
    Sleep(kIdleMs);
}

// ---- the window and VestaHome

#ifndef RETRO_MD
static void Send(const wchar_t* fmt, ...)
{
    va_list a;
    va_start(a, fmt);
    VhapSendV(s_addon.vh, s_addon.self, fmt, a);
    va_end(a);
}

static void ChildShow(bool on)   // VestaHome shows or hides us: the same to RetroMD.exe's game (in front of us)
{
    HWND c = s_child ? FindWindow(L"RetroMD_Wnd", NULL) : NULL;
    if (!c)
        return;
    PostMessage(c, kMsgShow, on ? 1 : 0, 0);
    if (on)
        SetForegroundWindow(c);
}
#endif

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
#ifndef RETRO_MD
    ChildShow(on);
#endif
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
#if !defined(UNDER_CE) && !defined(RETRO_MD)
    PcPadStop();
#endif
#ifndef RETRO_MD
    ChildLeftEnd();   // VestaHome ends us: the child's game saved and ended too
    if (s_addon.vh && IsWindow(s_addon.vh))
        Send(L"back");
#endif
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

#ifndef RETRO_MD
static bool FromChild(LPARAM lp)   // RetroMD.exe's relay: its log lines, the voice channel
{
    const COPYDATASTRUCT* cd = (const COPYDATASTRUCT*)lp;
    if (!cd || cd->dwData != kRelay || !cd->lpData || cd->cbData < sizeof(wchar_t))
        return false;
    wchar_t t[420];
    size_t n = cd->cbData / sizeof(wchar_t);
    n = n < 419 ? n : 419;
    memcpy(t, cd->lpData, n * sizeof(wchar_t));
    t[n] = 0;
    if (!wcsncmp(t, L"log\t", 4)) {
        char a[420];
        WideCharToMultiByte(CP_UTF8, 0, t + 4, -1, a, sizeof(a), NULL, NULL);
        LogLine(a);
    } else if (!wcsncmp(t, L"voice\ton=", 9)) {
        VoiceChannel(t[9] == L'1');
    }
    return true;
}

static void Receive(const wchar_t* cmd)
{
    if (!wcsncmp(cmd, L"welcome", 7)) {
        Send(L"screen\tid=game\ttitle=Ретро-игры\ticon=game\tnav=1\town=1");
        Send(L"window\tscreen=game\thwnd=%08X", (unsigned)(UINT_PTR)s_wnd);
    } else if (!wcsncmp(cmd, L"quit", 4)) {
        Shutdown();
        ExitProcess(0);
    } else if (!wcsncmp(cmd, L"screen.open", 11)) {
        Show(true);
    } else if (!wcsncmp(cmd, L"screen.close", 12)) {
        Show(false);
    }
}
#endif

static bool ExitTap(int x, int y)
{
    return x < kExitW && y < kExitH;
}

static void PickTap(int x, int y)
{
    if (ExitTap(x, y)) {
        s_exitCode = kExitQuit;
        Quit();
        return;
    }
    if (x >= kW - kKeysBtnW && y < kExitH) {
        KeysOpen(PickCon());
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
    if (ExitTap(x, y)) {
        s_exitCode = kExitQuit;
        Quit();
    } else if (s_gate.gate == GATE_ASK && y > 360 && x < 168)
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
#ifndef RETRO_MD
    if (s_child)   // a Sega game opens or runs: a second quick tap would start another and lose the first
        return;
#endif
    if (s_keys && (s_scr != SC_GAME || s_running))
        KeysTap(x, y);
    else if (s_scr != SC_GAME)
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
    if (k >= '0' && k <= '9') {   // the digit keys: a pad's buttons 1..9, 10
        unsigned long b = 1UL << (k == '0' ? 9 : k - '1');
        s_keyPad = down ? s_keyPad | b : s_keyPad & ~b;
    }
    if (menu)
        s_keyMenu = down;
    if (!down || (lp & 0x40000000))
        return;
    if (!s_running && s_scr == SC_GAME && (k == 'Y' || k == 'N'))
        Answer(k == 'Y');
}
#endif

static LRESULT CALLBACK WndProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp)
{
#ifdef RETRO_MD
    if (msg == kMsgShow) {
        Show(wp != 0);
        return 0;
    }
#else
    if (msg == WM_COPYDATA) {
        if (FromChild(lp))
            return TRUE;
        s_reply = TRUE;
        VhapAddonMsg(&s_addon, msg, wp, lp);
        return s_reply;
    }
    if (VhapAddonMsg(&s_addon, msg, wp, lp))
        return 0;
#endif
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
    LoadMap(false);
    CoreSettings(s_ini);
    s_sndOn = IniInt("sound", 1) != 0;
#ifdef UNDER_CE
    s_aspect = IniInt("aspect", 1) != 0;   // (the unit's pixels: always, unless told)
#endif
}

static void Args(const wchar_t* cmd)   // /aspect; the PC's tries: /yes /bg /rom name /shot file ms
{
    s_aspect = wcsstr(cmd, L"/aspect") != NULL;
#ifndef UNDER_CE
    const wchar_t* p;
    s_pcYes = wcsstr(cmd, L"/yes") != NULL;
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

#ifdef RETRO_MD
static bool ChildRom(const wchar_t* cmd)   // RetroMD.exe: /child <RetroCE.exe's window> /path <the ROM> - started
{
    const wchar_t* c = wcsstr(cmd, L"/child ");
    const wchar_t* p = wcsstr(cmd, L"/path ");
    unsigned parent = 0;
    if (c)
        swscanf(c + 7, L"%x", &parent);
    s_parent = (HWND)(UINT_PTR)parent;
    s_roms = (Rom*)calloc(1, sizeof(Rom));
    if (!p || !s_roms)
        return false;
    Rom& r = s_roms[0];
    wcsncpy(r.path, p + 6, MAX_PATH - 1);
    const wchar_t* slash = wcsrchr(r.path, L'\\');
    wcsncpy(r.name, slash ? slash + 1 : r.path, 63);
    wchar_t* dot = wcsrchr(r.name, L'.');
    if (dot)
        *dot = 0;
    s_nroms = 1;
    StartRom(0);
    return s_scr == SC_GAME;
}
#endif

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
#ifdef RETRO_MD
        if (s_parent && !IsWindow(s_parent)) {   // RetroCE.exe gone without a word: not left alone behind VestaHome
            Quit();
            return;
        }
#endif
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
    HWND other = FindWindow(kClass, NULL);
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
#ifndef RETRO_MD
    DriverKeys();
#endif
    Scale(256, 224);
    GateInit(&s_gate);
    WNDCLASS wc;
    memset(&wc, 0, sizeof(wc));
    wc.lpfnWndProc = WndProc;
    wc.hInstance = inst;
    wc.lpszClassName = kClass;
    RegisterClass(&wc);
#ifdef UNDER_CE
    s_wnd = CreateWindow(kClass, kClass, WS_POPUP, 0, 0, kW, kH, NULL, NULL, inst, NULL);
#else
    RECT r = { 0, 0, kW, kH };
    AdjustWindowRect(&r, WS_OVERLAPPED | WS_CAPTION | WS_SYSMENU, FALSE);
    s_wnd = CreateWindow(kClass, kClass, WS_OVERLAPPED | WS_CAPTION | WS_SYSMENU, 40, 40,
                         r.right - r.left, r.bottom - r.top, NULL, NULL, inst, NULL);
#ifndef RETRO_MD
    PcPadStart(Log);   // (RetroMDPC.exe reads RetroCEPC.exe's pads)
#endif
#endif
    if (!s_wnd || !Surface())
        return 1;
    SndOpen(&s_ring);
#ifdef RETRO_MD
    if (!ChildRom(cmd))
        return kExitList;
    Show(true);
    Loop();
    Shutdown();
    return s_exitCode;
#else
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
#endif
}
