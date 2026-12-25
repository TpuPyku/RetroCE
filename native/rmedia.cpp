// rmedia.cpp - RetroCE's own code, MIT licence (LICENSE-MIT): the library's covers and descriptions (rmedia.h)
#include <windows.h>
#include <winsock.h>   // WSAStartup (the sockets are vhttp's)
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define STB_IMAGE_IMPLEMENTATION
#define STBI_NO_STDIO
#define STBI_ONLY_PNG
#define STBI_ONLY_BMP
#define STBI_NO_HDR
#define STBI_NO_LINEAR
#define STBI_NO_SIMD
#define STBI_NO_THREAD_LOCALS
#define STBI_ASSERT(x) ((void)0)
#include "stb_image.h"
#include "rmedia.h"
#include "rfile.h"
#include "rlib.h"
#include "vhttp.h"

enum { kSlots = 24, kWant = kLibPage,        // ~37 KB a cover: under 1 MB in all
       kMaxPng = 3 * 1024 * 1024, kMaxPx = 2000000, kGapMs = 1200, kRetryMs = 30000, kBusyMs = 90000 };

enum Have { HAVE_UNREAD, HAVE_ASK, HAVE_NONE, HAVE_YES };   // not looked on the card yet; to be asked; none; there

struct Slot {
    wchar_t path[MAX_PATH];   // "" free
    int     con;
    Have    pic, text;
    DWORD*  px;               // kCoverW x kCoverH
    wchar_t words[kMediaText];
    DWORD   used;
};

static Slot             s_slot[kSlots];
static int              s_want[kWant], s_wantN;
static CRITICAL_SECTION s_lock;
static HANDLE           s_wake;
static volatile LONG    s_version;
static bool             s_online;
static DWORD            s_picWait, s_wikiWait;   // no asking before that tick (0: now)
static void           (*s_say)(const char* fmt, ...);

LONG MediaVersion()
{
    return s_version;
}

static int Find(const wchar_t* path)   // -1 none (under the lock, as the next ones)
{
    for (int i = 0; i < kSlots; i++)
        if (!wcscmp(s_slot[i].path, path))
            return i;
    return -1;
}

static bool Wanted(int i)
{
    for (int k = 0; k < s_wantN; k++)
        if (s_want[k] == i)
            return true;
    return false;
}

static int Take(const MediaAsk& a)   // the game's slot, or the one unused the longest given to it
{
    int i = Find(a.path);
    if (i < 0) {
        for (int k = 0; k < kSlots; k++)
            if (!Wanted(k) && (i < 0 || !s_slot[k].path[0] || (s_slot[i].path[0] && s_slot[k].used < s_slot[i].used)))
                i = k;
        Slot& s = s_slot[i];
        free(s.px);
        memset(&s, 0, sizeof(s));
        wcsncpy(s.path, a.path, MAX_PATH - 1);
        s.con = a.con;
    }
    s_slot[i].used = GetTickCount();
    return i;
}

void MediaWant(const MediaAsk* a, int n)
{
    if (!s_wake)
        return;
    EnterCriticalSection(&s_lock);
    s_wantN = 0;
    for (int i = 0; i < n && i < kWant; i++) {
        int k = Take(a[i]);
        s_want[s_wantN++] = k;
    }
    LeaveCriticalSection(&s_lock);
    SetEvent(s_wake);
}

bool MediaGet(const wchar_t* path, DWORD* dst, int stride, wchar_t* text)
{
    text[0] = 0;
    if (!s_wake)
        return false;
    EnterCriticalSection(&s_lock);
    int i = Find(path);
    bool pic = i >= 0 && s_slot[i].px;
    if (i >= 0)
        wcscpy(text, s_slot[i].words);
    for (int y = 0; pic && y < kCoverH; y++)
        memcpy(dst + y * stride, s_slot[i].px + y * kCoverW, kCoverW * 4);
    LeaveCriticalSection(&s_lock);
    return pic;
}

// ---- the worker's: a copy of the slot worked on, its result put back if the slot is still that game's

static void Put(const Slot& w, DWORD* px)   // px: the slot's from now on
{
    EnterCriticalSection(&s_lock);
    int i = Find(w.path);
    if (i >= 0) {
        s_slot[i].pic = w.pic;
        s_slot[i].text = w.text;
        wcscpy(s_slot[i].words, w.words);
        if (px) {
            free(s_slot[i].px);
            s_slot[i].px = px;
            px = NULL;
        }
        InterlockedIncrement((LONG*)&s_version);
    }
    LeaveCriticalSection(&s_lock);
    free(px);
}

static void NameOf(const Slot& w, wchar_t* name)   // [MAX_PATH] the ROM's file name without its extension
{
    const wchar_t* slash = wcsrchr(w.path, L'\\');
    wcscpy(name, slash ? slash + 1 : w.path);
    wchar_t* dot = wcsrchr(name, L'.');
    if (dot)
        *dot = 0;
}

static void FileOf(const Slot& w, const wchar_t* ext, bool make, wchar_t* path)   // <folder>media\<name><ext>
{
    wchar_t name[MAX_PATH], dir[MAX_PATH];
    NameOf(w, name);
    wcscpy(dir, w.path);
    wchar_t* slash = wcsrchr(dir, L'\\');
    _snwprintf(slash ? slash + 1 : dir, MAX_PATH - (slash ? slash + 1 - dir : 0), L"media");
    dir[MAX_PATH - 1] = 0;
    if (make)
        CreateDirectory(dir, NULL);
    _snwprintf(path, MAX_PATH, L"%s\\%s%s", dir, name, ext);
    path[MAX_PATH - 1] = 0;
}

static void ShrinkRow(const unsigned char* rgb, int w, int y0, int y1, int cw, DWORD* out)   // the mean of each box
{
    for (int x = 0; x < cw; x++) {
        int x0 = x * w / cw, x1 = (x + 1) * w / cw, n = 0;
        unsigned r = 0, g = 0, b = 0;
        x1 = x1 > x0 ? x1 : x0 + 1;
        for (int y = y0; y < y1; y++)
            for (const unsigned char* p = rgb + (y * w + x0) * 3, *e = p + (x1 - x0) * 3; p < e; p += 3, n++) {
                r += p[0];
                g += p[1];
                b += p[2];
            }
        out[x] = r / n << 16 | g / n << 8 | b / n;
    }
}

static DWORD* Cover(const unsigned char* data, int len)   // the picture whole inside kCoverW x kCoverH, black around
{
    int w = 0, h = 0, comp;
    if (!stbi_info_from_memory(data, len, &w, &h, &comp) || w < 1 || h < 1 || w > kMaxPx / h)
        return NULL;
    unsigned char* rgb = stbi_load_from_memory(data, len, &w, &h, &comp, 3);
    DWORD* px = rgb ? (DWORD*)calloc(kCoverW * kCoverH, 4) : NULL;
    if (px) {
        int cw = kCoverW, ch = h * kCoverW / w;
        if (ch > kCoverH) {
            ch = kCoverH;
            cw = w * kCoverH / h;
        }
        cw = cw ? cw : 1;
        ch = ch ? ch : 1;
        for (int y = 0; y < ch; y++) {
            int y0 = y * h / ch, y1 = (y + 1) * h / ch;
            ShrinkRow(rgb, w, y0, y1 > y0 ? y1 : y0 + 1, cw,
                      px + (y + (kCoverH - ch) / 2) * kCoverW + (kCoverW - cw) / 2);
        }
    }
    stbi_image_free(rgb);
    return px;
}

static void SaveCover(const Slot& w, const DWORD* px)   // a 24-bit BMP; px NULL: an empty file - there is none
{
    wchar_t path[MAX_PATH];
    FileOf(w, L".bmp", true, path);
    enum { kHead = 54, kRow = (kCoverW * 3 + 3) & ~3, kSize = kHead + kRow * kCoverH };
    unsigned char* f = px ? (unsigned char*)calloc(kSize, 1) : NULL;
    if (f) {
        const DWORD head[13] = { kSize, 0, kHead, 40, kCoverW, kCoverH, 1 | 24 << 16, 0, kRow * kCoverH };
        f[0] = 'B';
        f[1] = 'M';
        memcpy(f + 2, head, sizeof(head));
        for (int y = 0; y < kCoverH; y++)
            for (int x = 0; x < kCoverW; x++) {
                DWORD c = px[(kCoverH - 1 - y) * kCoverW + x];
                unsigned char* p = f + kHead + y * kRow + x * 3;
                p[0] = (unsigned char)c;
                p[1] = (unsigned char)(c >> 8);
                p[2] = (unsigned char)(c >> 16);
            }
    }
    if (!px || f)
        RFileWrite(path, f ? (const void*)f : "", f ? kSize : 0);
    free(f);
}

static void SaveText(const Slot& w)
{
    wchar_t path[MAX_PATH];
    char t[kMediaText * 3];
    FileOf(w, L".txt", true, path);
    int n = WideCharToMultiByte(CP_UTF8, 0, w.words, -1, t, sizeof(t), NULL, NULL);
    RFileWrite(path, t, n > 0 ? n - 1 : 0);
}

static Have Lost(const wchar_t* path)   // nothing read: an empty file - none; no file - to be asked
{
    return GetFileAttributes(path) == 0xFFFFFFFF ? HAVE_ASK : HAVE_NONE;
}

static void FromCard(Slot& w)
{
    wchar_t path[MAX_PATH];
    long len = 0;
    DWORD* px = NULL;
    FileOf(w, L".bmp", false, path);
    unsigned char* d = RFileRead(path, kMaxPng, &len);
    if (d)
        px = Cover(d, (int)len);
    free(d);
    w.pic = px ? HAVE_YES : Lost(path);
    FileOf(w, L".txt", false, path);
    d = RFileRead(path, 64 * 1024, &len);
    w.words[0] = 0;
    if (d) {
        int skip = len >= 3 && !memcmp(d, "\xEF\xBB\xBF", 3) ? 3 : 0, n = len - skip;
        n = MultiByteToWideChar(CP_UTF8, 0, (char*)d + skip, n < kMediaText - 1 ? n : kMediaText - 1, w.words,
                                kMediaText - 1);
        w.words[n > 0 ? n : 0] = 0;
    }
    free(d);
    w.text = w.words[0] ? HAVE_YES : Lost(path);
    Put(w, px);
}

// ---- the internet

static DWORD Later(int ms)
{
    return (GetTickCount() + ms) | 1;
}

static bool Due(DWORD* wait)
{
    if (*wait && (int)(GetTickCount() - *wait) >= 0)
        *wait = 0;
    return !*wait;
}

static bool Fetch(const char* host, const char* path, unsigned char** body, int* len, int* status)
{
    *body = NULL;
    *status = 0;
    int err = HttpGet(host, true, path, body, len, status);
    if (err == NET_OK && *status == 200 && *body)
        return true;
    free(*body);
    *body = NULL;
    if (*status != 404)
        s_say("library: %s - error %d, status %d", host, err, *status);
    return false;
}

static void AskCover(Slot& w)
{
    wchar_t name[MAX_PATH], base[MAX_PATH];
    char n8[300], b8[300], path[1200];
    NameOf(w, name);
    LibBase(name, base, MAX_PATH);
    WideCharToMultiByte(CP_UTF8, 0, name, -1, n8, sizeof(n8), NULL, NULL);
    WideCharToMultiByte(CP_UTF8, 0, base, -1, b8, sizeof(b8), NULL, NULL);
    n8[sizeof(n8) - 1] = b8[sizeof(b8) - 1] = 0;
    static bool s_mirror;   // the host that answered last
    DWORD* px = NULL;
    for (int i = 0; i < kLibNames && !px; i++) {
        unsigned char* body = NULL;
        int len = 0, status = 404;
        for (int h = 0; h < 2; h++) {   // the other host when this one is out of reach
            if (!LibCoverPath(w.con, n8, b8, i, s_mirror, path, sizeof(path)) ||
                Fetch(LibCoverHost(s_mirror), path, &body, &len, &status) || status == 404)
                break;
            s_mirror = !s_mirror;
        }
        if (!body && status != 404) {
            s_picWait = Later(kRetryMs);
            return;
        }
        if (body)
            px = Cover(body, len);
        free(body);
    }
    SaveCover(w, px);
    w.pic = px ? HAVE_YES : HAVE_NONE;
    Put(w, px);
}

static void AskText(Slot& w)
{
    wchar_t name[MAX_PATH], title[200];
    char t8[600], path[2000];
    NameOf(w, name);
    LibTitle(name, title, 200);
    WideCharToMultiByte(CP_UTF8, 0, title, -1, t8, sizeof(t8), NULL, NULL);
    t8[sizeof(t8) - 1] = 0;
    for (int en = 0; en < 2 && !w.words[0]; en++) {
        unsigned char* body;
        int len, status;
        LibWikiPath(t8, en != 0, path, sizeof(path));
        if (!Fetch(en ? "en.wikipedia.org" : "ru.wikipedia.org", path, &body, &len, &status)) {
            s_wikiWait = Later(status ? kBusyMs : kRetryMs);   // (429: asked too often)
            return;
        }
        LibWikiPick((const char*)body, title, en != 0, w.words, kMediaText);
        free(body);
        Sleep(kGapMs);   // (Wikipedia refuses quick askers)
    }
    SaveText(w);
    w.text = w.words[0] ? HAVE_YES : HAVE_NONE;
    Put(w, NULL);
}

// ---- the worker

static bool Next(Slot* w, int* what)   // what: 0 the card, 1 the cover, 2 the description; the card's first
{
    bool pic = s_online && Due(&s_picWait), text = s_online && Due(&s_wikiWait), found = false;
    EnterCriticalSection(&s_lock);
    for (*what = 0; *what < 3 && !found; (*what)++)
        for (int i = 0; i < s_wantN && !found; i++) {
            const Slot& s = s_slot[s_want[i]];
            found = *what == 0 ? s.pic == HAVE_UNREAD : *what == 1 ? pic && s.pic == HAVE_ASK : text && s.text == HAVE_ASK;
            if (found)
                *w = s;
        }
    (*what)--;
    LeaveCriticalSection(&s_lock);
    return found;
}

static DWORD WINAPI Worker(LPVOID)
{
    static Slot w;
    int what;
    for (;;) {
        if (!Next(&w, &what))
            WaitForSingleObject(s_wake, 2000);
        else if (what == 0)
            FromCard(w);
        else if (what == 1)
            AskCover(w);
        else
            AskText(w);
    }
}

void MediaStart(bool online, void (*log)(const char* fmt, ...))
{
    s_online = online;
    s_say = log;
    InitializeCriticalSection(&s_lock);
    WSADATA wsa;
    WSAStartup(MAKEWORD(2, 2), &wsa);
    HttpSetup hs = { "RetroCE/0.4 (+https://github.com/TpuPyku/RetroCE)", "*/*", kMaxPng, log };
    HttpInit(&hs);
    s_wake = CreateEvent(NULL, FALSE, FALSE, NULL);
    HANDLE t = CreateThread(NULL, 128 * 1024, Worker, NULL, STACK_SIZE_PARAM_IS_A_RESERVATION, NULL);
    if (t) {
        SetThreadPriority(t, THREAD_PRIORITY_BELOW_NORMAL);
        CloseHandle(t);
    }
}
