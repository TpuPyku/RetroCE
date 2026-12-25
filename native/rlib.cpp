// rlib.cpp - RetroCE's own code, MIT licence (LICENSE-MIT): the library's pure part (rlib.h); JSON by VestaCore vjson
#include <windows.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <wchar.h>
#include "rlib.h"
#include "vjson.h"

int LibConsole(const char* lowerName)
{
    static const struct { const char* ext; int con; } kExt[] = { { ".nes", LC_NES }, { ".sms", LC_SMS }, { ".gg", LC_GG } };
    const char* dot = strrchr(lowerName, '.');
    for (int i = 0; dot && i < 3; i++)
        if (!strcmp(dot, kExt[i].ext))
            return kExt[i].con;
    return LC_MD;
}

const wchar_t* LibConsoleName(int con)
{
    static const wchar_t* const kNames[LC_COUNT] = { L"Денди", L"Mega Drive", L"Master System", L"Game Gear" };
    return kNames[con];
}

static void Copy(wchar_t* out, int cap, const wchar_t* s, int n)
{
    n = n < cap - 1 ? n : cap - 1;
    wmemcpy(out, s, n);
    out[n] = 0;
}

void LibBase(const wchar_t* name, wchar_t* out, int cap)
{
    int n = (int)wcscspn(name, L"([");
    while (n && (name[n - 1] == L' ' || name[n - 1] == L'_'))
        n--;
    Copy(out, cap, name, n ? n : (int)wcslen(name));
}

void LibTitle(const wchar_t* name, wchar_t* out, int cap)
{
    static const wchar_t* const kArticle[] = { L", The", L", An", L", A" };
    LibBase(name, out, cap);
    for (int i = 0; i < 3; i++) {
        wchar_t* p = wcsstr(out, kArticle[i]);
        int len = (int)wcslen(kArticle[i]);
        if (!p || (p[len] && p[len] != L' '))
            continue;
        int head = (int)(p - out), art = len - 2;   // "Name, The - Rest": "The " to the front (as long as ", The")
        wmemmove(out + art + 1, out, head);
        wmemcpy(out, kArticle[i] + 2, art);
        out[art] = L' ';
        wmemmove(out + head + art + 1, out + head + len, wcslen(out + head + len) + 1);
        return;
    }
}

// ---- the grid

int LibRows(int n)
{
    return (n + kLibCols - 1) / kLibCols;
}

int LibMove(int sel, int n, ListMove m, int* tab)
{
    *tab = 0;
    int col = sel % kLibCols;
    switch (m) {
    case LIST_UP:
        return sel >= kLibCols ? sel - kLibCols : sel;
    case LIST_DOWN:
        if (sel / kLibCols + 1 >= LibRows(n))
            return sel;
        return sel + kLibCols < n ? sel + kLibCols : n - 1;
    case LIST_LEFT:
        *tab = col ? 0 : -1;
        return col ? sel - 1 : sel;
    case LIST_RIGHT:
        *tab = col < kLibCols - 1 && sel + 1 < n ? 0 : 1;
        return *tab ? sel : sel + 1;
    default:
        return sel;
    }
}

int LibTop(int sel, int n, int topRow)
{
    return ListTop(sel / kLibCols, LibRows(n), kLibRows, topRow);
}

// ---- the cover

const char* LibCoverHost(bool mirror)
{
    return mirror ? "cdn.jsdelivr.net" : "raw.githubusercontent.com";
}

bool LibCoverPath(int con, const char* name, const char* base, int try_, bool mirror, char* path, int cap)
{
    static const char* const kRepo[LC_COUNT] = { "Nintendo_-_Nintendo_Entertainment_System", "Sega_-_Mega_Drive_-_Genesis",
                                                 "Sega_-_Master_System_-_Mark_III", "Sega_-_Game_Gear" };
    static const char* const kRegion[kLibNames] = { "", " (USA)", " (USA, Europe)", " (World)", " (Europe)", " (Japan)" };
    if (try_ < 0 || try_ >= kLibNames)
        return false;
    char file[300], url[900];
    _snprintf(file, sizeof(file), "%s%s", try_ ? base : name, kRegion[try_]);
    file[sizeof(file) - 1] = 0;
    if (try_ && !strcmp(file, name))   // (asked already)
        return false;
    for (char* p = file; *p; p++)      // libretro-thumbnails' rule for the characters a file name may not hold
        if (strchr("&*/:`<>?\\|\"", *p))
            *p = '_';
    UrlEncode(file, url, sizeof(url));
    int n = _snprintf(path, cap, "%s%s%s/Named_Boxarts/%s.png", mirror ? "/gh/libretro-thumbnails/" : "/libretro-thumbnails/",
                      kRepo[con], mirror ? "@master" : "/master", url);
    return n > 0 && n < cap;
}

// ---- the description

void LibWikiPath(const char* title, bool en, char* path, int cap)
{
    char q[400], url[1200];
    _snprintf(q, sizeof(q), "%s %s", title, en ? "video game" : "\xD0\xB8\xD0\xB3\xD1\x80\xD0\xB0");   // "игра"
    q[sizeof(q) - 1] = 0;
    for (char* p = q; (p = strstr(p, " - ")) != NULL; )   // (a lone "-" is the search's "without")
        memmove(p, p + 2, strlen(p + 2) + 1);
    UrlEncode(q, url, sizeof(url));
    _snprintf(path, cap, "/w/api.php?action=query&format=json&formatversion=2&generator=search&gsrlimit=5&gsrsearch=%s"
              "&prop=extracts&exintro=1&explaintext=1&exlimit=5&exchars=400", url);
    path[cap - 1] = 0;
}

static wchar_t Low(wchar_t c)
{
    return (c >= L'A' && c <= L'Z') || (c >= 0x410 && c <= 0x42F) ? c + 32 : c;
}

static bool Letter(wchar_t c)   // (lower case)
{
    return (c >= L'0' && c <= L'9') || (c >= L'a' && c <= L'z') || (c >= 0x430 && c <= 0x451);
}

static void Norm(const wchar_t* s, int len, wchar_t* out, int cap)   // " the words in lower case "
{
    int n = 0;
    out[n++] = L' ';
    for (int i = 0; i < len && s[i] && n < cap - 2; i++) {
        wchar_t c = Low(s[i]);
        if (Letter(c))
            out[n++] = c;
        else if (c != L'\'' && c != 0x301 && out[n - 1] != L' ')   // (0x301: the stress mark)
            out[n++] = L' ';
    }
    if (out[n - 1] != L' ')
        out[n++] = L' ';
    out[n] = 0;
}

static int FirstYear(const wchar_t* norm)   // 0 none
{
    for (const wchar_t* p = norm; *p; p++)
        if (*p == L' ' && (!wcsncmp(p, L" 19", 3) || !wcsncmp(p, L" 20", 3)) && wcsspn(p + 1, L"0123456789") == 4)
            return _wtoi(p + 1);
    return 0;
}

// How well an article fits: its title is the game's (8), its text begins with it (6), holds it (4); a series rather
// than a game, a later game of the name: less. 0 - not a game's or another one's.
static int Fits(const wchar_t* key, const wchar_t* title, const wchar_t* text, bool en)
{
    wchar_t t[200], x[420];
    Norm(title, (int)wcscspn(title, L"("), t, 200);
    Norm(text, 400, x, 420);
    if (!wcsstr(x, en ? L" game" : L"игр"))
        return 0;
    x[200] = 0;
    int fit = !wcscmp(t, key) ? 8 : !wcsncmp(x, key, wcslen(key)) ? 6 : wcsstr(x, key) ? 4 : 0;
    if (!fit)
        return 0;
    if (wcsstr(x, en ? L" series " : L" серия ") || wcsstr(x, L" franchise "))
        fit -= 3;
    return FirstYear(x) >= 1999 ? fit - 2 : fit;
}

static const wchar_t* PastForeign(const wchar_t* p)   // "(яп. ...)" with letters the unit's font lacks: its ')'
{
    int depth = 0;
    bool cjk = false;
    for (const wchar_t* q = p; *q; q++) {
        cjk = cjk || *q >= 0x2E80;
        depth += *q == L'(' ? 1 : *q == L')' ? -1 : 0;
        if (!depth)
            return cjk ? q + 1 : p;
    }
    return p;
}

static void Tidy(wchar_t* s)   // one line, single spaces, no Japanese in brackets
{
    wchar_t* w = s;
    for (const wchar_t* p = s; *p; p++) {
        const wchar_t* past = PastForeign(p);
        if (past != p) {
            p = past;
            if (w > s && w[-1] == L' ' && !iswalpha(*p))   // ("Name (..), known" - no space before the comma)
                w--;
            if (!*p)
                break;
        }
        wchar_t c = *p < L' ' || *p == 0xA0 ? L' ' : *p;
        if (c != 0x301 && !(c == L' ' && (w == s || w[-1] == L' ')))
            *w++ = c;
    }
    *w = 0;
}

bool LibWikiPick(const char* json, const wchar_t* title, bool en, wchar_t* out, int cap)
{
    wchar_t key[200], t[200], x[1000];
    Norm(title, 200, key, 200);
    const char* q = JKey(json, "query");
    const char* pages = q ? JKey(q, "pages") : NULL;
    int best = 0;
    double bestAt = 0;
    for (const char* p = pages ? JFirst(pages) : NULL; p; p = JNext(p)) {
        const char* a = JKey(p, "title");
        const char* b = JKey(p, "extract");
        if (!a || !b)
            continue;
        JWide(a, t, 200);
        static char u[4000];   // (vjson's JWide holds 512 bytes: half of a Russian extract)
        JStr(b, u, sizeof(u));
        if (!MultiByteToWideChar(CP_UTF8, 0, u, -1, x, 1000))
            continue;
        const char* i = JKey(p, "index");
        double at = i ? JNum(i, 99) : 99;
        int fit = Fits(key, t, x, en);
        if (fit <= 0 || fit < best || (fit == best && at >= bestAt))
            continue;
        best = fit;
        bestAt = at;
        Tidy(x);
        Copy(out, cap, x, (int)wcslen(x));
    }
    return best > 0;
}
