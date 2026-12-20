// mdbench.cpp - RetroCE's own code, MIT licence. Runs a Mega Drive / Master System / Game Gear ROM through
// mdrun for a number of frames as fast as it goes (the pad idle, START pressed briefly every ~2 s to get past the
// title screens), writes the last picture as a 32-bit BMP and one line
//   frames N, ms M, fps-equivalent F, ms/frame (picture skipped), samples S, the picture's size, state round trip
// to the console (PC) or to <rom>.bench.txt beside the ROM (Windows CE has no console).
//   mdbench <rom> <frames> <out.bmp>
#include <windows.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "mdrun.h"

static double NowMs()
{
    LARGE_INTEGER f, c;
    if (QueryPerformanceFrequency(&f) && f.QuadPart && QueryPerformanceCounter(&c))
        return (double)c.QuadPart * 1000.0 / (double)f.QuadPart;
    return (double)GetTickCount();
}

static bool WriteBmp(const wchar_t* path, const unsigned short* px, int w, int h, long pitch)
{
    long rowBytes = (long)w * 4, size = 54 + rowBytes * h;
    unsigned char* b = (unsigned char*)calloc(1, size);
    if (!b)
        return false;
    b[0] = 'B'; b[1] = 'M';   // (the header's fields bytewise: offsets 2 and 10 are not aligned - ARM faults)
    unsigned long hdr[] = { 40, (unsigned long)w, (unsigned long)-h, 1 | (32 << 16), 0, (unsigned long)(rowBytes * h),
                            2835, 2835, 0, 0 };
    for (int i = 0; i < 4; i++) {
        b[2 + i] = (unsigned char)(size >> (8 * i));
        b[10 + i] = (unsigned char)(54 >> (8 * i));
    }
    for (int k = 0; k < 10; k++)
        for (int i = 0; i < 4; i++)
            b[14 + k * 4 + i] = (unsigned char)(hdr[k] >> (8 * i));
    for (int y = 0; y < h; y++) {
        const unsigned short* s = (const unsigned short*)((const char*)px + y * pitch);
        unsigned char* d = b + 54 + y * rowBytes;
        for (int x = 0; x < w; x++, d += 4) {
            unsigned c = s[x];
            d[0] = (unsigned char)(((c & 0x1f) * 255) / 31);
            d[1] = (unsigned char)((((c >> 5) & 0x3f) * 255) / 63);
            d[2] = (unsigned char)(((c >> 11) * 255) / 31);
            d[3] = 0;
        }
    }
    HANDLE f = CreateFile(path, GENERIC_WRITE, 0, NULL, CREATE_ALWAYS, 0, NULL);
    DWORD put = 0;
    bool ok = f != INVALID_HANDLE_VALUE && WriteFile(f, b, (DWORD)size, &put, NULL) && put == (DWORD)size;
    if (f != INVALID_HANDLE_VALUE)
        CloseHandle(f);
    free(b);
    return ok;
}

// One run; the result (or the error) as a line in out
static void Bench(const wchar_t* rom, int frames, const wchar_t* bmp, char* out, int cap)
{
    char err[128];
    if (!MdOpen(rom, true, err, sizeof(err))) {
        _snprintf(out, cap, "error: %s\r\n", err);
        return;
    }
    static short snd[4096];
    long samples = 0;
    double t0 = NowMs();
    for (int i = 0; i < frames; i++) {
        int pad = (i % 120) >= 100 && (i % 120) < 106 ? MD_START : 0;
        MdFrame(pad, 0, true);
        samples += MdSamples(snd, 4096);
    }
    double ms = NowMs() - t0;
    int w = 0, h = 0;
    long pitch = 0;
    const unsigned short* px = MdPixels(&w, &h, &pitch);
    bool saved = px && WriteBmp(bmp, px, w, h, pitch);
    // The same with the picture skipped (what a frame costs when the unit catches up)
    int skipped = frames / 4 > 0 ? frames / 4 : 1;
    double s0 = NowMs();
    for (int i = 0; i < skipped; i++)
        MdFrame(0, 0, false);
    double skipMs = (NowMs() - s0) / skipped;
    // The state round trip (<bmp>.st0 beside the picture) and a few frames after it: the byte buffers of the
    // state code are where an unaligned access would fault on ARM
    bool state = MdSaveState(bmp) && MdLoadState(bmp);
    for (int i = 0; i < 60; i++)
        MdFrame(0, 0, true);
    _snprintf(out, cap, "frames %d, ms %.0f, fps-equivalent %.1f, ms/frame %.3f (picture skipped %.3f), samples %ld, "
              "picture %dx%d%s, %s, state %s, battery %s\r\n", frames, ms, ms > 0 ? frames * 1000.0 / ms : 0.0,
              frames ? ms / frames : 0.0, skipMs, samples, w, h,
              saved ? "" : " (not saved)", MdFrameUs() == 20000 ? "PAL" : "NTSC", state ? "ok" : "FAILED",
              MdHasBattery() ? "yes" : "no");
    MdClose();
    out[cap - 1] = 0;
}

#ifdef UNDER_CE
// lpCmdLine: <rom> <frames> <out.bmp> (each may be in quotes)
static const wchar_t* Arg(wchar_t*& p)
{
    while (*p == L' ')
        p++;
    wchar_t end = L' ';
    if (*p == L'"')
        end = *p++;
    const wchar_t* a = p;
    while (*p && *p != end)
        p++;
    if (*p)
        *p++ = 0;
    return a;
}

int WINAPI WinMain(HINSTANCE, HINSTANCE, LPWSTR cmd, int)
{
    wchar_t* p = cmd;
    const wchar_t* rom = Arg(p);
    int frames = _wtoi(Arg(p));
    const wchar_t* bmp = Arg(p);
    char line[320];
    Bench(rom, frames > 0 ? frames : 600, bmp, line, sizeof(line));
    wchar_t txt[MAX_PATH];
    _snwprintf(txt, MAX_PATH, L"%s.bench.txt", rom);
    txt[MAX_PATH - 1] = 0;
    HANDLE f = CreateFile(txt, GENERIC_WRITE, 0, NULL, CREATE_ALWAYS, 0, NULL);
    DWORD put = 0;
    if (f != INVALID_HANDLE_VALUE) {
        WriteFile(f, line, (DWORD)strlen(line), &put, NULL);
        CloseHandle(f);
    }
    return 0;
}
#else
int wmain(int argc, wchar_t** argv)
{
    if (argc < 4) {
        printf("mdbench <rom> <frames> <out.bmp>\n");
        return 2;
    }
    char line[320];
    Bench(argv[1], _wtoi(argv[2]), argv[3], line, sizeof(line));
    fputs(line, stdout);
    return strncmp(line, "error", 5) ? 0 : 1;
}
#endif
