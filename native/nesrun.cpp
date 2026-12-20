// nesrun.cpp - RetroCE: the NES core (QuickNES) behind plain functions (nesrun.h)
#include <windows.h>
#include <string.h>
#include <stdio.h>
#include "nesrun.h"
#include "Nes_Emu.h"
#include "abstract_file.h"

enum { kVidW = Nes_Emu::image_width + 16, kVidH = Nes_Emu::image_height + 2, kBatteryMax = 0x2000 };

static Nes_Emu*       s_emu;
static unsigned long  s_videoBuf[kVidW * kVidH / 4 + 1];   // (words: the core writes the rows 4 bytes at a time)
static unsigned char* const s_video = (unsigned char*)s_videoBuf;
static unsigned long  s_rgb[256];
static unsigned char  s_battery[kBatteryMax];   // as last saved or loaded
static long           s_batteryLen;
static bool           s_drawn;        // a frame drawn since the ROM opened (no picture before)

static unsigned char* ReadAll(const wchar_t* path, long cap, long* len)   // NULL: none, or bigger than cap
{
    HANDLE f = CreateFile(path, GENERIC_READ, FILE_SHARE_READ, NULL, OPEN_EXISTING, 0, NULL);
    if (f == INVALID_HANDLE_VALUE)
        return NULL;
    DWORD size = GetFileSize(f, NULL), got = 0;
    unsigned char* data = size && size <= (DWORD)cap ? new unsigned char[size] : NULL;
    if (data && (!ReadFile(f, data, size, &got, NULL) || got != size)) {
        delete[] data;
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

bool NesOpen(const wchar_t* path, char* err, int errCap)
{
    NesClose();
    long len = 0;
    unsigned char* rom = ReadAll(path, kNesMaxRom, &len);
    if (!rom) {
        _snprintf(err, errCap, len > kNesMaxRom ? "the file is over 4 MB" : "cannot read the file");
        return false;
    }
    s_emu = new Nes_Emu;
    s_emu->set_sample_rate(kNesRate);
    s_emu->set_palette_range(0);
    s_emu->set_pixels(s_video, kVidW);
    Mem_File_Reader reader(rom, len);
    const char* e = s_emu->load_ines(reader);
    delete[] rom;
    if (e) {
        _snprintf(err, errCap, "%s", e);
        NesClose();
        return false;
    }
    s_batteryLen = 0;
    s_drawn = false;
    return true;
}

void NesClose()
{
    delete s_emu;
    s_emu = NULL;
}

bool NesOpened()
{
    return s_emu != NULL;
}

void NesFrame(int pad, int pad2, bool draw)
{
    if (draw) {
        s_emu->emulate_frame(pad, pad2);
        s_drawn = true;
    }
    else
        s_emu->emulate_skip_frame(pad, pad2);
}

const unsigned char* NesPixels(long* pitch, const unsigned long** rgb)
{
    if (!s_drawn)
        return NULL;
    const Nes_Emu::frame_t& f = s_emu->frame();
    for (int i = 0; i < 256; i++) {
        const Nes_Emu::rgb_t& c = Nes_Emu::nes_colors[f.palette[i] & (Nes_Emu::color_table_size - 1)];
        s_rgb[i] = (unsigned long)c.red << 16 | c.green << 8 | c.blue;
    }
    *pitch = f.pitch;
    *rgb = s_rgb;
    return f.pixels;
}

int NesSamples(short* out, int cap)
{
    return (int)s_emu->read_samples(out, cap);
}

void NesReset()
{
    s_emu->reset(false, false);
}

bool NesHasBattery()
{
    return s_emu && s_emu->has_battery_ram();
}

bool NesSaveBattery(const wchar_t* base)
{
    if (!NesHasBattery())
        return false;
    Mem_Writer w;
    if (s_emu->save_battery_ram(w) || w.size() > kBatteryMax)
        return false;
    if (w.size() == s_batteryLen && !memcmp(w.data(), s_battery, w.size()))
        return false;   // (unchanged)
    wchar_t p[MAX_PATH];
    Path(p, base, L".sav");
    if (!WriteAll(p, w.data(), w.size()))
        return false;
    memcpy(s_battery, w.data(), w.size());
    s_batteryLen = w.size();
    return true;
}

static unsigned char* ReadBeside(const wchar_t* base, const wchar_t* ext, long cap, long* len)
{
    wchar_t p[MAX_PATH];
    Path(p, base, ext);
    return ReadAll(p, cap, len);
}

void NesLoadBattery(const wchar_t* base)
{
    long len = 0;
    unsigned char* data = NesHasBattery() ? ReadBeside(base, L".sav", kBatteryMax, &len) : NULL;
    if (!data)
        return;
    Mem_File_Reader r(data, len);
    if (!s_emu->load_battery_ram(r)) {
        memcpy(s_battery, data, len);
        s_batteryLen = len;
    }
    delete[] data;
}

bool NesSaveState(const wchar_t* base)
{
    Mem_Writer w;
    wchar_t p[MAX_PATH];
    Path(p, base, L".st0");
    return !s_emu->save_state(w) && WriteAll(p, w.data(), w.size());
}

bool NesLoadState(const wchar_t* base)
{
    long len = 0;
    unsigned char* data = ReadBeside(base, L".st0", 256 * 1024, &len);
    if (!data)
        return false;
    Mem_File_Reader r(data, len);
    bool ok = !s_emu->load_state(r);
    delete[] data;
    return ok;
}

bool NesHasState(const wchar_t* base)
{
    wchar_t p[MAX_PATH];
    Path(p, base, L".st0");
    return GetFileAttributes(p) != 0xFFFFFFFF;
}
