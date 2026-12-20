// mdrun.cpp - RetroCE's own code, MIT licence. PicoDrive's core (C, md/) behind plain functions (mdrun.h)
#include <windows.h>
#include <string.h>
#include <stdio.h>
#include <stdlib.h>
#include "mdrun.h"
extern "C" {
#include "pico/pico_int.h"
#include "pico/state.h"
}

// The renderer writes whole lines into the picture: 320 wide at most, the rows counted from the top of the
// 240-line field (emu_video_mode_change gives the visible part). A few spare rows for the SMS/GG offsets.
enum { kVidW = 320, kVidH = 256, kPitch = kVidW * 2, kSndMax = 2048, kStateMax = 1024 * 1024 };

static bool            s_open;
static unsigned short* s_video;          // kVidW x kVidH, only while a game is open
static short           s_snd[kSndMax];   // the core's PicoIn.sndOut
static int             s_sndLen;         // samples of this frame
static int             s_top, s_lines = 224, s_cols = 320;   // the visible part (emu_video_mode_change)
static bool            s_drawn;
static unsigned char*  s_battery;        // as last saved or loaded (Pico.sv.size bytes)

extern "C" void emu_video_mode_change(int start_line, int line_count, int start_col, int col_count)
{
    (void)start_col;   // with POPT_DIS_32C_BORDER the picture starts at column 0
    s_top = start_line < 0 ? 0 : start_line;
    s_lines = line_count;
    s_cols = col_count;
    if (s_top + s_lines > kVidH)
        s_lines = kVidH - s_top;
    if (s_cols > kVidW)
        s_cols = kVidW;
    PicoDrawSetOutBuf(s_video, kPitch);
    Pico.m.dirtyPal = 1;
}

static void WriteSound(int len)   // bytes of mono samples in s_snd
{
    s_sndLen = len / 2 > kSndMax ? kSndMax : len / 2;
}

static unsigned char* ReadAll(const wchar_t* path, long cap, long* len)   // NULL: none, or bigger than cap
{
    HANDLE f = CreateFile(path, GENERIC_READ, FILE_SHARE_READ, NULL, OPEN_EXISTING, 0, NULL);
    if (f == INVALID_HANDLE_VALUE)
        return NULL;
    DWORD size = GetFileSize(f, NULL), got = 0;
    unsigned char* data = size && size <= (DWORD)cap ? (unsigned char*)malloc(size) : NULL;
    if (data && (!ReadFile(f, data, size, &got, NULL) || got != size)) {
        free(data);
        data = NULL;
    }
    CloseHandle(f);
    *len = (long)size;
    return data;
}

static bool WriteAll(const wchar_t* path, const void* data, long len)
{
    HANDLE f = CreateFile(path, GENERIC_WRITE, 0, NULL, CREATE_ALWAYS, 0, NULL);
    DWORD put = 0;
    if (f == INVALID_HANDLE_VALUE)
        return false;
    bool ok = WriteFile(f, data, (DWORD)len, &put, NULL) && put == (DWORD)len;
    CloseHandle(f);
    return ok;
}

static void Path(wchar_t* out, const wchar_t* base, const wchar_t* ext)
{
    _snwprintf(out, MAX_PATH, L"%s%s", base, ext);
    out[MAX_PATH - 1] = 0;
}

// The core tells the Game Gear (and SG/SC) from the Master System by the name's extension only
static void AsciiName(char* out, int cap, const wchar_t* path)
{
    const wchar_t* name = path;
    for (const wchar_t* p = path; *p; p++)
        if (*p == L'\\' || *p == L'/')
            name = p + 1;
    int n = 0;
    for (; name[n] && n < cap - 1; n++)
        out[n] = name[n] < 0x80 ? (char)name[n] : '_';
    out[n] = 0;
}

static const char* Refused(int media)   // NULL: a cartridge this build runs
{
    if (media == PM_BAD_DETECT)
        return "not a Mega Drive / Master System / Game Gear ROM";
    if (media == PM_CD || media == PM_BAD_CD || media == PM_BAD_CD_NO_BIOS || (PicoIn.AHW & PAHW_MCD))
        return "Mega-CD is not supported";
    if (media == PM_PICO || (PicoIn.AHW & PAHW_PICO))
        return "Sega Pico is not supported";
    if (media == PM_VGM)
        return "VGM music files are not supported";
    if (media < 0)
        return "the core cannot load it";
    if (PicoIn.AHW & PAHW_32X)
        return "32X is not supported";
    if (PicoIn.AHW & PAHW_SVP)
        return "the SVP chip (Virtua Racing) is not supported";
    return NULL;
}

bool MdOpen(const wchar_t* path, bool sixButton, char* err, int errCap)
{
    MdClose();
    long len = 0;
    unsigned char* rom = ReadAll(path, kMdMaxRom + 0x200, &len);   // (+ an SMD file's header)
    if (!rom) {
        _snprintf(err, errCap, len > kMdMaxRom + 0x200 ? "the file is over 8 MB" : "cannot read the file");
        return false;
    }
    s_video = (unsigned short*)calloc(kVidW * kVidH, 2);
    if (!s_video) {
        free(rom);
        _snprintf(err, errCap, "out of memory");
        return false;
    }
    // Speed first (no FPU, ~800 MHz): the line renderer straight into RGB565, mono at the output rate (no FM
    // resampling filter), no SMS FM unit, no accurate sprite priorities
    PicoIn.opt = POPT_EN_FM | POPT_EN_PSG | POPT_EN_Z80 | POPT_EN_GG_LCD | POPT_DIS_32C_BORDER;
    PicoIn.sndRate = kMdRate;
    PicoIn.autoRgnOrder = 0x184;   // US, EU, JP
    PicoInit();
    s_open = true;
    PicoSetInputDevice(0, sixButton ? PICO_INPUT_PAD_6BTN : PICO_INPUT_PAD_3BTN);
    PicoSetInputDevice(1, sixButton ? PICO_INPUT_PAD_6BTN : PICO_INPUT_PAD_3BTN);
    char name[MAX_PATH];
    AsciiName(name, sizeof(name), path);
    // (the carthw.cfg name never exists: the core's built-in table is used; a NULL would reach fopen)
    int media = PicoLoadMedia(name, rom, (unsigned)len, "<none>", NULL, NULL, NULL);
    free(rom);
    const char* why = Refused(media);
    if (why) {
        _snprintf(err, errCap, "%s", why);
        MdClose();
        return false;
    }
    io_ports_reset();   // the pads' timing latches outlive a ROM switch (found by daizu-coder's PopSG)
    PicoLoopPrepare();
    PicoIn.writeSound = WriteSound;
    PicoIn.sndOut = s_snd;
    PsndRerate(0);
    PicoDrawSetOutFormat(PDF_RGB555, 0);
    PicoDrawSetOutBuf(s_video, kPitch);
    s_sndLen = 0;
    s_drawn = false;
    s_battery = Pico.sv.size ? (unsigned char*)malloc(Pico.sv.size) : NULL;
    if (s_battery)
        memcpy(s_battery, Pico.sv.data, Pico.sv.size);
    return true;
}

void MdClose()
{
    if (!s_open)
        return;
    PicoExit();
    PicoIn.writeSound = NULL;
    PicoIn.sndOut = NULL;
    free(s_video);
    s_video = NULL;
    free(s_battery);
    s_battery = NULL;
    s_open = false;
}

bool MdOpened()
{
    return s_open;
}

int MdFrameUs()
{
    return Pico.m.pal ? 20000 : 16639;
}

void MdFrame(int pad1, int pad2, bool draw)
{
    if (PicoIn.AHW & PAHW_8BIT) {   // two buttons: B and C; A as C too
        if (pad1 & MD_A) pad1 |= MD_C;
        if (pad2 & MD_A) pad2 |= MD_C;
    }
    PicoIn.pad[0] = (unsigned short)pad1;
    PicoIn.pad[1] = (unsigned short)pad2;
    PicoIn.skipFrame = draw ? 0 : 1;
    s_sndLen = 0;
    PicoFrame();
    if (draw)
        s_drawn = true;
}

const unsigned short* MdPixels(int* w, int* h, long* pitch)
{
    if (!s_open || !s_drawn)
        return NULL;
    *w = s_cols;
    *h = s_lines;
    *pitch = kPitch;
    return s_video + s_top * kVidW;
}

int MdSamples(short* out, int cap)
{
    int n = s_sndLen < cap ? s_sndLen : cap;
    memcpy(out, s_snd, n * sizeof(short));
    return n;
}

void MdReset()
{
    if (s_open)
        PicoReset();
}

// The core gives every Mega Drive cartridge a save RAM (and every Sega-mapper SMS one) - it cannot know from the
// ROM whether the board has one; the game's first write tells
static bool HasSram()
{
    return s_open && Pico.sv.size && Pico.sv.data && s_battery;
}

bool MdHasBattery()   // in use: written by the game or loaded from a .srm
{
    if (!HasSram())
        return false;
    for (unsigned i = 0; i < Pico.sv.size; i++)
        if (Pico.sv.data[i] | s_battery[i])
            return true;
    return false;
}

bool MdSaveBattery(const wchar_t* base)
{
    if (!HasSram() || !memcmp(s_battery, Pico.sv.data, Pico.sv.size))
        return false;   // (none, or unchanged)
    wchar_t p[MAX_PATH];
    Path(p, base, L".srm");
    if (!WriteAll(p, Pico.sv.data, Pico.sv.size))
        return false;
    memcpy(s_battery, Pico.sv.data, Pico.sv.size);
    return true;
}

void MdLoadBattery(const wchar_t* base)
{
    if (!HasSram())
        return;
    wchar_t p[MAX_PATH];
    Path(p, base, L".srm");
    long len = 0;
    unsigned char* data = ReadAll(p, Pico.sv.size, &len);
    if (!data)
        return;
    memcpy(Pico.sv.data, data, len);
    memcpy(s_battery, Pico.sv.data, Pico.sv.size);
    free(data);
}

// The state through PicoStateFP into / out of memory
struct MemFile { unsigned char* data; long len, cap, pos; };

static size_t MemRead(void* p, size_t size, size_t n, void* file)
{
    MemFile* f = (MemFile*)file;
    long want = (long)(size * n), left = f->len - f->pos;
    if (want > left)
        want = left;
    memcpy(p, f->data + f->pos, want);
    f->pos += want;
    return size ? want / size : 0;
}

static size_t MemWrite(void* p, size_t size, size_t n, void* file)
{
    MemFile* f = (MemFile*)file;
    long want = (long)(size * n);
    if (f->pos + want > f->cap) {
        long cap = f->cap ? f->cap : 64 * 1024;
        while (cap < f->pos + want)
            cap *= 2;
        unsigned char* d = cap <= kStateMax ? (unsigned char*)realloc(f->data, cap) : NULL;
        if (!d)
            return 0;
        f->data = d;
        f->cap = cap;
    }
    memcpy(f->data + f->pos, p, want);
    f->pos += want;
    if (f->pos > f->len)
        f->len = f->pos;
    return size ? want / size : 0;
}

static size_t MemEof(void* file)
{
    MemFile* f = (MemFile*)file;
    return f->pos >= f->len;
}

static int MemSeek(void* file, long offset, int whence)
{
    MemFile* f = (MemFile*)file;
    long pos = whence == SEEK_SET ? offset : whence == SEEK_CUR ? f->pos + offset : f->len + offset;
    if (pos < 0 || pos > f->len)
        return -1;
    f->pos = pos;
    return 0;
}

bool MdSaveState(const wchar_t* base)
{
    if (!s_open)
        return false;
    MemFile f = { NULL, 0, 0, 0 };
    bool ok = PicoStateFP(&f, 1, MemRead, MemWrite, MemEof, MemSeek) == 0 && f.len > 0;
    wchar_t p[MAX_PATH];
    Path(p, base, L".st0");
    ok = ok && WriteAll(p, f.data, f.len);
    free(f.data);
    return ok;
}

bool MdLoadState(const wchar_t* base)
{
    if (!s_open)
        return false;
    wchar_t p[MAX_PATH];
    Path(p, base, L".st0");
    long len = 0;
    unsigned char* data = ReadAll(p, kStateMax, &len);
    if (!data)
        return false;
    MemFile f = { data, len, len, 0 };
    bool ok = PicoStateFP(&f, 0, MemRead, MemWrite, MemEof, MemSeek) == 0;
    free(data);
    return ok;
}

bool MdHasState(const wchar_t* base)
{
    wchar_t p[MAX_PATH];
    Path(p, base, L".st0");
    return GetFileAttributes(p) != 0xFFFFFFFF;
}
