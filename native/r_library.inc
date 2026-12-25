// r_library.inc - RetroCE's own code, MIT licence (LICENSE-MIT): the library's screen, part of retroce.cpp
// (RetroCE.exe only): the platforms' tabs, six games in two columns with their covers and descriptions (rmedia.h),
// the arrows on the right scroll it by a page. s_roms is sorted by platform: a tab is a run of it, s_sel the cursor.

enum { kTabX = 114, kTabW = 138, kTabH = 60, kLibY = 66, kTileW = 370, kTileH = 124, kArrowX = 744, kArrowH = 186 };

static int s_first[LC_COUNT], s_count[LC_COUNT];   // the platforms' runs of s_roms

static void LibraryRuns()
{
    memset(s_count, 0, sizeof(s_count));
    for (int i = s_nroms - 1; i >= 0; i--) {
        s_first[s_roms[i].con] = i;
        s_count[s_roms[i].con]++;
    }
}

static int Tab()
{
    return s_nroms ? s_roms[s_sel].con : LC_NES;
}

static int TabAt(int slot)   // the platform of the tab in that place (only those with games), -1 none
{
    for (int c = 0; c < LC_COUNT; c++)
        if (s_count[c] && slot-- == 0)
            return c;
    return -1;
}

static void TabOpen(int con)
{
    s_sel = s_first[con];
    s_top = 0;
}

static void TabStep(int dir)   // the next platform with games (round)
{
    int c = Tab();
    do
        c = (c + dir + LC_COUNT) % LC_COUNT;
    while (!s_count[c]);
    if (c != Tab())
        TabOpen(c);
}

static void LibraryScroll()   // the cursor kept on the screen
{
    int c = Tab();
    s_top = LibTop(s_sel - s_first[c], s_count[c], s_top);
}

static void DrawTabs()
{
    for (int i = 0, c; (c = TabAt(i)) >= 0; i++) {
        int x = kTabX + i * kTabW;
        wchar_t n[24];
        _snwprintf(n, 24, L"%d", s_count[c]);
        Fill(x + 3, 3, kTabW - 6, kTabH - 6, c == Tab() ? 0x2A5A90 : 0x202020);
        Text(LibConsoleName(c), x, 8, kTabW, 26, s_btn, RGB(255, 255, 255), DT_CENTER | DT_VCENTER | DT_SINGLELINE);
        Text(n, x, 33, kTabW, 18, s_tiny, RGB(190, 200, 215), DT_CENTER | DT_VCENTER | DT_SINGLELINE);
    }
}

static int Lines(const wchar_t* s, int w, HFONT f, int lineH, int most)   // the lines it takes, at most `most`
{
    RECT r = { 0, 0, w, 0 };
    SelectObject(s_mem, f);
    DrawText(s_mem, s, -1, &r, DT_CALCRECT | DT_WORDBREAK | DT_NOPREFIX);
    int n = (r.bottom + lineH - 1) / lineH;
    return n < 1 ? 1 : n > most ? most : n;
}

static int LineH(HFONT f)
{
    TEXTMETRIC tm;
    SelectObject(s_mem, f);
    GetTextMetrics(s_mem, &tm);
    return tm.tmHeight;
}

static void DrawTile(const Rom& r, int x, int y, bool sel)
{
    wchar_t title[80], text[kMediaText];
    const int tx = x + 6 + kCoverW + 10, tw = kTileW - kCoverW - 26;
    Fill(x + 2, y + 2, kTileW - 4, kTileH - 4, sel ? 0x2A5A90 : 0x242424);
#ifndef UNDER_CE
    GdiFlush();
#endif
    if (!MediaGet(r.path, s_px + (y + 6) * kW + x + 6, kW, text)) {
        Fill(x + 6, y + 6, kCoverW, kCoverH, 0x3A3A3A);
        Text(LibConsoleName(r.con), x + 6, y + 6, kCoverW, kCoverH, s_tiny, RGB(150, 150, 150),
             DT_CENTER | DT_VCENTER | DT_SINGLELINE);
    }
    LibTitle(r.name, title, 80);
    const int th = LineH(s_btn), dh = LineH(s_tiny), n = Lines(title, tw, s_btn, th, 2);
    Text(title, tx, y + 6, tw, n * th, s_btn, RGB(255, 255, 255), DT_LEFT | DT_TOP | DT_WORDBREAK);
    Text(text, tx, y + 9 + n * th, tw, (kTileH - 16 - n * th) / dh * dh, s_tiny,
         sel ? RGB(225, 235, 245) : RGB(185, 185, 185), DT_LEFT | DT_TOP | DT_WORDBREAK);
}

static int s_shownKey;   // what the screen shows now (0: something else): drawn again only when it changes

static void LibraryLeft()   // another screen, a game, hidden: no covers fetched, drawn anew when back
{
    s_shownKey = 0;
    MediaWant(NULL, 0);
}

static int LibraryKey()   // (never 0)
{
    int k = s_sel;
    k = k * 31 + s_top;
    k = k * 31 + (int)MediaVersion();
    k = k * 31 + PadCount();
    return k ? k : 1;
}

static void LibraryAsk()   // the games on the screen: their covers and texts wanted
{
    MediaAsk a[kLibPage];
    int c = Tab(), n = 0;
    for (int i = s_top * kLibCols; n < kLibPage && i < s_count[c]; i++, n++) {
        a[n].path = s_roms[s_first[c] + i].path;
        a[n].con = c;
    }
    MediaWant(a, n);
}

static bool DrawPick()   // false: nothing changed
{
    LibraryScroll();
    int key = LibraryKey();
    if (key == s_shownKey)
        return false;
    s_shownKey = key;
    LibraryAsk();
    Fill(0, 0, kW, kH, 0x101010);
    Button(0, 0, kExitW, kTabH, L"Выход", 0x303030, s_btn);
    Button(kW - kKeysBtnW, 0, kKeysBtnW, kTabH, L"Кнопки", 0x303030, s_btn);
    DrawTabs();
    int c = Tab(), n = s_count[c];
    for (int i = 0; i < kLibPage && s_top * kLibCols + i < n; i++) {
        int at = s_first[c] + s_top * kLibCols + i;
        DrawTile(s_roms[at], i % kLibCols * kTileW, kLibY + i / kLibCols * kTileH, at == s_sel);
    }
    if (n > kLibPage) {
        ArrowButton(kArrowX, kLibY, kW - kArrowX, kArrowH, 0, -1, 0x303030);
        ArrowButton(kArrowX, kLibY + kArrowH, kW - kArrowX, kArrowH, 0, 1, 0x303030);
    }
    PadHint(kLibY + kLibRows * kTileH + 1);
    Text(L"Обложки: libretro-thumbnails, описания: Википедия (CC BY-SA)", 0, kH - 18, kW, 17, s_tiny,
         RGB(110, 110, 110), DT_CENTER | DT_TOP | DT_SINGLELINE);
    return true;
}

static void DrawNoRom()
{
    Notice(L"Нет игр", L"Положите свои игры в папку ROMs на карте памяти, USB-диске или во встроенной памяти "
           L"(\\SDMemory\\ROMs, \\USBDevice\\ROMs, \\SDMMC\\ROMs): Денди (*.nes) — в ROMs\\NES, Sega (*.md, *.bin, "
           L"*.gen, *.smd, *.sms, *.gg) — в ROMs\\SEGA. Потом откройте снова");
    Button(kW - kKeysBtnW, 0, kKeysBtnW, kExitH, L"Кнопки", 0x303030, s_btn);
    PadHint(kH - 40);
}

static int PickCon()   // the console of the game under the cursor
{
    return Tab() == LC_NES ? CON_NES : CON_MD;
}

static void PickStep(int nes, bool menuKey, int dtMs)
{
    bool keys = (nes & ~s_list.last & NES_SELECT) != 0;   // «Выбор»: the screen «Кнопки»
    ListMove m = ListStep(&s_list, nes, menuKey, dtMs);
    if (s_nroms) {
        int tab, c = Tab();
        s_sel = s_first[c] + LibMove(s_sel - s_first[c], s_count[c], m, &tab);
        if (tab)
            TabStep(tab);
    }
    if (m == LIST_CHOOSE && s_nroms)
        StartRom(s_sel);
    else if (keys)
        KeysOpen(PickCon());
}

static bool ExitTap(int x, int y);

static void LibraryTap(int x, int y)
{
    int c = Tab(), n = s_count[c];
    if (y < kTabH) {
        int to = x < kTabX ? -1 : TabAt((x - kTabX) / kTabW);
        if (to >= 0 && to != c)
            TabOpen(to);
        return;
    }
    if (x >= kArrowX && y >= kLibY && y < kLibY + kLibRows * kTileH && n > kLibPage) {   // the screen and the cursor with it
        int dir = y < kLibY + kArrowH ? -1 : 1, last = LibRows(n) - kLibRows, top = s_top + dir * kLibRows;
        s_top = top < 0 ? 0 : top > last ? last : top;
        s_sel = s_first[c] + s_top * kLibCols;
        return;
    }
    int row = y < kLibY ? kLibRows : (y - kLibY) / kTileH, i = (s_top + row) * kLibCols + x / kTileW;
    if (row < kLibRows && x < kLibCols * kTileW && i < n) {
        s_sel = s_first[c] + i;
        StartRom(s_sel);
    }
}

static void PickTap(int x, int y)
{
    if (ExitTap(x, y)) {
        s_exitCode = kExitQuit;
        Quit();
    } else if (x >= kW - kKeysBtnW && y < kExitH) {
        KeysOpen(PickCon());
    } else if (s_scr == SC_PICK) {
        LibraryTap(x, y);
    }
}
